#pragma once

#include "AsyncGate.h"
#include "Models.h"

#include <QHash>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPair>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QThreadPool>
#include <QUrl>
#include <QVector>
#include <functional>
#include <memory>

class QNetworkReply;

struct ServerInfoResult {
    QString serverType;
    QString serverVersion;
    bool openSubsonic = false;
};

struct ArtistInfoResult {
    QString biography;
    QString largeImageUrl;
};

struct AlbumInfoResult {
    QString notes;
};

class SubsonicClient : public QObject {
    Q_OBJECT

public:
    explicit SubsonicClient(QObject* parent = nullptr);
    ~SubsonicClient() override;

    void setCredentials(const QString& serverUrl, const QString& username, const QString& password);
    void clearCredentials();
    void abortAllRequests();
    bool hasCredentials() const;
    QString serverUrl() const { return m_serverUrl; }
    QString username() const { return m_username; }

    QUrl buildStreamUrl(const QString& songId, const QString& format, int maxBitRate, int timeOffsetSec = 0) const;
    QUrl buildCoverArtUrl(const QString& coverArtId, int size = 300) const;

    void ping(std::function<void(const ServerInfoResult&, const QString& error)> callback);

    void getAlbumList2(
        const QString& listType,
        int size,
        int offset,
        const QString& genre,
        std::function<void(QVector<AlbumItem>, const QString& error)> callback);

    void getAlbum(
        const QString& albumId,
        std::function<void(AlbumItem, QVector<TrackItem>, const QString& error)> callback);

    void getAlbumInfo2(
        const QString& albumId,
        std::function<void(const AlbumInfoResult&, const QString& error)> callback);

    void getArtists(
        std::function<void(QVector<ArtistItem>, const QString& error)> callback);

    void getArtist(
        const QString& artistId,
        std::function<void(ArtistItem, QVector<AlbumItem>, const QString& error)> callback);

    void getArtistInfo2(
        const QString& artistId,
        std::function<void(const ArtistInfoResult&, const QString& error)> callback);

    void getTopSongs(
        const QString& artistName,
        int count,
        std::function<void(QVector<TrackItem>, const QString& error)> callback);

    void getPlaylists(
        std::function<void(QVector<PlaylistItem>, const QString& error)> callback);

    void getPlaylist(
        const QString& playlistId,
        std::function<void(PlaylistItem, QVector<TrackItem>, const QString& error)> callback);

    void getRandomSongs(
        int size,
        std::function<void(QVector<TrackItem>, const QString& error)> callback);

    void getGenres(
        std::function<void(QVector<GenreItem>, const QString& error)> callback);

    void getStarred2(
        std::function<void(QVector<ArtistItem>, QVector<AlbumItem>, QVector<TrackItem>, const QString& error)> callback);

    void getSimilarSongs2(
        const QString& songId,
        int count,
        std::function<void(QVector<TrackItem>, const QString& error)> callback);

    void search3(
        const QString& query,
        int artistCount,
        int albumCount,
        int songCount,
        std::function<void(QVector<ArtistItem>, QVector<AlbumItem>, QVector<TrackItem>, const QString& error)> callback,
        int songOffset = 0);

    void setStarred(
        const QString& kind,
        const QString& id,
        bool starred,
        std::function<void(const QString& error)> callback);

    void getLyricsBySongId(
        const QString& songId,
        std::function<void(const QJsonObject& responseObj, const QString& error)> callback);

    void getLyricsFallback(
        const QString& artist,
        const QString& title,
        std::function<void(const QString& plainLyrics, const QString& error)> callback);

    void scrobble(const QString& songId, bool submission);

    static QString cleanEditorialText(const QString& raw);
    static QString sanitizeUrlSecrets(const QString& text);
    QUrl buildUrl(const QString& endpoint, const QVector<QPair<QString, QString>>& params = {}) const;

signals:
    void credentialsChanged();

private:
    using JsonCallback = std::function<void(const QJsonObject& payload, const QString& error)>;
    void requestJson(
        const QString& endpoint,
        const QVector<QPair<QString, QString>>& params,
        JsonCallback callback);

    static QString generateSalt();
    static QString authToken(const QString& password, const QString& salt);
    static TrackItem parseTrack(const QJsonObject& obj);
    static AlbumItem parseAlbum(const QJsonObject& obj);
    static ArtistItem parseArtist(const QJsonObject& obj);
    static PlaylistItem parsePlaylist(const QJsonObject& obj);

    QNetworkAccessManager m_nam;
    QString m_serverUrl;
    QString m_username;
    QString m_password;
    std::shared_ptr<AliveGate> m_gate;
    quint64 m_sessionEpoch = 0;
    quint64 m_nextReqId = 1;
    QSet<QNetworkReply*> m_activeReplies;
    QHash<quint64, JsonCallback> m_pendingCallbacks;

    // Must remain last so JSON parse workers stop before any other member tears down.
    QThreadPool m_parsePool;
};
