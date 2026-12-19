#pragma once

#include "Models.h"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioOutput>
#include <QByteArray>
#include <QElapsedTimer>
#include <QMediaDevices>
#include <QMediaPlayer>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QTimer>
#include <QVector>

#include <memory>

class CoverColorExtractor;
class CoverImageProvider;
class LyricsController;
class SettingsStore;
class SubsonicClient;

class PlayerController : public QObject {
    Q_OBJECT

    Q_PROPERTY(TrackListModel* queueModel READ queueModel CONSTANT)
    Q_PROPERTY(TrackListModel* similarSongsModel READ similarSongsModel CONSTANT)

    Q_PROPERTY(bool hasTrack READ hasTrack NOTIFY trackChanged)
    Q_PROPERTY(QString currentTrackId READ currentTrackId NOTIFY trackChanged)
    Q_PROPERTY(QString currentTitle READ currentTitle NOTIFY trackChanged)
    Q_PROPERTY(QString currentArtist READ currentArtist NOTIFY trackChanged)
    Q_PROPERTY(QString currentArtistId READ currentArtistId NOTIFY trackChanged)
    Q_PROPERTY(QString currentAlbum READ currentAlbum NOTIFY trackChanged)
    Q_PROPERTY(QString currentAlbumId READ currentAlbumId NOTIFY trackChanged)
    Q_PROPERTY(QString currentCoverId READ currentCoverId NOTIFY trackChanged)
    Q_PROPERTY(QString currentAudioBadge READ currentAudioBadge NOTIFY trackChanged)
    Q_PROPERTY(bool currentStarred READ currentStarred NOTIFY trackChanged)
    Q_PROPERTY(int currentIndex READ currentIndex NOTIFY trackChanged)

    Q_PROPERTY(bool playing READ playing NOTIFY playbackStateChanged)
    Q_PROPERTY(bool buffering READ buffering NOTIFY playbackStateChanged)
    Q_PROPERTY(qint64 positionMs READ positionMs NOTIFY progressChanged)
    Q_PROPERTY(qint64 durationMs READ durationMs NOTIFY progressChanged)
    Q_PROPERTY(QString positionText READ positionText NOTIFY clockTextChanged)
    Q_PROPERTY(QString remainingText READ remainingText NOTIFY clockTextChanged)
    Q_PROPERTY(QString durationText READ durationText NOTIFY clockTextChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)

    Q_PROPERTY(bool shuffle READ shuffle NOTIFY modesChanged)
    Q_PROPERTY(int repeatMode READ repeatMode NOTIFY modesChanged)
    Q_PROPERTY(double volume READ volume NOTIFY audioChanged)
    Q_PROPERTY(bool muted READ muted NOTIFY audioChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY playbackStateChanged)

public:
    explicit PlayerController(
        SubsonicClient* client,
        SettingsStore* settings,
        LyricsController* lyrics,
        CoverColorExtractor* colorExtractor,
        CoverImageProvider* coverProvider,
        QObject* parent = nullptr);
    ~PlayerController() override;

    TrackListModel* queueModel() { return &m_queue; }
    TrackListModel* similarSongsModel() { return &m_similarSongs; }

    bool hasTrack() const { return m_currentIndex >= 0 && m_currentIndex < m_queue.items().size(); }
    QString currentTrackId() const;
    QString currentTitle() const;
    QString currentArtist() const;
    QString currentArtistId() const;
    QString currentAlbum() const;
    QString currentAlbumId() const;
    QString currentCoverId() const;
    QString currentAudioBadge() const;
    bool currentStarred() const;
    int currentIndex() const { return m_currentIndex; }

    bool playing() const { return m_player.playbackState() == QMediaPlayer::PlayingState; }
    bool buffering() const;
    qint64 positionMs() const { return m_positionMs; }
    qint64 durationMs() const;
    QString positionText() const;
    QString remainingText() const;
    QString durationText() const;
    double progress() const;

    bool shuffle() const;
    int repeatMode() const;
    double volume() const;
    bool muted() const { return m_muted; }
    QString errorText() const { return m_errorText; }

    Q_INVOKABLE void playFromModel(TrackListModel* sourceModel, int startIndex);
    Q_INVOKABLE void playShuffledFromModel(TrackListModel* sourceModel);
    Q_INVOKABLE void playAlbum(const QString& albumId);
    Q_INVOKABLE void playPlaylist(const QString& playlistId);
    Q_INVOKABLE void jumpToQueueIndex(int index);

    Q_INVOKABLE void togglePlayPause();
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void seekFraction(double fraction);
    Q_INVOKABLE void seekMs(qint64 ms);
    Q_INVOKABLE void setVolume(double volume);
    Q_INVOKABLE void toggleMute();
    Q_INVOKABLE void toggleShuffle();
    Q_INVOKABLE void cycleRepeat();

    Q_INVOKABLE void syncStarred(const QString& songId, bool starred);
    void syncStarredSet(const QSet<QString>& starredIds);
    Q_INVOKABLE void restoreSavedPlaybackState();
    Q_INVOKABLE void flushPlaybackState();
    Q_INVOKABLE void resetForDisconnect();

signals:
    void trackChanged();
    void playbackStateChanged();
    void progressChanged();
    void clockTextChanged();
    void modesChanged();
    void audioChanged();

private:
    friend class SonaCoreTests;

    void applyAudioOutputVolume();
    void scheduleAudioOutputSync();
    void syncDefaultAudioOutput(bool allowResume = true);
    void applyAudioOutputDevice(const QAudioDevice& nextDefault, bool allowResume = true);
    void applyFetchedQueue(quint64 gen, QVector<TrackItem> tracks, const QString& err);
    void stopPlayerQuietly(bool clearSource = true);
    void clearStreamLifecycle(bool resetOffsetAndDeferred = false);
    void applyDeferredSeekIfNeeded();
    void refreshStreamFormatForTrack(const TrackItem& track);
    void resetTrackPositionState(qint64 posMs);
    void loadTrackSideData(const TrackItem& track, qint64 positionMs);
    void playTrackAtIndex(int index);
    void startStreamForCurrent();
    void handleMediaStatusChanged(QMediaPlayer::MediaStatus status);
    void handlePlayerPositionChanged(qint64 pos, bool forceEmit = false);
    void handlePlayerError(QMediaPlayer::Error error, const QString& err);
    void syncPositionFromPlayer(bool forceEmit = false);
    void updatePositionSyncTimer();
    bool stabilizeSeekPosition(qint64* effectivePos);
    void handleSeekSettleTimeout();
    void applyStreamFormatChange();
    void captureActiveSession();
    void schedulePlaybackStateSave(bool restartTimer = true);
    void persistPlaybackState(bool syncToDisk);
    void rebuildShuffleOrder(int anchorIndex);
    void syncShuffleCursor(int index);
    void cancelPrefetchedCovers();
    void maybeSubmitScrobble();
    void maybePrefetchNextTrack(qint64 posMs);
    int peekNextTrackIndex() const;
    int nextTrackIndex(bool manualAdvance) const;
    int previousTrackIndex() const;

    QPointer<SubsonicClient> m_client;
    QPointer<SettingsStore> m_settings;
    QPointer<LyricsController> m_lyrics;
    QPointer<CoverColorExtractor> m_colorExtractor;
    QPointer<CoverImageProvider> m_coverProvider;

    QMediaDevices m_mediaDevices;
    std::unique_ptr<QAudioOutput> m_audioOutput;
    QMediaPlayer m_player;
    QByteArray m_activeAudioDeviceId;
    QAudioFormat m_activeAudioFormat;
    bool m_audioFormatStale = false;
    QTimer m_audioRouteTimer;
    QTimer m_positionSyncTimer;

    TrackListModel m_queue;
    TrackListModel m_similarSongs;
    int m_currentIndex = -1;
    qint64 m_positionMs = 0;
    qint64 m_lastEmittedProgressMs = -1;
    qint64 m_lastEmittedSecond = -1;
    qint64 m_lastEmittedDurationSec = -1;
    qint64 m_mediaDurationMs = 0;
    bool m_muted = false;
    double m_fallbackVolume = 0.85;
    QString m_errorText;
    QString m_pendingErrorText;
    quint64 m_playGeneration = 0;
    quint64 m_queueFetchGeneration = 0;
    bool m_hasActiveStream = false;
    bool m_awaitingMediaLoad = false;
    bool m_desiredPlaying = false;
    bool m_endedAtTail = false;
    qint64 m_deferredSeekMs = -1;
    bool m_scrobbleSubmitted = false;
    bool m_nowPlayingReported = false;
    qint64 m_listenedMs = 0;
    qint64 m_lastListenSamplePosMs = -1;
    QString m_similarSongsForTrackId;
    QString m_prefetchedForTrackId;
    QVector<quint64> m_prefetchCoverIds;
    QVector<int> m_shuffleOrder;
    int m_shuffleCursor = -1;

    bool m_transcodingStream = false;
    QString m_activeFormat;
    int m_activeMaxBitRate = 0;
    qint64 m_streamOffsetMs = 0;
    bool m_restartingForSeek = false;
    qint64 m_pendingSeekTargetMs = -1;
    qint64 m_pendingSeekFromMs = -1;
    QElapsedTimer m_pendingSeekTimer;
    QTimer m_seekSettleTimer;

    QString m_sessionServerUrl;
    QString m_sessionUsername;
    QTimer m_saveStateTimer;
    bool m_playbackStateDirty = false;
    bool m_needsDurableSync = false;
    qint64 m_lastPersistedPositionMs = -1;
    qint64 m_lastCheckpointAttemptPosMs = -1;
};
