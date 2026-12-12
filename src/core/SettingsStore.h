#pragma once

#include "Models.h"

#include <QObject>
#include <QString>
#include <QTimer>
#include <QVector>

struct SavedPlaybackState {
    QVector<TrackItem> queue;
    int currentIndex = -1;
    qint64 positionMs = 0;

    bool isValid() const {
        return !queue.isEmpty() && currentIndex >= 0 && currentIndex < queue.size();
    }
};

class SettingsStore : public QObject {
    Q_OBJECT

    Q_PROPERTY(QString serverUrl READ serverUrl WRITE setServerUrl NOTIFY serverUrlChanged)
    Q_PROPERTY(QString username READ username WRITE setUsername NOTIFY usernameChanged)
    Q_PROPERTY(bool hasSavedCredentials READ hasSavedCredentials NOTIFY credentialsSavedChanged)

    Q_PROPERTY(QString themeMode READ themeMode WRITE setThemeMode NOTIFY themeModeChanged)
    Q_PROPERTY(QString accentPreset READ accentPreset WRITE setAccentPreset NOTIFY accentPresetChanged)
    Q_PROPERTY(bool dynamicBackground READ dynamicBackground WRITE setDynamicBackground NOTIFY dynamicBackgroundChanged)

    Q_PROPERTY(QString audioFormat READ audioFormat WRITE setAudioFormat NOTIFY audioFormatChanged)
    Q_PROPERTY(int maxBitRate READ maxBitRate WRITE setMaxBitRate NOTIFY maxBitRateChanged)

    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(bool shuffle READ shuffle WRITE setShuffle NOTIFY shuffleChanged)
    Q_PROPERTY(int repeatMode READ repeatMode WRITE setRepeatMode NOTIFY repeatModeChanged)

public:
    explicit SettingsStore(const QString& configDirOverride = {}, QObject* parent = nullptr);
    ~SettingsStore() override;

    QString serverUrl() const { return m_serverUrl; }
    void setServerUrl(const QString& url);

    QString username() const { return m_username; }
    void setUsername(const QString& username);

    // Kept off the QML property surface; C++ auto-connect retrieves the saved secret directly.
    QString password() const { return m_password; }
    void setPassword(const QString& password);

    bool hasSavedCredentials() const;
    QString configDir() const { return m_configDir; }
    QString settingsPath() const { return m_settingsPath; }

    QString themeMode() const { return m_themeMode; }
    void setThemeMode(const QString& mode);

    QString accentPreset() const { return m_accentPreset; }
    void setAccentPreset(const QString& preset);

    bool dynamicBackground() const { return m_dynamicBackground; }
    void setDynamicBackground(bool enabled);

    QString audioFormat() const { return m_audioFormat; }
    void setAudioFormat(const QString& format);

    int maxBitRate() const { return m_maxBitRate; }
    void setMaxBitRate(int bitRate);

    double volume() const { return m_volume; }
    void setVolume(double volume);

    bool shuffle() const { return m_shuffle; }
    void setShuffle(bool shuffle);

    int repeatMode() const { return m_repeatMode; }
    void setRepeatMode(int mode);

    Q_INVOKABLE void saveCredentials(const QString& url, const QString& username, const QString& password);
    Q_INVOKABLE void forgetSavedCredentials();
    Q_INVOKABLE void flush();
    Q_INVOKABLE static QString normalizeServerUrl(const QString& rawUrl, bool* ok = nullptr);

    SavedPlaybackState loadPlaybackState(const QString& serverUrl, const QString& username) const;
    bool savePlaybackState(const QString& serverUrl, const QString& username, const SavedPlaybackState& state, bool syncToDisk = true) const;
    void clearPlaybackState(const QString& serverUrl, const QString& username) const;

signals:
    void serverUrlChanged();
    void usernameChanged();
    void credentialsSavedChanged();
    void themeModeChanged();
    void accentPresetChanged();
    void dynamicBackgroundChanged();
    void audioFormatChanged();
    void maxBitRateChanged();
    void volumeChanged();
    void shuffleChanged();
    void repeatModeChanged();

private:
    template <typename T, typename Signal>
    void updatePersistedSetting(T& field, T value, Signal signal) {
        if (field == value) {
            return;
        }
        field = std::move(value);
        m_dirty = !persistSettingsAtomically();
        emit (this->*signal)();
    }

    bool persistSettingsAtomically() const;
    void scheduleFlush();
    void clearLegacyCredentials() const;
    QString credentialPathFor(const QString& url, const QString& username) const;
    QString playbackStatePathFor(const QString& url, const QString& username) const;

    QString m_configDir;
    QString m_settingsPath;
    QString m_legacySettingsPath;
    bool m_allowLegacyMigration = false;
    bool m_dirty = false;
    QTimer m_syncTimer;

    QString m_savedUrl;
    QString m_savedUsername;

    QString m_serverUrl;
    QString m_username;
    QString m_password;
    QString m_themeMode = QStringLiteral("system");
    QString m_accentPreset = QStringLiteral("lilac");
    bool m_dynamicBackground = true;
    QString m_audioFormat = QStringLiteral("raw");
    int m_maxBitRate = 0;
    double m_volume = 0.85;
    bool m_shuffle = false;
    int m_repeatMode = 0;
};
