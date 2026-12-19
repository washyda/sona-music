#include "PlayerController.h"
#include "CoverColorExtractor.h"
#include "CoverImageProvider.h"
#include "LyricsController.h"
#include "SettingsStore.h"
#include "SubsonicClient.h"

#include <QCoreApplication>
#include <QRandomGenerator>

#include <algorithm>
#include <cmath>
#include <numeric>

namespace {
constexpr int kPlaybackStateSaveDebounceMs = 500;
constexpr qint64 kPositionCheckpointIntervalMs = 15000;
constexpr int kPositionSyncWatchdogMs = 400;

bool willServerTranscode(const TrackItem& track, const QString& format, int maxBitRate) {
    // Must stay aligned with SubsonicClient::buildStreamUrl(), which only requests transcoding for "mp3".
    if (format != QLatin1String("mp3")) {
        return false;
    }
    const QString sourceSuffix = track.suffix.trimmed().toLower();
    if (sourceSuffix != QLatin1String("mp3")) {
        return true;
    }
    return maxBitRate > 0 && (track.bitRate <= 0 || track.bitRate > maxBitRate);
}
}  // namespace

PlayerController::PlayerController(
    SubsonicClient* client,
    SettingsStore* settings,
    LyricsController* lyrics,
    CoverColorExtractor* colorExtractor,
    CoverImageProvider* coverProvider,
    QObject* parent)
    : QObject(parent)
    , m_client(client)
    , m_settings(settings)
    , m_lyrics(lyrics)
    , m_colorExtractor(colorExtractor)
    , m_coverProvider(coverProvider) {
    const QAudioDevice initialDevice = QMediaDevices::defaultAudioOutput();
    m_audioOutput = initialDevice.isNull()
        ? std::make_unique<QAudioOutput>()
        : std::make_unique<QAudioOutput>(initialDevice);
    m_activeAudioDeviceId = m_audioOutput->device().id();
    m_activeAudioFormat = m_audioOutput->device().preferredFormat();
    applyAudioOutputVolume();
    m_player.setAudioOutput(m_audioOutput.get());

    // Qt's PulseAudio/PipeWire sink pins streams with node.dont-reconnect, so follow default output changes explicitly.
    m_audioRouteTimer.setSingleShot(true);
    m_audioRouteTimer.setInterval(220);
    connect(&m_audioRouteTimer, &QTimer::timeout, this, [this]() { syncDefaultAudioOutput(true); });
    connect(&m_mediaDevices, &QMediaDevices::audioOutputsChanged, this, &PlayerController::scheduleAudioOutputSync);

    if (m_settings) {
        connect(m_settings, &SettingsStore::volumeChanged, this, [this]() {
            applyAudioOutputVolume();
            emit audioChanged();
        });
        connect(m_settings, &SettingsStore::shuffleChanged, this, [this]() {
            rebuildShuffleOrder(m_currentIndex);
            cancelPrefetchedCovers();
            m_prefetchedForTrackId.clear();
            emit modesChanged();
        });
        connect(m_settings, &SettingsStore::repeatModeChanged, this, [this]() {
            cancelPrefetchedCovers();
            m_prefetchedForTrackId.clear();
            emit modesChanged();
        });
        connect(m_settings, &SettingsStore::audioFormatChanged, this, &PlayerController::applyStreamFormatChange);
        connect(m_settings, &SettingsStore::maxBitRateChanged, this, &PlayerController::applyStreamFormatChange);
    }

    m_seekSettleTimer.setSingleShot(true);
    connect(&m_seekSettleTimer, &QTimer::timeout, this, &PlayerController::handleSeekSettleTimeout);

    m_positionSyncTimer.setSingleShot(false);
    m_positionSyncTimer.setInterval(kPositionSyncWatchdogMs);
    connect(&m_positionSyncTimer, &QTimer::timeout, this, [this]() { syncPositionFromPlayer(false); });

    m_saveStateTimer.setSingleShot(true);
    m_saveStateTimer.setInterval(kPlaybackStateSaveDebounceMs);
    connect(&m_saveStateTimer, &QTimer::timeout, this, [this]() { persistPlaybackState(false); });
    if (QCoreApplication::instance()) {
        connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, &PlayerController::flushPlaybackState);
    }

    connect(&m_player, &QMediaPlayer::playbackStateChanged, this, [this]() {
        const auto state = m_player.playbackState();
        if (state != QMediaPlayer::PlayingState) {
            m_lastListenSamplePosMs = -1;
            if (!m_restartingForSeek && hasTrack() && m_hasActiveStream
                && m_lastCheckpointAttemptPosMs != m_positionMs
                && (m_playbackStateDirty || m_lastPersistedPositionMs != m_positionMs)) {
                schedulePlaybackStateSave(false);
            }
        }
        updatePositionSyncTimer();
        if (m_restartingForSeek || !hasTrack() || !m_hasActiveStream) {
            return;
        }
        if (state == QMediaPlayer::StoppedState
            && m_desiredPlaying
            && !m_pendingErrorText.isEmpty()
            && m_player.mediaStatus() != QMediaPlayer::EndOfMedia
            && m_player.mediaStatus() != QMediaPlayer::LoadingMedia) {
            const QString errText = m_pendingErrorText;
            clearStreamLifecycle(false);
            m_errorText = errText;
            emit playbackStateChanged();
            return;
        }
        if (state == QMediaPlayer::PlayingState) {
            syncPositionFromPlayer(false);
        }
        emit playbackStateChanged();
    });
    connect(&m_player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus status) {
        if (m_restartingForSeek || !hasTrack() || !m_hasActiveStream) {
            return;
        }
        handleMediaStatusChanged(status);
    });
    connect(&m_player, &QMediaPlayer::positionChanged, this, [this](qint64 pos) {
        handlePlayerPositionChanged(pos, false);
    });
    connect(&m_player, &QMediaPlayer::durationChanged, this, [this](qint64 dur) {
        if (m_restartingForSeek || !hasTrack() || !m_hasActiveStream) {
            return;
        }
        m_mediaDurationMs = dur;
        emit progressChanged();
        const qint64 durSec = durationMs() / 1000;
        if (durSec != m_lastEmittedDurationSec) {
            m_lastEmittedDurationSec = durSec;
            emit clockTextChanged();
        }
    });
    connect(&m_player, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error error, const QString& err) {
        handlePlayerError(error, err);
    });
}

PlayerController::~PlayerController() {
    flushPlaybackState();
    m_restartingForSeek = true;
    m_audioRouteTimer.stop();
    m_positionSyncTimer.stop();
    m_mediaDevices.disconnect(this);
    m_seekSettleTimer.stop();
    m_saveStateTimer.stop();
    cancelPrefetchedCovers();
    m_player.disconnect(this);
    m_player.stop();
    m_player.setSource(QUrl());
    m_player.setAudioOutput(nullptr);
}

void PlayerController::applyAudioOutputVolume() {
    if (!m_audioOutput) {
        return;
    }
    m_audioOutput->setMuted(m_muted);
    m_audioOutput->setVolume(m_muted ? 0.0f : static_cast<float>(volume()));
}

void PlayerController::scheduleAudioOutputSync() {
    m_audioRouteTimer.start();
}

void PlayerController::syncDefaultAudioOutput(bool allowResume) {
    m_audioRouteTimer.stop();
    applyAudioOutputDevice(QMediaDevices::defaultAudioOutput(), allowResume);
}

void PlayerController::applyAudioOutputDevice(const QAudioDevice& nextDefault, bool allowResume) {
    if (nextDefault.isNull()) {
        return;
    }
    const QByteArray nextId = nextDefault.id();
    const QAudioFormat nextFormat = nextDefault.preferredFormat();
    const bool hasCurrentOutput = (m_audioOutput != nullptr);
    const QByteArray currentId = hasCurrentOutput ? m_audioOutput->device().id() : QByteArray();
    const bool sameDevice = hasCurrentOutput && nextId == m_activeAudioDeviceId && nextId == currentId;
    const bool sameFormat = (nextFormat == m_activeAudioFormat);
    if (sameDevice && sameFormat && !m_audioFormatStale) {
        return;
    }

    const bool streamIdle = !m_hasActiveStream || m_player.playbackState() == QMediaPlayer::StoppedState;
    const bool shouldResume = allowResume && m_hasActiveStream && !m_endedAtTail && m_desiredPlaying;

    if (!hasCurrentOutput) {
        m_audioOutput = std::make_unique<QAudioOutput>(nextDefault);
        applyAudioOutputVolume();
        m_player.setAudioOutput(m_audioOutput.get());
        m_activeAudioDeviceId = m_audioOutput->device().id();
        m_activeAudioFormat = nextFormat;
        m_audioFormatStale = false;
    } else if (nextId != currentId) {
        // Update the active QAudioOutput's device in-place instead of replacing QAudioOutput via
        // QMediaPlayer::setAudioOutput(). Replacing QAudioOutput makes Qt 6 detach (nullptr) and
        // reattach the audio sink, tearing down FFmpeg's AudioRenderer + Demuxer and issuing a
        // demuxer seek that fails with ResourceError on chunked / non-Range HTTP streams while
        // playback keeps running.
        m_audioOutput->setDevice(nextDefault);
        applyAudioOutputVolume();
        m_activeAudioDeviceId = m_audioOutput->device().id();
        m_activeAudioFormat = nextFormat;
        m_audioFormatStale = false;
    } else if (streamIdle) {
        // Same device ID with a changed preferredFormat (e.g. Bluetooth A2DP/HFP profile switch):
        // QAudioDevice::operator== ignores preferredFormat(), so setDevice() would be a no-op.
        // Recreate QAudioOutput only while stopped/idle so no active demuxer is disturbed.
        auto nextOutput = std::make_unique<QAudioOutput>(nextDefault);
        nextOutput->setMuted(m_muted);
        nextOutput->setVolume(m_muted ? 0.0f : static_cast<float>(volume()));

        auto previousOutput = std::move(m_audioOutput);
        m_audioOutput = std::move(nextOutput);
        m_player.setAudioOutput(m_audioOutput.get());
        previousOutput.reset();

        m_activeAudioDeviceId = m_audioOutput->device().id();
        m_activeAudioFormat = nextFormat;
        m_audioFormatStale = false;
    } else {
        // Same device ID while actively playing/paused: defer recreation until the next stopped
        // transition so active playback and progress updates are never disrupted.
        m_activeAudioDeviceId = currentId;
        m_activeAudioFormat = nextFormat;
        m_audioFormatStale = true;
        return;
    }

    if (shouldResume && m_player.playbackState() != QMediaPlayer::PlayingState) {
        m_player.play();
    }
    updatePositionSyncTimer();
}

QString PlayerController::currentTrackId() const {
    return hasTrack() ? m_queue.items().at(m_currentIndex).id : QString();
}

QString PlayerController::currentTitle() const {
    return hasTrack() ? m_queue.items().at(m_currentIndex).title : QStringLiteral("未在播放");
}

QString PlayerController::currentArtist() const {
    return hasTrack() ? m_queue.items().at(m_currentIndex).artist : QStringLiteral("选择歌曲开始聆听");
}

QString PlayerController::currentArtistId() const {
    return hasTrack() ? m_queue.items().at(m_currentIndex).artistId : QString();
}

QString PlayerController::currentAlbum() const {
    return hasTrack() ? m_queue.items().at(m_currentIndex).album : QString();
}

QString PlayerController::currentAlbumId() const {
    return hasTrack() ? m_queue.items().at(m_currentIndex).albumId : QString();
}

QString PlayerController::currentCoverId() const {
    return hasTrack() ? m_queue.items().at(m_currentIndex).coverArtId : QString();
}

QString PlayerController::currentAudioBadge() const {
    if (!hasTrack()) {
        return {};
    }
    const auto& track = m_queue.items().at(m_currentIndex);
    if (m_transcodingStream) {
        const QString fmt = m_activeFormat.isEmpty() ? QStringLiteral("mp3") : m_activeFormat;
        const int effectiveBr = m_activeMaxBitRate > 0
            ? ((track.bitRate > 0) ? std::min(track.bitRate, m_activeMaxBitRate) : m_activeMaxBitRate)
            : 0;
        return MediaFormat::formatAudioBadge(fmt, effectiveBr);
    }
    return MediaFormat::formatAudioBadge(track.suffix, track.bitRate);
}

bool PlayerController::currentStarred() const {
    return hasTrack() && m_queue.items().at(m_currentIndex).starred;
}

bool PlayerController::buffering() const {
    const auto status = m_player.mediaStatus();
    return status == QMediaPlayer::LoadingMedia || status == QMediaPlayer::BufferingMedia || status == QMediaPlayer::StalledMedia;
}

qint64 PlayerController::durationMs() const {
    if (!hasTrack()) {
        return 0;
    }
    const qint64 metaDurMs = static_cast<qint64>(m_queue.items().at(m_currentIndex).durationSec) * 1000;
    if (m_transcodingStream || m_streamOffsetMs > 0) {
        if (metaDurMs > 0) {
            return metaDurMs;
        }
        return m_mediaDurationMs > 0 ? (m_streamOffsetMs + m_mediaDurationMs) : 0;
    }
    if (m_mediaDurationMs > 0 && (metaDurMs <= 0 || std::abs(m_mediaDurationMs - metaDurMs) <= 5000)) {
        return m_mediaDurationMs;
    }
    return metaDurMs;
}

QString PlayerController::positionText() const {
    return MediaFormat::formatDurationMs(m_positionMs);
}

QString PlayerController::remainingText() const {
    const qint64 dur = durationMs();
    if (dur <= 0) {
        return QStringLiteral("-0:00");
    }
    return QStringLiteral("-%1").arg(MediaFormat::formatDurationMs(std::max<qint64>(0, dur - m_positionMs)));
}

QString PlayerController::durationText() const {
    return MediaFormat::formatDurationMs(durationMs());
}

double PlayerController::progress() const {
    const qint64 dur = durationMs();
    if (dur <= 0) {
        return 0.0;
    }
    return std::clamp(static_cast<double>(m_positionMs) / static_cast<double>(dur), 0.0, 1.0);
}

bool PlayerController::shuffle() const {
    return m_settings && m_settings->shuffle();
}

int PlayerController::repeatMode() const {
    return m_settings ? m_settings->repeatMode() : 0;
}

double PlayerController::volume() const {
    return m_settings ? m_settings->volume() : m_fallbackVolume;
}

void PlayerController::playFromModel(TrackListModel* sourceModel, int startIndex) {
    if (!sourceModel || sourceModel->count() == 0) {
        return;
    }
    QVector<TrackItem> tracks = sourceModel->items();
    const int clampedIndex = std::clamp(startIndex, 0, static_cast<int>(tracks.size()) - 1);
    m_queue.setItems(std::move(tracks));
    rebuildShuffleOrder(clampedIndex);
    playTrackAtIndex(clampedIndex);
}

void PlayerController::playShuffledFromModel(TrackListModel* sourceModel) {
    if (!sourceModel || sourceModel->count() == 0) {
        return;
    }
    QVector<TrackItem> tracks = sourceModel->items();
    std::vector<int> indices(tracks.size());
    std::iota(indices.begin(), indices.end(), 0);
    for (size_t i = indices.size(); i > 1; --i) {
        const size_t j = QRandomGenerator::global()->bounded(static_cast<quint32>(i));
        std::swap(indices[i - 1], indices[j]);
    }
    QVector<TrackItem> shuffled;
    shuffled.reserve(tracks.size());
    for (int idx : indices) {
        shuffled.append(tracks.at(idx));
    }
    m_queue.setItems(std::move(shuffled));
    rebuildShuffleOrder(0);
    playTrackAtIndex(0);
}

void PlayerController::applyFetchedQueue(quint64 gen, QVector<TrackItem> tracks, const QString& err) {
    if (gen != m_queueFetchGeneration) {
        return;
    }
    if (!err.isEmpty()) {
        m_errorText = err;
        emit playbackStateChanged();
        return;
    }
    if (tracks.isEmpty()) {
        return;
    }
    m_queue.setItems(std::move(tracks));
    rebuildShuffleOrder(0);
    playTrackAtIndex(0);
}

void PlayerController::stopPlayerQuietly(bool clearSource) {
    m_positionSyncTimer.stop();
    m_restartingForSeek = true;
    m_player.stop();
    if (clearSource) {
        m_player.setSource(QUrl());
    }
    m_restartingForSeek = false;
}

void PlayerController::clearStreamLifecycle(bool resetOffsetAndDeferred) {
    m_seekSettleTimer.stop();
    m_positionSyncTimer.stop();
    m_hasActiveStream = false;
    m_awaitingMediaLoad = false;
    m_desiredPlaying = false;
    m_pendingSeekTargetMs = -1;
    m_pendingSeekFromMs = -1;
    m_pendingErrorText.clear();
    if (resetOffsetAndDeferred) {
        m_streamOffsetMs = 0;
        m_deferredSeekMs = -1;
    }
}

void PlayerController::applyDeferredSeekIfNeeded() {
    if (m_deferredSeekMs <= 0) {
        return;
    }
    const qint64 target = m_deferredSeekMs;
    m_deferredSeekMs = -1;
    m_pendingSeekFromMs = 0;
    m_pendingSeekTargetMs = target;
    m_pendingSeekTimer.restart();
    if (m_desiredPlaying) {
        m_seekSettleTimer.start(800);
    }
    m_player.setPosition(target);
}

void PlayerController::refreshStreamFormatForTrack(const TrackItem& track) {
    m_activeFormat = m_settings ? m_settings->audioFormat() : QStringLiteral("raw");
    m_activeMaxBitRate = m_settings ? m_settings->maxBitRate() : 0;
    m_transcodingStream = willServerTranscode(track, m_activeFormat, m_activeMaxBitRate);
}

void PlayerController::resetTrackPositionState(qint64 posMs) {
    m_positionMs = posMs;
    m_lastEmittedProgressMs = posMs;
    m_lastEmittedSecond = posMs / 1000;
    m_errorText.clear();
    m_pendingErrorText.clear();
    m_scrobbleSubmitted = false;
    m_nowPlayingReported = false;
    m_listenedMs = 0;
    m_lastListenSamplePosMs = -1;
}

void PlayerController::loadTrackSideData(const TrackItem& track, qint64 positionMs) {
    if (m_lyrics) {
        m_lyrics->loadForTrack(track.id, track.artist, track.title);
        m_lyrics->updatePosition(positionMs);
    }
    if (m_colorExtractor) {
        m_colorExtractor->extractForCover(track.coverArtId);
    }
    if (m_client && m_similarSongsForTrackId != track.id) {
        m_similarSongsForTrackId = track.id;
        const quint64 gen = m_playGeneration;
        m_similarSongs.clear();
        QPointer<PlayerController> self(this);
        m_client->getSimilarSongs2(track.id, 12, [self, gen](QVector<TrackItem> similar, const QString& err) {
            if (self && gen == self->m_playGeneration && err.isEmpty()) {
                self->m_similarSongs.setItems(std::move(similar));
            }
        });
    }
}

void PlayerController::playAlbum(const QString& albumId) {
    if (!m_client || albumId.isEmpty()) {
        return;
    }
    const quint64 gen = ++m_queueFetchGeneration;
    QPointer<PlayerController> self(this);
    m_client->getAlbum(albumId, [self, gen](AlbumItem, QVector<TrackItem> tracks, const QString& err) {
        if (self) {
            self->applyFetchedQueue(gen, std::move(tracks), err);
        }
    });
}

void PlayerController::playPlaylist(const QString& playlistId) {
    if (!m_client || playlistId.isEmpty()) {
        return;
    }
    const quint64 gen = ++m_queueFetchGeneration;
    QPointer<PlayerController> self(this);
    m_client->getPlaylist(playlistId, [self, gen](PlaylistItem, QVector<TrackItem> tracks, const QString& err) {
        if (self) {
            self->applyFetchedQueue(gen, std::move(tracks), err);
        }
    });
}

void PlayerController::jumpToQueueIndex(int index) {
    if (index < 0 || index >= m_queue.count()) {
        return;
    }
    playTrackAtIndex(index);
}

void PlayerController::playTrackAtIndex(int index) {
    if (index < 0 || index >= m_queue.count()) {
        return;
    }
    captureActiveSession();
    ++m_playGeneration;
    ++m_queueFetchGeneration;
    cancelPrefetchedCovers();
    m_seekSettleTimer.stop();
    m_currentIndex = index;
    syncShuffleCursor(index);
    resetTrackPositionState(0);
    m_lastEmittedDurationSec = -1;
    m_mediaDurationMs = 0;
    m_streamOffsetMs = 0;
    m_pendingSeekTargetMs = -1;
    m_pendingSeekFromMs = -1;
    m_deferredSeekMs = -1;
    m_endedAtTail = false;
    m_similarSongsForTrackId.clear();
    m_prefetchedForTrackId.clear();
    refreshStreamFormatForTrack(m_queue.items().at(m_currentIndex));
    m_lastCheckpointAttemptPosMs = -1;

    schedulePlaybackStateSave(true);
    emit trackChanged();
    emit progressChanged();
    emit clockTextChanged();
    startStreamForCurrent();
}

void PlayerController::startStreamForCurrent() {
    if (!hasTrack() || !m_client) {
        return;
    }
    const TrackItem track = m_queue.items().at(m_currentIndex);
    const QString prevBadge = currentAudioBadge();
    refreshStreamFormatForTrack(track);
    if (currentAudioBadge() != prevBadge) {
        emit trackChanged();
    }
    const qint64 rawInitialPosMs = m_deferredSeekMs > 0 ? m_deferredSeekMs : 0;
    const qint64 totalDur = durationMs();
    const qint64 initialPosMs = (totalDur > 0) ? std::min(rawInitialPosMs, totalDur) : rawInitialPosMs;
    int initialOffsetSec = 0;
    if (m_transcodingStream && initialPosMs > 0) {
        const int requestedSec = static_cast<int>(initialPosMs / 1000);
        if (totalDur > 0) {
            const int maxSec = totalDur > 1000 ? static_cast<int>((totalDur - 1000) / 1000) : 0;
            initialOffsetSec = std::clamp(requestedSec, 0, maxSec);
        } else {
            initialOffsetSec = requestedSec;
        }
    }
    m_endedAtTail = false;
    m_errorText.clear();
    m_pendingErrorText.clear();
    const QUrl url = m_client->buildStreamUrl(track.id, m_activeFormat, m_activeMaxBitRate, initialOffsetSec);
    if (url.isEmpty()) {
        clearStreamLifecycle(true);
        emit playbackStateChanged();
        return;
    }

    m_streamOffsetMs = static_cast<qint64>(initialOffsetSec) * 1000;
    m_seekSettleTimer.stop();
    m_pendingSeekTargetMs = -1;
    m_pendingSeekFromMs = -1;
    if (m_transcodingStream) {
        m_deferredSeekMs = -1;
        if (initialPosMs > 0) {
            m_pendingSeekFromMs = m_streamOffsetMs;
            m_pendingSeekTargetMs = initialPosMs;
            m_pendingSeekTimer.restart();
            m_seekSettleTimer.start(3000);
        }
    } else if (m_deferredSeekMs > 0) {
        m_deferredSeekMs = initialPosMs;
    }
    m_hasActiveStream = true;
    m_awaitingMediaLoad = true;
    m_desiredPlaying = true;
    m_restartingForSeek = true;
    m_player.stop();
    syncDefaultAudioOutput(false);
    m_player.setSource(url);
    m_restartingForSeek = false;
    const auto immediateStatus = m_player.mediaStatus();
    if (immediateStatus == QMediaPlayer::LoadedMedia || immediateStatus == QMediaPlayer::BufferedMedia) {
        m_awaitingMediaLoad = false;
        applyDeferredSeekIfNeeded();
    } else if (immediateStatus == QMediaPlayer::InvalidMedia) {
        clearStreamLifecycle(true);
        emit playbackStateChanged();
        return;
    }
    m_lastListenSamplePosMs = initialPosMs;
    m_player.play();
    updatePositionSyncTimer();
    emit playbackStateChanged();

    if (!m_nowPlayingReported) {
        m_nowPlayingReported = true;
        m_client->scrobble(track.id, false);
    }
    loadTrackSideData(track, initialPosMs);
}

void PlayerController::applyStreamFormatChange() {
    if (!hasTrack() || !m_settings) {
        return;
    }
    const QString nextFmt = m_settings->audioFormat();
    const int nextBr = m_settings->maxBitRate();
    if (nextFmt == m_activeFormat && nextBr == m_activeMaxBitRate) {
        return;
    }
    const bool wasPlaying = m_desiredPlaying && (playing() || buffering());
    const qint64 resumePos = m_positionMs;
    m_seekSettleTimer.stop();
    m_pendingSeekTargetMs = -1;
    m_pendingSeekFromMs = -1;
    m_mediaDurationMs = 0;
    if (!wasPlaying || !m_hasActiveStream) {
        refreshStreamFormatForTrack(m_queue.items().at(m_currentIndex));
        if (m_hasActiveStream) {
            clearStreamLifecycle(false);
            stopPlayerQuietly(true);
        }
        m_streamOffsetMs = 0;
        m_deferredSeekMs = resumePos > 0 ? resumePos : -1;
        emit trackChanged();
        emit playbackStateChanged();
        return;
    }
    m_deferredSeekMs = resumePos > 0 ? resumePos : -1;
    startStreamForCurrent();
}

void PlayerController::rebuildShuffleOrder(int anchorIndex) {
    const int n = m_queue.count();
    if (n <= 0 || !shuffle()) {
        m_shuffleOrder.clear();
        m_shuffleCursor = -1;
        return;
    }
    m_shuffleOrder.resize(n);
    if (anchorIndex >= 0 && anchorIndex < n) {
        m_shuffleOrder[0] = anchorIndex;
        int out = 1;
        for (int i = 0; i < n; ++i) {
            if (i != anchorIndex) {
                m_shuffleOrder[out++] = i;
            }
        }
        for (int i = n - 1; i > 1; --i) {
            const int j = 1 + static_cast<int>(QRandomGenerator::global()->bounded(static_cast<quint32>(i)));
            std::swap(m_shuffleOrder[i], m_shuffleOrder[j]);
        }
        m_shuffleCursor = 0;
    } else {
        std::iota(m_shuffleOrder.begin(), m_shuffleOrder.end(), 0);
        for (int i = n - 1; i > 0; --i) {
            const int j = static_cast<int>(QRandomGenerator::global()->bounded(static_cast<quint32>(i + 1)));
            std::swap(m_shuffleOrder[i], m_shuffleOrder[j]);
        }
        m_shuffleCursor = -1;
    }
}

void PlayerController::syncShuffleCursor(int index) {
    if (!shuffle()) {
        m_shuffleOrder.clear();
        m_shuffleCursor = -1;
        return;
    }
    const int n = m_queue.count();
    if (m_shuffleOrder.size() != n) {
        rebuildShuffleOrder(index);
        return;
    }
    const int pos = m_shuffleOrder.indexOf(index);
    if (pos >= 0) {
        m_shuffleCursor = pos;
    } else {
        rebuildShuffleOrder(index);
    }
}

void PlayerController::togglePlayPause() {
    if (!hasTrack()) {
        if (m_queue.count() > 0) {
            playTrackAtIndex(0);
        }
        return;
    }
    if (m_endedAtTail || !m_hasActiveStream) {
        if (!m_endedAtTail && m_deferredSeekMs < 0 && m_positionMs > 0) {
            m_deferredSeekMs = m_positionMs;
        }
        const qint64 restartPos = m_deferredSeekMs > 0 ? m_deferredSeekMs : 0;
        m_positionMs = restartPos;
        m_lastEmittedProgressMs = restartPos;
        m_lastEmittedSecond = restartPos / 1000;
        if (m_endedAtTail) {
            m_scrobbleSubmitted = false;
            m_nowPlayingReported = false;
            m_listenedMs = 0;
            m_lastListenSamplePosMs = -1;
            m_similarSongsForTrackId.clear();
            schedulePlaybackStateSave(true);
        }
        emit progressChanged();
        emit clockTextChanged();
        startStreamForCurrent();
        return;
    }
    if (playing() || (m_desiredPlaying && buffering())) {
        m_desiredPlaying = false;
        m_seekSettleTimer.stop();
        m_player.pause();
        updatePositionSyncTimer();
        flushPlaybackState();
    } else {
        syncDefaultAudioOutput(false);
        m_desiredPlaying = true;
        m_pendingErrorText.clear();
        if (!m_errorText.isEmpty()) {
            m_errorText.clear();
            emit playbackStateChanged();
        }
        if (m_pendingSeekTargetMs >= 0) {
            m_pendingSeekTimer.restart();
            m_seekSettleTimer.start(m_transcodingStream ? 3000 : 800);
        }
        m_player.play();
        updatePositionSyncTimer();
    }
}

void PlayerController::next() {
    const int idx = nextTrackIndex(true);
    if (idx >= 0) {
        playTrackAtIndex(idx);
    }
}

void PlayerController::previous() {
    if (m_positionMs > 4000) {
        seekMs(0);
        return;
    }
    const int idx = previousTrackIndex();
    if (idx >= 0) {
        playTrackAtIndex(idx);
    }
}

void PlayerController::seekFraction(double fraction) {
    if (!std::isfinite(fraction)) {
        return;
    }
    const qint64 dur = durationMs();
    if (dur <= 0) {
        return;
    }
    seekMs(static_cast<qint64>(std::clamp(fraction, 0.0, 1.0) * static_cast<double>(dur)));
}

bool PlayerController::stabilizeSeekPosition(qint64* effectivePos) {
    if (m_pendingSeekTargetMs < 0) {
        return true;
    }
    const qint64 pos = *effectivePos;
    const qint64 target = m_pendingSeekTargetMs;
    const qint64 from = m_pendingSeekFromMs;
    const qint64 maxWaitMs = m_transcodingStream ? 3000 : 800;
    const qint64 maxUndershootMs = m_transcodingStream ? 1100 : 450;
    const qint64 maxOvershootMs = 2000;
    const bool timedOut = m_desiredPlaying && m_pendingSeekTimer.isValid() && m_pendingSeekTimer.elapsed() >= maxWaitMs;

    if (timedOut) {
        m_pendingSeekTargetMs = -1;
        m_pendingSeekFromMs = -1;
        m_seekSettleTimer.stop();
        return true;
    }
    if (m_transcodingStream && m_awaitingMediaLoad) {
        return false;
    }
    if (from > target && (from - target) <= maxOvershootMs && pos > target + 250 && std::abs(pos - from) <= 450) {
        return false;
    }
    if (pos >= target && pos <= target + maxOvershootMs) {
        m_pendingSeekTargetMs = -1;
        m_pendingSeekFromMs = -1;
        m_seekSettleTimer.stop();
        return true;
    }
    if (pos < target && (target - pos) <= maxUndershootMs) {
        *effectivePos = target;
        return true;
    }
    return false;
}

void PlayerController::handleSeekSettleTimeout() {
    if (m_pendingSeekTargetMs < 0 || !hasTrack() || !m_hasActiveStream || !m_desiredPlaying || m_awaitingMediaLoad) {
        return;
    }
    m_pendingSeekTargetMs = -1;
    m_pendingSeekFromMs = -1;
    const auto status = m_player.mediaStatus();
    if (status == QMediaPlayer::LoadedMedia || status == QMediaPlayer::BufferedMedia) {
        qint64 effectivePos = m_streamOffsetMs + std::max<qint64>(0, m_player.position());
        const qint64 totalDur = durationMs();
        if (totalDur > 0) {
            effectivePos = std::min(effectivePos, totalDur);
        }
        m_positionMs = effectivePos;
        m_lastEmittedProgressMs = effectivePos;
        m_lastEmittedSecond = effectivePos / 1000;
        if (m_lyrics) {
            m_lyrics->updatePosition(effectivePos);
        }
        emit progressChanged();
        emit clockTextChanged();
    }
}

void PlayerController::cancelPrefetchedCovers() {
    if (m_coverProvider) {
        for (const quint64 id : std::as_const(m_prefetchCoverIds)) {
            m_coverProvider->cancelRequest(id);
        }
    }
    m_prefetchCoverIds.clear();
}

void PlayerController::seekMs(qint64 ms) {
    if (!hasTrack()) {
        return;
    }
    const qint64 totalDur = durationMs();
    if (totalDur <= 0) {
        return;
    }
    const qint64 clamped = std::clamp<qint64>(ms, 0, totalDur);
    const qint64 previousPos = m_positionMs;
    const bool hadError = !m_errorText.isEmpty();
    m_lastListenSamplePosMs = clamped;
    m_lastCheckpointAttemptPosMs = -1;
    m_errorText.clear();
    m_pendingErrorText.clear();

    if (m_endedAtTail || !m_hasActiveStream) {
        // Keep stopped-stream lifecycle flags honest; apply the requested offset when playback restarts.
        m_deferredSeekMs = clamped;
        m_positionMs = clamped;
        m_lastEmittedProgressMs = clamped;
        m_lastEmittedSecond = clamped / 1000;
        if (m_lyrics) {
            m_lyrics->updatePosition(clamped);
        }
        schedulePlaybackStateSave(true);
        if (hadError) {
            emit playbackStateChanged();
        }
        emit progressChanged();
        emit clockTextChanged();
        return;
    }

    if (m_transcodingStream && m_client) {
        const int maxSec = totalDur > 1000 ? static_cast<int>((totalDur - 1000) / 1000) : 0;
        const int seekSec = std::clamp(static_cast<int>(clamped / 1000), 0, maxSec);
        const bool shouldPlay = m_desiredPlaying;
        const TrackItem track = m_queue.items().at(m_currentIndex);
        const QUrl url = m_client->buildStreamUrl(track.id, m_activeFormat, m_activeMaxBitRate, seekSec);
        if (url.isEmpty()) {
            return;
        }

        m_endedAtTail = false;
        m_deferredSeekMs = -1;
        m_hasActiveStream = true;
        m_awaitingMediaLoad = true;
        m_restartingForSeek = true;
        m_player.stop();
        m_streamOffsetMs = static_cast<qint64>(seekSec) * 1000;
        m_pendingSeekFromMs = previousPos;
        m_pendingSeekTargetMs = clamped;
        m_pendingSeekTimer.restart();
        if (shouldPlay) {
            m_seekSettleTimer.start(3000);
        } else {
            m_seekSettleTimer.stop();
        }
        m_positionMs = clamped;
        m_lastEmittedProgressMs = clamped;
        m_lastEmittedSecond = clamped / 1000;
        m_mediaDurationMs = 0;

        m_player.setSource(url);
        m_restartingForSeek = false;
        const auto immediateStatus = m_player.mediaStatus();
        if (immediateStatus == QMediaPlayer::LoadedMedia || immediateStatus == QMediaPlayer::BufferedMedia) {
            m_awaitingMediaLoad = false;
        } else if (immediateStatus == QMediaPlayer::InvalidMedia) {
            clearStreamLifecycle(true);
            emit playbackStateChanged();
            return;
        }
        if (shouldPlay) {
            m_player.play();
        }
        updatePositionSyncTimer();
        if (m_lyrics) {
            m_lyrics->updatePosition(m_positionMs);
        }
        schedulePlaybackStateSave(true);
        emit playbackStateChanged();
        emit progressChanged();
        emit clockTextChanged();
        return;
    }

    m_deferredSeekMs = -1;
    m_pendingSeekFromMs = previousPos;
    m_pendingSeekTargetMs = clamped;
    m_pendingSeekTimer.restart();
    if (m_desiredPlaying) {
        m_seekSettleTimer.start(800);
    } else {
        m_seekSettleTimer.stop();
    }
    m_positionMs = clamped;
    m_lastEmittedProgressMs = clamped;
    m_lastEmittedSecond = clamped / 1000;
    m_player.setPosition(clamped);
    if (m_lyrics) {
        m_lyrics->updatePosition(clamped);
    }
    schedulePlaybackStateSave(true);
    emit playbackStateChanged();
    emit progressChanged();
    emit clockTextChanged();
}

void PlayerController::setVolume(double volume) {
    if (!std::isfinite(volume)) {
        return;
    }
    const double clamped = std::clamp(volume, 0.0, 1.0);
    const bool wasMuted = m_muted;
    if (m_muted && clamped > 0.0) {
        m_muted = false;
    }
    if (m_settings) {
        const double before = m_settings->volume();
        m_settings->setVolume(clamped);
        const bool settingsChanged = (before != m_settings->volume());
        if (wasMuted != m_muted && !settingsChanged) {
            applyAudioOutputVolume();
            emit audioChanged();
        }
    } else {
        m_fallbackVolume = clamped;
        applyAudioOutputVolume();
        emit audioChanged();
    }
}

void PlayerController::toggleMute() {
    m_muted = !m_muted;
    applyAudioOutputVolume();
    emit audioChanged();
}

void PlayerController::toggleShuffle() {
    if (m_settings) {
        m_settings->setShuffle(!m_settings->shuffle());
    }
}

void PlayerController::cycleRepeat() {
    if (m_settings) {
        m_settings->setRepeatMode((m_settings->repeatMode() + 1) % 3);
    }
}

void PlayerController::syncStarred(const QString& songId, bool starred) {
    const bool updated = m_queue.setStarred(songId, starred);
    m_similarSongs.setStarred(songId, starred);
    if (updated) {
        if (currentTrackId() == songId) {
            emit trackChanged();
        }
        schedulePlaybackStateSave(true);
    }
}

void PlayerController::syncStarredSet(const QSet<QString>& starredIds) {
    const bool prevCurrentStarred = currentStarred();
    const bool updated = m_queue.syncStarredSet(starredIds);
    m_similarSongs.syncStarredSet(starredIds);
    if (updated) {
        if (currentStarred() != prevCurrentStarred) {
            emit trackChanged();
        }
        schedulePlaybackStateSave(true);
    }
}

void PlayerController::captureActiveSession() {
    if (m_sessionServerUrl.isEmpty() && m_sessionUsername.isEmpty()
        && m_client && m_client->hasCredentials()) {
        m_sessionServerUrl = m_client->serverUrl();
        m_sessionUsername = m_client->username();
    }
}

void PlayerController::schedulePlaybackStateSave(bool restartTimer) {
    if (!m_settings || !hasTrack()) {
        return;
    }
    captureActiveSession();
    if (m_sessionServerUrl.isEmpty() || m_sessionUsername.isEmpty()) {
        return;
    }
    m_playbackStateDirty = true;
    if (restartTimer || !m_saveStateTimer.isActive()) {
        m_saveStateTimer.start();
    }
}

void PlayerController::flushPlaybackState() {
    persistPlaybackState(true);
}

void PlayerController::persistPlaybackState(bool syncToDisk) {
    m_saveStateTimer.stop();
    if (!m_settings || !hasTrack()) {
        m_playbackStateDirty = false;
        m_needsDurableSync = false;
        return;
    }
    captureActiveSession();
    if (m_sessionServerUrl.isEmpty() || m_sessionUsername.isEmpty()) {
        return;
    }
    if (!m_playbackStateDirty && m_lastPersistedPositionMs == m_positionMs
        && (!syncToDisk || !m_needsDurableSync)) {
        return;
    }

    SavedPlaybackState state;
    state.queue = m_queue.items();
    state.currentIndex = m_currentIndex;
    state.positionMs = std::max<qint64>(0, m_positionMs);
    m_lastCheckpointAttemptPosMs = state.positionMs;
    if (m_settings->savePlaybackState(m_sessionServerUrl, m_sessionUsername, state, syncToDisk)) {
        m_playbackStateDirty = false;
        m_lastPersistedPositionMs = state.positionMs;
        m_needsDurableSync = !syncToDisk;
    }
}

void PlayerController::restoreSavedPlaybackState() {
    if (!m_client || !m_settings || !m_client->hasCredentials() || hasTrack()) {
        return;
    }
    const QString serverUrl = m_client->serverUrl();
    const QString username = m_client->username();
    if (serverUrl.isEmpty() || username.isEmpty()) {
        return;
    }
    if (m_sessionServerUrl == serverUrl && m_sessionUsername == username) {
        return;
    }
    m_sessionServerUrl = serverUrl;
    m_sessionUsername = username;

    SavedPlaybackState state = m_settings->loadPlaybackState(serverUrl, username);
    if (!state.isValid()) {
        return;
    }

    ++m_playGeneration;
    ++m_queueFetchGeneration;
    cancelPrefetchedCovers();
    m_saveStateTimer.stop();
    clearStreamLifecycle(true);
    stopPlayerQuietly(true);

    m_queue.setItems(std::move(state.queue));
    m_currentIndex = state.currentIndex;
    rebuildShuffleOrder(m_currentIndex);

    const TrackItem track = m_queue.items().at(m_currentIndex);
    refreshStreamFormatForTrack(track);

    const qint64 restoredPos = std::max<qint64>(0, state.positionMs);
    m_endedAtTail = false;
    m_mediaDurationMs = 0;
    resetTrackPositionState(restoredPos);
    m_deferredSeekMs = restoredPos > 0 ? restoredPos : -1;
    m_lastEmittedDurationSec = durationMs() / 1000;
    m_similarSongsForTrackId.clear();
    m_prefetchedForTrackId.clear();
    m_playbackStateDirty = false;
    m_needsDurableSync = false;
    m_lastPersistedPositionMs = restoredPos;
    m_lastCheckpointAttemptPosMs = restoredPos;

    loadTrackSideData(track, restoredPos);

    emit trackChanged();
    emit progressChanged();
    emit clockTextChanged();
    emit playbackStateChanged();
}

void PlayerController::resetForDisconnect() {
    flushPlaybackState();
    m_saveStateTimer.stop();
    m_sessionServerUrl.clear();
    m_sessionUsername.clear();
    m_playbackStateDirty = false;
    m_needsDurableSync = false;
    m_lastPersistedPositionMs = -1;
    m_lastCheckpointAttemptPosMs = -1;
    ++m_playGeneration;
    ++m_queueFetchGeneration;
    cancelPrefetchedCovers();
    clearStreamLifecycle(true);
    m_endedAtTail = false;
    stopPlayerQuietly(true);
    m_queue.clear();
    m_similarSongs.clear();
    m_currentIndex = -1;
    resetTrackPositionState(0);
    m_transcodingStream = false;
    m_activeFormat.clear();
    m_activeMaxBitRate = 0;
    m_lastEmittedDurationSec = -1;
    m_mediaDurationMs = 0;
    m_similarSongsForTrackId.clear();
    m_prefetchedForTrackId.clear();
    m_shuffleOrder = QVector<int>();
    m_shuffleCursor = -1;
    if (m_lyrics) {
        m_lyrics->clear();
        m_lyrics->clearCache();
    }
    if (m_colorExtractor) {
        m_colorExtractor->reset();
    }
    emit trackChanged();
    emit progressChanged();
    emit clockTextChanged();
    emit playbackStateChanged();
}

void PlayerController::handlePlayerPositionChanged(qint64 pos, bool forceEmit) {
    if (m_restartingForSeek || !hasTrack() || !m_hasActiveStream) {
        return;
    }
    if (m_awaitingMediaLoad) {
        const auto status = m_player.mediaStatus();
        if (status == QMediaPlayer::LoadedMedia || status == QMediaPlayer::BufferedMedia) {
            m_awaitingMediaLoad = false;
            applyDeferredSeekIfNeeded();
        } else if (m_deferredSeekMs > 0 || (m_pendingSeekTargetMs < 0 && pos > 1500)) {
            // Hold deferred resume target and drop stale tail positions queued from the prior stream.
            return;
        }
    }
    qint64 effectivePos = m_streamOffsetMs + std::max<qint64>(0, pos);
    const qint64 totalDur = durationMs();
    if (totalDur > 0) {
        effectivePos = std::min(effectivePos, totalDur);
    }
    if (!forceEmit && !stabilizeSeekPosition(&effectivePos)) {
        return;
    }
    if (!m_pendingErrorText.isEmpty() && playing() && std::abs(effectivePos - m_positionMs) >= 50) {
        m_pendingErrorText.clear();
    }
    m_positionMs = effectivePos;
    if (m_lyrics) {
        m_lyrics->updatePosition(effectivePos);
    }
    if (playing()) {
        if (m_lastListenSamplePosMs >= 0) {
            const qint64 delta = effectivePos - m_lastListenSamplePosMs;
            if (delta > 0 && delta <= 2500) {
                m_listenedMs += delta;
            }
        }
        m_lastListenSamplePosMs = effectivePos;
        maybeSubmitScrobble();
        maybePrefetchNextTrack(effectivePos);
        const qint64 refPos = (m_lastCheckpointAttemptPosMs >= 0)
            ? m_lastCheckpointAttemptPosMs
            : m_lastPersistedPositionMs;
        if (refPos < 0 || std::abs(effectivePos - refPos) >= kPositionCheckpointIntervalMs) {
            schedulePlaybackStateSave(false);
        }
    } else {
        m_lastListenSamplePosMs = -1;
    }

    if (forceEmit || m_lastEmittedProgressMs < 0 || std::abs(effectivePos - m_lastEmittedProgressMs) >= 100) {
        m_lastEmittedProgressMs = effectivePos;
        emit progressChanged();
    }
    const qint64 sec = effectivePos / 1000;
    if (forceEmit || sec != m_lastEmittedSecond) {
        m_lastEmittedSecond = sec;
        emit clockTextChanged();
    }
}

void PlayerController::handlePlayerError(QMediaPlayer::Error, const QString& err) {
    if (m_restartingForSeek || !hasTrack() || !m_hasActiveStream) {
        return;
    }
    const QString cleanErr = err.isEmpty()
        ? QStringLiteral("音频解码或流媒体读取失败")
        : SubsonicClient::sanitizeUrlSecrets(err);

    const auto state = m_player.playbackState();
    const auto status = m_player.mediaStatus();
    const bool mediaValid = (status == QMediaPlayer::LoadedMedia
        || status == QMediaPlayer::BufferingMedia
        || status == QMediaPlayer::BufferedMedia);
    const bool stillActive = mediaValid
        && (state == QMediaPlayer::PlayingState
            || state == QMediaPlayer::PausedState
            || (m_desiredPlaying && m_pendingSeekTargetMs >= 0));
    if (stillActive) {
        // Non-fatal backend error (e.g. FFmpeg failed to seek on a chunked / non-Range HTTP stream)
        // while playback remains active: release any pending load/seek gate and resync position
        // instead of clearing m_hasActiveStream and freezing UI progress while audio keeps playing.
        m_pendingErrorText = cleanErr;
        m_awaitingMediaLoad = false;
        m_deferredSeekMs = -1;
        m_pendingSeekTargetMs = -1;
        m_pendingSeekFromMs = -1;
        m_seekSettleTimer.stop();
        syncPositionFromPlayer(true);
        updatePositionSyncTimer();
        return;
    }

    clearStreamLifecycle(false);
    m_errorText = cleanErr;
    emit playbackStateChanged();
}

void PlayerController::syncPositionFromPlayer(bool forceEmit) {
    if (m_restartingForSeek || !hasTrack() || !m_hasActiveStream) {
        return;
    }
    const auto status = m_player.mediaStatus();
    if (m_awaitingMediaLoad) {
        if (status == QMediaPlayer::LoadedMedia || status == QMediaPlayer::BufferedMedia) {
            m_awaitingMediaLoad = false;
            applyDeferredSeekIfNeeded();
        } else {
            return;
        }
    }
    if (!forceEmit && m_pendingSeekTargetMs >= 0) {
        return;
    }
    const qint64 rawPos = m_player.position();
    qint64 expectedPos = m_streamOffsetMs + std::max<qint64>(0, rawPos);
    const qint64 totalDur = durationMs();
    if (totalDur > 0) {
        expectedPos = std::min(expectedPos, totalDur);
    }
    if (!forceEmit
        && std::abs(expectedPos - m_positionMs) < 100
        && m_lastEmittedProgressMs >= 0
        && (expectedPos / 1000) == m_lastEmittedSecond) {
        return;
    }
    handlePlayerPositionChanged(rawPos, forceEmit);
}

void PlayerController::updatePositionSyncTimer() {
    if (playing() && hasTrack() && m_hasActiveStream) {
        if (!m_positionSyncTimer.isActive()) {
            m_positionSyncTimer.start();
        }
    } else if (m_positionSyncTimer.isActive()) {
        m_positionSyncTimer.stop();
    }
}

void PlayerController::handleMediaStatusChanged(QMediaPlayer::MediaStatus status) {
    if (status == QMediaPlayer::LoadedMedia || status == QMediaPlayer::BufferedMedia) {
        m_awaitingMediaLoad = false;
        if (status == QMediaPlayer::BufferedMedia) {
            m_pendingErrorText.clear();
        }
        applyDeferredSeekIfNeeded();
    } else if (status == QMediaPlayer::InvalidMedia) {
        QString errText = m_errorText;
        if (errText.isEmpty()) {
            if (!m_pendingErrorText.isEmpty()) {
                errText = m_pendingErrorText;
            } else if (!m_player.errorString().isEmpty()) {
                errText = SubsonicClient::sanitizeUrlSecrets(m_player.errorString());
            }
        }
        clearStreamLifecycle(false);
        if (!errText.isEmpty()) {
            m_errorText = errText;
        }
    }
    updatePositionSyncTimer();
    emit playbackStateChanged();
    if (status == QMediaPlayer::EndOfMedia) {
        if (m_awaitingMediaLoad) {
            return;
        }
        const int idx = nextTrackIndex(false);
        if (idx >= 0) {
            playTrackAtIndex(idx);
        } else {
            clearStreamLifecycle(false);
            m_endedAtTail = true;
            stopPlayerQuietly(false);
            m_streamOffsetMs = 0;
            resetTrackPositionState(0);
            if (m_lyrics) {
                m_lyrics->updatePosition(0);
            }
            schedulePlaybackStateSave(true);
            emit playbackStateChanged();
            emit progressChanged();
            emit clockTextChanged();
        }
    }
}

void PlayerController::maybeSubmitScrobble() {
    if (m_scrobbleSubmitted || !hasTrack() || !m_client) {
        return;
    }
    const qint64 dur = durationMs();
    if ((dur >= 30000 && m_listenedMs >= dur / 2) || m_listenedMs >= 240000) {
        m_scrobbleSubmitted = true;
        m_client->scrobble(currentTrackId(), true);
    }
}

int PlayerController::peekNextTrackIndex() const {
    const int count = m_queue.count();
    if (count == 0 || m_currentIndex < 0 || repeatMode() == 2) {
        return -1;
    }
    if (shuffle()) {
        if (count <= 1 || m_shuffleOrder.size() != count || m_shuffleCursor < 0) {
            return -1;
        }
        if (m_shuffleCursor + 1 < count) {
            return m_shuffleOrder.at(m_shuffleCursor + 1);
        }
        return repeatMode() == 1 ? m_shuffleOrder.at(0) : -1;
    }
    if (m_currentIndex + 1 < count) {
        return m_currentIndex + 1;
    }
    return repeatMode() == 1 ? 0 : -1;
}

void PlayerController::maybePrefetchNextTrack(qint64 posMs) {
    if (!hasTrack() || !m_client || repeatMode() == 2) {
        return;
    }
    const QString curId = currentTrackId();
    if (curId.isEmpty() || m_prefetchedForTrackId == curId) {
        return;
    }
    const qint64 dur = durationMs();
    if (dur <= 20000 || dur - posMs > 15000) {
        return;
    }

    const int nextIdx = peekNextTrackIndex();
    if (nextIdx < 0 || nextIdx == m_currentIndex || nextIdx >= m_queue.count()) {
        return;
    }
    m_prefetchedForTrackId = curId;
    const TrackItem next = m_queue.items().at(nextIdx);
    if (m_coverProvider && !next.coverArtId.isEmpty()) {
        cancelPrefetchedCovers();
        if (const auto id512 = m_coverProvider->prefetchCover(next.coverArtId, 512)) {
            m_prefetchCoverIds.append(id512);
        }
        if (const auto id128 = m_coverProvider->prefetchCover(next.coverArtId, 128)) {
            m_prefetchCoverIds.append(id128);
        }
    }
    if (m_lyrics && !next.id.isEmpty()) {
        m_lyrics->prefetchForTrack(next.id, next.artist, next.title);
    }
}

int PlayerController::nextTrackIndex(bool manualAdvance) const {
    const int count = m_queue.count();
    if (count == 0) {
        return -1;
    }
    if (!manualAdvance && repeatMode() == 2 && m_currentIndex >= 0) {
        return m_currentIndex;
    }
    if (shuffle() && count > 1) {
        if (m_shuffleOrder.size() == count && m_shuffleCursor >= 0) {
            if (m_shuffleCursor + 1 < count) {
                return m_shuffleOrder.at(m_shuffleCursor + 1);
            }
            return (repeatMode() == 1 || manualAdvance) ? m_shuffleOrder.at(0) : -1;
        }
        int pick = m_currentIndex;
        while (pick == m_currentIndex) {
            pick = QRandomGenerator::global()->bounded(count);
        }
        return pick;
    }
    if (m_currentIndex + 1 < count) {
        return m_currentIndex + 1;
    }
    return (repeatMode() == 1 || manualAdvance) ? 0 : -1;
}

int PlayerController::previousTrackIndex() const {
    const int count = m_queue.count();
    if (count == 0) {
        return -1;
    }
    if (shuffle() && count > 1 && m_shuffleOrder.size() == count && m_shuffleCursor >= 0) {
        if (m_shuffleCursor > 0) {
            return m_shuffleOrder.at(m_shuffleCursor - 1);
        }
        return m_shuffleOrder.at(count - 1);
    }
    if (m_currentIndex > 0) {
        return m_currentIndex - 1;
    }
    return count - 1;
}
