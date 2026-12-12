#include "SettingsStore.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>
#include <cmath>

#ifdef Q_OS_UNIX
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace {

constexpr int kVolumeSyncDebounceMs = 300;
constexpr qint64 kMaxCredentialBytes = 16 * 1024;
constexpr qint64 kMaxPlaybackStateBytes = 8 * 1024 * 1024;
constexpr int kPlaybackStateVersion = 1;
constexpr int kMaxSavedQueueTracks = 2000;
constexpr qint64 kMaxSavedPositionMs = 24LL * 3600 * 1000;

QString accountDigestHex(const QString& url, const QString& username) {
    QByteArray material = url.toUtf8();
    material.append('\0');
    material.append(username.toUtf8());
    return QString::fromLatin1(QCryptographicHash::hash(material, QCryptographicHash::Sha256).toHex());
}

QJsonObject serializeTrackItem(const TrackItem& track) {
    return {
        {QStringLiteral("id"), track.id},
        {QStringLiteral("title"), track.title},
        {QStringLiteral("artist"), track.artist},
        {QStringLiteral("artistId"), track.artistId},
        {QStringLiteral("album"), track.album},
        {QStringLiteral("albumId"), track.albumId},
        {QStringLiteral("coverArtId"), track.coverArtId},
        {QStringLiteral("durationSec"), std::max(0, track.durationSec)},
        {QStringLiteral("trackNumber"), std::max(0, track.trackNumber)},
        {QStringLiteral("year"), std::max(0, track.year)},
        {QStringLiteral("bitRate"), std::max(0, track.bitRate)},
        {QStringLiteral("suffix"), track.suffix},
        {QStringLiteral("starred"), track.starred},
        {QStringLiteral("created"), track.created},
        {QStringLiteral("playCount"), std::max(0, track.playCount)},
    };
}

bool deserializeTrackItem(const QJsonObject& obj, TrackItem* out) {
    if (!out) {
        return false;
    }
    const QString id = obj.value(QStringLiteral("id")).toString();
    if (id.isEmpty()) {
        return false;
    }
    TrackItem t;
    t.id = id;
    t.title = obj.value(QStringLiteral("title")).toString();
    t.artist = obj.value(QStringLiteral("artist")).toString();
    if (t.artist.isEmpty()) {
        t.artist = QStringLiteral("未知艺术家");
    }
    t.artistId = obj.value(QStringLiteral("artistId")).toString();
    t.album = obj.value(QStringLiteral("album")).toString();
    t.albumId = obj.value(QStringLiteral("albumId")).toString();
    t.coverArtId = obj.value(QStringLiteral("coverArtId")).toString();
    if (t.coverArtId.isEmpty()) {
        t.coverArtId = t.albumId;
    }
    t.durationSec = std::max(0, obj.value(QStringLiteral("durationSec")).toInt(0));
    t.trackNumber = std::max(0, obj.value(QStringLiteral("trackNumber")).toInt(0));
    t.year = std::max(0, obj.value(QStringLiteral("year")).toInt(0));
    t.bitRate = std::max(0, obj.value(QStringLiteral("bitRate")).toInt(0));
    t.suffix = obj.value(QStringLiteral("suffix")).toString();
    t.starred = obj.value(QStringLiteral("starred")).toBool(false);
    t.created = obj.value(QStringLiteral("created")).toString();
    t.playCount = std::max(0, obj.value(QStringLiteral("playCount")).toInt(0));
    t.monthGroup = MediaFormat::extractMonthGroup(t.created, t.year);
    t.durationText = MediaFormat::formatDuration(t.durationSec);
    t.audioBadge = MediaFormat::formatAudioBadge(t.suffix, t.bitRate);
    *out = std::move(t);
    return true;
}

QString sanitizeThemeMode(const QString& mode) {
    if (mode == QLatin1String("dark") || mode == QLatin1String("light") || mode == QLatin1String("system")) {
        return mode;
    }
    return QStringLiteral("system");
}

QString sanitizeAccentPreset(const QString& preset) {
    if (preset == QLatin1String("lilac") || preset == QLatin1String("sky") || preset == QLatin1String("mint")
        || preset == QLatin1String("sun") || preset == QLatin1String("rose") || preset == QLatin1String("flame")) {
        return preset;
    }
    return QStringLiteral("lilac");
}

QString sanitizeAudioFormat(const QString& format) {
    return (format == QLatin1String("mp3")) ? QStringLiteral("mp3") : QStringLiteral("raw");
}

bool ensurePrivateDir(const QString& dirPath) {
    if (dirPath.isEmpty()) {
        return false;
    }
    QDir dir;
    if (!dir.mkpath(dirPath)) {
        return false;
    }
#ifdef Q_OS_UNIX
    const QByteArray encoded = QFile::encodeName(dirPath);
    struct stat st{};
    if (::lstat(encoded.constData(), &st) != 0 || !S_ISDIR(st.st_mode) || S_ISLNK(st.st_mode)) {
        return false;
    }
    if (st.st_uid != ::geteuid()) {
        return false;
    }
    if ((st.st_mode & 0777) != 0700 && ::chmod(encoded.constData(), 0700) != 0) {
        return false;
    }
#endif
    return true;
}

QString createUniqueTempPath(const QString& dirPath, const QString& prefix) {
    const quint64 token = QRandomGenerator::system()->generate64();
    return QDir(dirPath).filePath(QStringLiteral(".%1.%2.tmp").arg(prefix).arg(token, 16, 16, QLatin1Char('0')));
}

bool writePrivateFileAtomic(const QString& filePath, const QByteArray& bytes, bool syncToDisk = true) {
    const QFileInfo fi(filePath);
    const QString parentDir = fi.absolutePath();
    if (!ensurePrivateDir(parentDir)) {
        return false;
    }
#ifdef Q_OS_UNIX
    const QByteArray targetEnc = QFile::encodeName(filePath);
    QByteArray tmpEnc;
    int fd = -1;
    for (int attempt = 0; attempt < 8 && fd < 0; ++attempt) {
        tmpEnc = QFile::encodeName(createUniqueTempPath(parentDir, fi.fileName()));
        fd = ::open(tmpEnc.constData(), O_CREAT | O_EXCL | O_WRONLY | O_NOFOLLOW | O_CLOEXEC, 0600);
        if (fd < 0 && errno != EEXIST) {
            return false;
        }
    }
    if (fd < 0) {
        return false;
    }
    const char* ptr = bytes.constData();
    qsizetype remaining = bytes.size();
    while (remaining > 0) {
        const ssize_t written = ::write(fd, ptr, static_cast<size_t>(remaining));
        if (written < 0) {
            if (errno == EINTR) {
                continue;
            }
            ::close(fd);
            ::unlink(tmpEnc.constData());
            return false;
        }
        ptr += written;
        remaining -= written;
    }
    if (syncToDisk && ::fsync(fd) != 0) {
        ::close(fd);
        ::unlink(tmpEnc.constData());
        return false;
    }
    if (::close(fd) != 0) {
        ::unlink(tmpEnc.constData());
        return false;
    }
    if (::rename(tmpEnc.constData(), targetEnc.constData()) != 0) {
        ::unlink(tmpEnc.constData());
        return false;
    }
    return true;
#else
    Q_UNUSED(syncToDisk);
    QSaveFile file(filePath);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    if (file.write(bytes) != bytes.size()) {
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        return false;
    }
    QFile::setPermissions(filePath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return true;
#endif
}

bool readPrivateFile(const QString& filePath, QByteArray* outBytes, qint64 maxBytes = kMaxCredentialBytes) {
    if (!outBytes || maxBytes <= 0) {
        return false;
    }
    outBytes->clear();
#ifdef Q_OS_UNIX
    const QByteArray enc = QFile::encodeName(filePath);
    const int fd = ::open(enc.constData(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) {
        return false;
    }
    struct stat st{};
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_uid != ::geteuid()
        || (st.st_mode & 0077) != 0 || st.st_size < 0 || st.st_size > maxBytes) {
        ::close(fd);
        return false;
    }
    QByteArray buf;
    buf.reserve(static_cast<qsizetype>(st.st_size));
    char chunk[8192];
    for (;;) {
        const ssize_t n = ::read(fd, chunk, sizeof(chunk));
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            ::close(fd);
            return false;
        }
        if (n == 0) {
            break;
        }
        if (buf.size() + n > maxBytes) {
            ::close(fd);
            return false;
        }
        buf.append(chunk, static_cast<qsizetype>(n));
    }
    ::close(fd);
    *outBytes = std::move(buf);
    return true;
#else
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly) || f.size() > maxBytes) {
        return false;
    }
    *outBytes = f.readAll();
    return true;
#endif
}

bool fuzzyDoubleEqual(double a, double b) {
    if (a == 0.0 || b == 0.0) {
        return qFuzzyIsNull(a - b);
    }
    return qFuzzyCompare(a, b);
}

}  // namespace

SettingsStore::SettingsStore(const QString& configDirOverride, QObject* parent)
    : QObject(parent)
    , m_allowLegacyMigration(configDirOverride.isEmpty()) {
    m_configDir = configDirOverride.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)
        : configDirOverride;
    ensurePrivateDir(m_configDir);
    m_settingsPath = QDir(m_configDir).filePath(QStringLiteral("settings.ini"));
    if (m_allowLegacyMigration) {
        const QString genericConfig = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
        m_legacySettingsPath = QDir(genericConfig).filePath(QStringLiteral("YesPlayMusicQt/settings.ini"));
    }

    const bool migratingLegacy = m_allowLegacyMigration
        && !QFileInfo::exists(m_settingsPath)
        && QFileInfo::exists(m_legacySettingsPath);
    const QString sourceIniPath = migratingLegacy ? m_legacySettingsPath : m_settingsPath;

    QString inlinePassword;
    bool hadInlinePassword = false;
    if (QFileInfo::exists(sourceIniPath)) {
        QSettings reader(sourceIniPath, QSettings::IniFormat);
        const QString rawUrl = reader.value(QStringLiteral("server/url")).toString();
        bool validUrl = false;
        const QString normUrl = normalizeServerUrl(rawUrl, &validUrl);
        m_savedUrl = validUrl ? normUrl : QString();
        m_savedUsername = reader.value(QStringLiteral("server/username")).toString().trimmed();
        if (m_savedUrl.isEmpty() || m_savedUsername.isEmpty()) {
            m_savedUrl.clear();
            m_savedUsername.clear();
        }
        hadInlinePassword = reader.contains(QStringLiteral("server/password"));
        inlinePassword = reader.value(QStringLiteral("server/password")).toString();

        m_themeMode = sanitizeThemeMode(reader.value(QStringLiteral("appearance/themeMode"), QStringLiteral("system")).toString());
        m_accentPreset = sanitizeAccentPreset(reader.value(QStringLiteral("appearance/accentPreset"), QStringLiteral("lilac")).toString());
        m_dynamicBackground = reader.value(QStringLiteral("appearance/dynamicBackground"), true).toBool();

        m_audioFormat = sanitizeAudioFormat(reader.value(QStringLiteral("playback/audioFormat"), QStringLiteral("raw")).toString());
        m_maxBitRate = std::max(0, reader.value(QStringLiteral("playback/maxBitRate"), 0).toInt());
        const double rawVol = reader.value(QStringLiteral("playback/volume"), 0.85).toDouble();
        m_volume = std::isfinite(rawVol) ? std::clamp(rawVol, 0.0, 1.0) : 0.85;
        m_shuffle = reader.value(QStringLiteral("playback/shuffle"), false).toBool();
        m_repeatMode = std::clamp(reader.value(QStringLiteral("playback/repeatMode"), 0).toInt(), 0, 2);
    }

    m_serverUrl = m_savedUrl;
    m_username = m_savedUsername;

    if (!m_savedUrl.isEmpty() && !m_savedUsername.isEmpty()) {
        const QString credPath = credentialPathFor(m_savedUrl, m_savedUsername);
        if (hadInlinePassword && !inlinePassword.isEmpty()) {
            m_password = inlinePassword;
            if (writePrivateFileAtomic(credPath, m_password.toUtf8()) && persistSettingsAtomically()) {
                if (migratingLegacy) {
                    clearLegacyCredentials();
                }
            }
        } else {
            QByteArray secretBytes;
            if (readPrivateFile(credPath, &secretBytes)) {
                m_password = QString::fromUtf8(secretBytes);
            }
            if ((migratingLegacy || hadInlinePassword) && persistSettingsAtomically() && migratingLegacy) {
                clearLegacyCredentials();
            }
        }
    } else if (migratingLegacy || hadInlinePassword) {
        if (persistSettingsAtomically() && migratingLegacy) {
            clearLegacyCredentials();
        }
    }

    m_syncTimer.setSingleShot(true);
    m_syncTimer.setInterval(kVolumeSyncDebounceMs);
    connect(&m_syncTimer, &QTimer::timeout, this, &SettingsStore::flush);
    if (QCoreApplication::instance()) {
        connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, &SettingsStore::flush);
    }
}

SettingsStore::~SettingsStore() {
    flush();
}

QString SettingsStore::credentialPathFor(const QString& url, const QString& username) const {
    return QDir(QDir(m_configDir).filePath(QStringLiteral("credentials")))
        .filePath(accountDigestHex(url, username) + QStringLiteral(".cred"));
}

QString SettingsStore::playbackStatePathFor(const QString& url, const QString& username) const {
    bool validUrl = false;
    const QString normalized = normalizeServerUrl(url, &validUrl);
    const QString cleanUser = username.trimmed();
    if (!validUrl || cleanUser.isEmpty()) {
        return {};
    }
    return QDir(QDir(m_configDir).filePath(QStringLiteral("playback")))
        .filePath(accountDigestHex(normalized, cleanUser) + QStringLiteral(".json"));
}

bool SettingsStore::persistSettingsAtomically() const {
    if (!ensurePrivateDir(m_configDir)) {
        return false;
    }
    const QString stagePath = createUniqueTempPath(m_configDir, QStringLiteral("settings.stage"));
    QSettings::Status writeStatus = QSettings::NoError;
    {
        QSettings writer(stagePath, QSettings::IniFormat);
        if (!m_savedUrl.isEmpty() && !m_savedUsername.isEmpty()) {
            writer.setValue(QStringLiteral("server/url"), m_savedUrl);
            writer.setValue(QStringLiteral("server/username"), m_savedUsername);
        }
        writer.setValue(QStringLiteral("appearance/themeMode"), m_themeMode);
        writer.setValue(QStringLiteral("appearance/accentPreset"), m_accentPreset);
        writer.setValue(QStringLiteral("appearance/dynamicBackground"), m_dynamicBackground);
        writer.setValue(QStringLiteral("playback/audioFormat"), m_audioFormat);
        writer.setValue(QStringLiteral("playback/maxBitRate"), m_maxBitRate);
        writer.setValue(QStringLiteral("playback/volume"), m_volume);
        writer.setValue(QStringLiteral("playback/shuffle"), m_shuffle);
        writer.setValue(QStringLiteral("playback/repeatMode"), m_repeatMode);
        writer.sync();
        writeStatus = writer.status();
    }
    if (writeStatus != QSettings::NoError) {
        QFile::remove(stagePath);
        return false;
    }
    QFile stageFile(stagePath);
    if (!stageFile.open(QIODevice::ReadOnly)) {
        QFile::remove(stagePath);
        return false;
    }
    const QByteArray serialized = stageFile.readAll();
    const bool readOk = (stageFile.error() == QFileDevice::NoError) && !serialized.isEmpty();
    stageFile.close();
    QFile::remove(stagePath);
    if (!readOk) {
        return false;
    }
    return writePrivateFileAtomic(m_settingsPath, serialized);
}

void SettingsStore::clearLegacyCredentials() const {
    if (!m_allowLegacyMigration || m_legacySettingsPath.isEmpty() || !QFileInfo::exists(m_legacySettingsPath)) {
        return;
    }
    QSettings legacy(m_legacySettingsPath, QSettings::IniFormat);
    legacy.remove(QStringLiteral("server"));
    legacy.sync();
}

void SettingsStore::scheduleFlush() {
    m_dirty = true;
    m_syncTimer.start();
}

void SettingsStore::flush() {
    m_syncTimer.stop();
    if (!m_dirty) {
        return;
    }
    if (persistSettingsAtomically()) {
        m_dirty = false;
    }
}

QString SettingsStore::normalizeServerUrl(const QString& rawUrl, bool* ok) {
    const QString trimmed = rawUrl.trimmed();
    const QUrl url = QUrl::fromUserInput(trimmed);
    const QString scheme = url.scheme().toLower();
    const bool valid = !trimmed.isEmpty()
        && url.isValid()
        && (scheme == QLatin1String("http") || scheme == QLatin1String("https"))
        && !url.host().isEmpty()
        && url.userInfo().isEmpty()
        && !url.hasQuery()
        && !url.hasFragment();

    if (ok) {
        *ok = valid;
    }
    if (!valid) {
        return {};
    }

    QUrl clean = url;
    QString path = clean.path();
    while (path.endsWith(QLatin1Char('/')) && path.size() > 1) {
        path.chop(1);
    }
    if (path == QLatin1String("/")) {
        path.clear();
    }
    clean.setPath(path);
    return clean.toString();
}

void SettingsStore::setServerUrl(const QString& url) {
    if (m_serverUrl == url) {
        return;
    }
    m_serverUrl = url;
    emit serverUrlChanged();
}

void SettingsStore::setUsername(const QString& username) {
    if (m_username == username) {
        return;
    }
    m_username = username;
    emit usernameChanged();
}

void SettingsStore::setPassword(const QString& password) {
    m_password = password;
}

bool SettingsStore::hasSavedCredentials() const {
    return !m_savedUrl.isEmpty() && !m_savedUsername.isEmpty();
}

void SettingsStore::saveCredentials(const QString& url, const QString& username, const QString& password) {
    bool validUrl = false;
    const QString normalized = normalizeServerUrl(url, &validUrl);
    const QString cleanUser = username.trimmed();
    if (!validUrl || cleanUser.isEmpty()) {
        return;
    }

    const QString prevUrl = m_savedUrl;
    const QString prevUser = m_savedUsername;

    const QString credPath = credentialPathFor(normalized, cleanUser);
    if (!password.isEmpty()) {
        if (!writePrivateFileAtomic(credPath, password.toUtf8())) {
            return;
        }
    } else {
        QFile::remove(credPath);
    }

    setServerUrl(normalized);
    setUsername(cleanUser);
    setPassword(password);

    m_savedUrl = normalized;
    m_savedUsername = cleanUser;
    m_syncTimer.stop();
    m_dirty = !persistSettingsAtomically();

    if (!m_dirty) {
        if (!prevUrl.isEmpty() && !prevUser.isEmpty() && (prevUrl != normalized || prevUser != cleanUser)) {
            QFile::remove(credentialPathFor(prevUrl, prevUser));
        }
        clearLegacyCredentials();
    }
    emit credentialsSavedChanged();
}

void SettingsStore::forgetSavedCredentials() {
    const QString prevUrl = m_savedUrl;
    const QString prevUser = m_savedUsername;
    const bool hadSaved = hasSavedCredentials();
    m_savedUrl.clear();
    m_savedUsername.clear();
    m_password.clear();
    m_syncTimer.stop();
    m_dirty = !persistSettingsAtomically();
    if (!prevUrl.isEmpty() && !prevUser.isEmpty()) {
        QFile::remove(credentialPathFor(prevUrl, prevUser));
        clearPlaybackState(prevUrl, prevUser);
    }
    if (!m_dirty) {
        clearLegacyCredentials();
    }
    if (hadSaved) {
        emit credentialsSavedChanged();
    }
}

void SettingsStore::setThemeMode(const QString& mode) {
    updatePersistedSetting(m_themeMode, sanitizeThemeMode(mode), &SettingsStore::themeModeChanged);
}

void SettingsStore::setAccentPreset(const QString& preset) {
    updatePersistedSetting(m_accentPreset, sanitizeAccentPreset(preset), &SettingsStore::accentPresetChanged);
}

void SettingsStore::setDynamicBackground(bool enabled) {
    updatePersistedSetting(m_dynamicBackground, enabled, &SettingsStore::dynamicBackgroundChanged);
}

void SettingsStore::setAudioFormat(const QString& format) {
    updatePersistedSetting(m_audioFormat, sanitizeAudioFormat(format), &SettingsStore::audioFormatChanged);
}

void SettingsStore::setMaxBitRate(int bitRate) {
    updatePersistedSetting(m_maxBitRate, std::max(0, bitRate), &SettingsStore::maxBitRateChanged);
}

void SettingsStore::setVolume(double volume) {
    if (!std::isfinite(volume)) {
        return;
    }
    const double clamped = std::clamp(volume, 0.0, 1.0);
    if (fuzzyDoubleEqual(m_volume, clamped)) {
        return;
    }
    m_volume = clamped;
    scheduleFlush();
    emit volumeChanged();
}

void SettingsStore::setShuffle(bool shuffle) {
    updatePersistedSetting(m_shuffle, shuffle, &SettingsStore::shuffleChanged);
}

void SettingsStore::setRepeatMode(int mode) {
    updatePersistedSetting(m_repeatMode, std::clamp(mode, 0, 2), &SettingsStore::repeatModeChanged);
}

SavedPlaybackState SettingsStore::loadPlaybackState(const QString& serverUrl, const QString& username) const {
    const QString path = playbackStatePathFor(serverUrl, username);
    if (path.isEmpty()) {
        return {};
    }
    QByteArray bytes;
    if (!readPrivateFile(path, &bytes, kMaxPlaybackStateBytes)) {
        return {};
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        return {};
    }

    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("version")).toInt(0) != kPlaybackStateVersion) {
        return {};
    }

    const QJsonArray queueArr = root.value(QStringLiteral("queue")).toArray();
    if (queueArr.isEmpty()) {
        return {};
    }

    const int rawCurrentIndex = root.value(QStringLiteral("currentIndex")).toInt(-1);
    const QString savedCurrentTrackId = root.value(QStringLiteral("currentTrackId")).toString();

    SavedPlaybackState state;
    const int limit = std::min<int>(queueArr.size(), kMaxSavedQueueTracks);
    state.queue.reserve(limit);
    int resolvedIndex = -1;
    for (int i = 0; i < limit; ++i) {
        const QJsonValue val = queueArr.at(i);
        if (!val.isObject()) {
            continue;
        }
        TrackItem item;
        if (!deserializeTrackItem(val.toObject(), &item)) {
            continue;
        }
        if (i == rawCurrentIndex) {
            resolvedIndex = state.queue.size();
        }
        state.queue.append(std::move(item));
    }
    if (state.queue.isEmpty()) {
        return {};
    }

    bool matchedSavedTrack = (resolvedIndex >= 0)
        && (savedCurrentTrackId.isEmpty() || state.queue.at(resolvedIndex).id == savedCurrentTrackId);
    if (!matchedSavedTrack && !savedCurrentTrackId.isEmpty()) {
        for (int i = 0; i < state.queue.size(); ++i) {
            if (state.queue.at(i).id == savedCurrentTrackId) {
                resolvedIndex = i;
                matchedSavedTrack = true;
                break;
            }
        }
    }
    if (resolvedIndex < 0) {
        if (rawCurrentIndex < 0) {
            return {};
        }
        resolvedIndex = std::clamp(rawCurrentIndex, 0, static_cast<int>(state.queue.size()) - 1);
    }

    qint64 posMs = 0;
    if (matchedSavedTrack) {
        const double rawPos = root.value(QStringLiteral("positionMs")).toDouble(0.0);
        if (std::isfinite(rawPos) && rawPos > 0.0) {
            posMs = static_cast<qint64>(std::llround(std::min(rawPos, static_cast<double>(kMaxSavedPositionMs))));
        }
        const qint64 trackDurMs = static_cast<qint64>(state.queue.at(resolvedIndex).durationSec) * 1000;
        if (trackDurMs > 0) {
            if (posMs >= trackDurMs) {
                posMs = 0;
            } else if (trackDurMs > 1000 && posMs > trackDurMs - 1000) {
                posMs = trackDurMs - 1000;
            }
        }
    }

    state.currentIndex = resolvedIndex;
    state.positionMs = posMs;
    return state;
}

bool SettingsStore::savePlaybackState(const QString& serverUrl, const QString& username, const SavedPlaybackState& state, bool syncToDisk) const {
    if (!state.isValid()) {
        return false;
    }
    const QString path = playbackStatePathFor(serverUrl, username);
    if (path.isEmpty()) {
        return false;
    }

    const int total = state.queue.size();
    int start = 0;
    int count = total;
    if (total > kMaxSavedQueueTracks) {
        start = std::clamp(state.currentIndex - kMaxSavedQueueTracks / 2, 0, total - kMaxSavedQueueTracks);
        count = kMaxSavedQueueTracks;
    }

    QJsonArray queueArr;
    int savedCurrentIndex = -1;
    QString savedCurrentTrackId;
    for (int i = 0; i < count; ++i) {
        const int srcIdx = start + i;
        const TrackItem& track = state.queue.at(srcIdx);
        if (track.id.isEmpty()) {
            continue;
        }
        if (srcIdx == state.currentIndex) {
            savedCurrentIndex = queueArr.size();
            savedCurrentTrackId = track.id;
        }
        queueArr.append(serializeTrackItem(track));
    }
    if (queueArr.isEmpty() || savedCurrentIndex < 0) {
        return false;
    }

    const QJsonObject root{
        {QStringLiteral("version"), kPlaybackStateVersion},
        {QStringLiteral("currentIndex"), savedCurrentIndex},
        {QStringLiteral("currentTrackId"), savedCurrentTrackId},
        {QStringLiteral("positionMs"), std::clamp<qint64>(state.positionMs, 0, kMaxSavedPositionMs)},
        {QStringLiteral("queue"), queueArr},
    };

    const QByteArray serialized = QJsonDocument(root).toJson(QJsonDocument::Compact);
    if (serialized.isEmpty() || serialized.size() > kMaxPlaybackStateBytes) {
        return false;
    }
    return writePrivateFileAtomic(path, serialized, syncToDisk);
}

void SettingsStore::clearPlaybackState(const QString& serverUrl, const QString& username) const {
    const QString path = playbackStatePathFor(serverUrl, username);
    if (!path.isEmpty()) {
        QFile::remove(path);
    }
}
