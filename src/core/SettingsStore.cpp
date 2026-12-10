#include "SettingsStore.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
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

bool writePrivateFileAtomic(const QString& filePath, const QByteArray& bytes) {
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
    if (::fsync(fd) != 0) {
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

bool readPrivateFile(const QString& filePath, QByteArray* outBytes) {
    if (!outBytes) {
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
        || (st.st_mode & 0077) != 0 || st.st_size < 0 || st.st_size > kMaxCredentialBytes) {
        ::close(fd);
        return false;
    }
    QByteArray buf;
    buf.reserve(static_cast<qsizetype>(st.st_size));
    char chunk[1024];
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
        if (buf.size() + n > kMaxCredentialBytes) {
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
    if (!f.open(QIODevice::ReadOnly) || f.size() > kMaxCredentialBytes) {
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
    QByteArray material = url.toUtf8();
    material.append('\0');
    material.append(username.toUtf8());
    const QByteArray digest = QCryptographicHash::hash(material, QCryptographicHash::Sha256).toHex();
    const QString credDir = QDir(m_configDir).filePath(QStringLiteral("credentials"));
    return QDir(credDir).filePath(QString::fromLatin1(digest) + QStringLiteral(".cred"));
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
    }
    if (!m_dirty) {
        clearLegacyCredentials();
    }
    if (hadSaved) {
        emit credentialsSavedChanged();
    }
}

void SettingsStore::setThemeMode(const QString& mode) {
    const QString sanitized = sanitizeThemeMode(mode);
    if (m_themeMode == sanitized) {
        return;
    }
    m_themeMode = sanitized;
    m_dirty = !persistSettingsAtomically();
    emit themeModeChanged();
}

void SettingsStore::setAccentPreset(const QString& preset) {
    const QString sanitized = sanitizeAccentPreset(preset);
    if (m_accentPreset == sanitized) {
        return;
    }
    m_accentPreset = sanitized;
    m_dirty = !persistSettingsAtomically();
    emit accentPresetChanged();
}

void SettingsStore::setDynamicBackground(bool enabled) {
    if (m_dynamicBackground == enabled) {
        return;
    }
    m_dynamicBackground = enabled;
    m_dirty = !persistSettingsAtomically();
    emit dynamicBackgroundChanged();
}

void SettingsStore::setAudioFormat(const QString& format) {
    const QString sanitized = sanitizeAudioFormat(format);
    if (m_audioFormat == sanitized) {
        return;
    }
    m_audioFormat = sanitized;
    m_dirty = !persistSettingsAtomically();
    emit audioFormatChanged();
}

void SettingsStore::setMaxBitRate(int bitRate) {
    const int normalized = (bitRate <= 0) ? 0 : bitRate;
    if (m_maxBitRate == normalized) {
        return;
    }
    m_maxBitRate = normalized;
    m_dirty = !persistSettingsAtomically();
    emit maxBitRateChanged();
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
    if (m_shuffle == shuffle) {
        return;
    }
    m_shuffle = shuffle;
    m_dirty = !persistSettingsAtomically();
    emit shuffleChanged();
}

void SettingsStore::setRepeatMode(int mode) {
    const int clamped = std::clamp(mode, 0, 2);
    if (m_repeatMode == clamped) {
        return;
    }
    m_repeatMode = clamped;
    m_dirty = !persistSettingsAtomically();
    emit repeatModeChanged();
}
