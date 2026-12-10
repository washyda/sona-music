#include "SubsonicClient.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMetaObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QThreadPool>
#include <QUrlQuery>
#include <QtConcurrent/QtConcurrentRun>

#include <cmath>

#ifndef SONA_APP_VERSION
#define SONA_APP_VERSION "0.2.10"
#endif

namespace {
constexpr auto kApiVersion = "1.16.1";
constexpr auto kClientName = "SonaMusic";
constexpr int kRequestTimeoutMs = 15000;
constexpr int kOffThreadJsonThresholdBytes = 16384;
constexpr qint64 kMaxJsonResponseBytes = 32LL * 1024 * 1024;

QString stripTrailingSlashes(QString url) {
    url = url.trimmed();
    while (url.endsWith(QLatin1Char('/'))) {
        url.chop(1);
    }
    return url;
}

QString jsonIdToString(const QJsonValue& val) {
    if (val.isString()) {
        return val.toString();
    }
    if (val.isDouble()) {
        const double d = val.toDouble();
        if (std::isfinite(d) && std::floor(d) == d) {
            const qint64 n = val.toInteger(-1);
            if (n >= 0) {
                return QString::number(n);
            }
        }
    }
    return {};
}

bool jsonIsStarred(const QJsonObject& obj) {
    const QJsonValue val = obj.value(QStringLiteral("starred"));
    if (val.isString()) {
        return !val.toString().trimmed().isEmpty();
    }
    if (val.isBool()) {
        return val.toBool();
    }
    if (val.isDouble()) {
        return val.toDouble() > 0.0;
    }
    return false;
}

uint32_t fnv1a32(const QByteArray& bytes) {
    uint32_t hash = 2166136261u;
    for (unsigned char c : bytes) {
        hash ^= c;
        hash *= 16777619u;
    }
    return hash;
}

struct ParsedSubsonicJson {
    QJsonObject root;
    QString error;
};

ParsedSubsonicJson parseSubsonicEnvelope(const QByteArray& bytes, const QString& endpoint) {
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        return {{}, QStringLiteral("%1 返回了无法解析的 JSON 数据。").arg(endpoint)};
    }
    const QJsonObject root = doc.object().value(QStringLiteral("subsonic-response")).toObject();
    if (root.isEmpty()) {
        return {{}, QStringLiteral("%1 响应缺少 subsonic-response 字段。").arg(endpoint)};
    }
    if (root.value(QStringLiteral("status")).toString() != QLatin1String("ok")) {
        const QString errMsg = root.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString();
        return {{}, errMsg.isEmpty() ? QStringLiteral("服务器返回未知错误。") : errMsg};
    }
    return {root, {}};
}
}  // namespace

SubsonicClient::SubsonicClient(QObject* parent)
    : QObject(parent)
    , m_gate(std::make_shared<AliveGate>()) {
    m_parsePool.setMaxThreadCount(2);
    m_parsePool.setExpiryTimeout(15000);
}

SubsonicClient::~SubsonicClient() {
    abortAllRequests();
    m_gate->invalidate();
    m_parsePool.clear();
    m_parsePool.waitForDone();
}

void SubsonicClient::abortAllRequests() {
    ++m_sessionEpoch;
    m_pendingCallbacks.clear();
    const auto replies = std::move(m_activeReplies);
    m_activeReplies.clear();
    for (QNetworkReply* reply : replies) {
        if (reply) {
            reply->disconnect(this);
            reply->abort();
            reply->deleteLater();
        }
    }
}

void SubsonicClient::setCredentials(const QString& serverUrl, const QString& username, const QString& password) {
    const QString cleanUrl = stripTrailingSlashes(serverUrl);
    if (m_serverUrl == cleanUrl && m_username == username && m_password == password) {
        return;
    }
    abortAllRequests();
    m_serverUrl = cleanUrl;
    m_username = username;
    m_password = password;
    emit credentialsChanged();
}

void SubsonicClient::clearCredentials() {
    const bool hadAny = !m_serverUrl.isEmpty() || !m_username.isEmpty() || !m_password.isEmpty();
    abortAllRequests();
    m_serverUrl.clear();
    m_username.clear();
    m_password.clear();
    if (hadAny) {
        emit credentialsChanged();
    }
}

bool SubsonicClient::hasCredentials() const {
    return !m_serverUrl.isEmpty() && !m_username.isEmpty();
}

QString SubsonicClient::generateSalt() {
    quint32 words[3];
    QRandomGenerator::system()->fillRange(words);
    const QByteArray raw(reinterpret_cast<const char*>(words), sizeof(words));
    return QString::fromLatin1(raw.toHex());
}

QString SubsonicClient::authToken(const QString& password, const QString& salt) {
    const QByteArray input = (password + salt).toUtf8();
    return QString::fromLatin1(QCryptographicHash::hash(input, QCryptographicHash::Md5).toHex());
}

QString SubsonicClient::sanitizeUrlSecrets(const QString& text) {
    static const QRegularExpression kSecretParam(QStringLiteral(R"(([?&](?:u|t|s|p)=)[^&\s"'<>]+)"));
    QString sanitized = text;
    sanitized.replace(kSecretParam, QStringLiteral(R"(\1[REDACTED])"));
    return sanitized;
}

QUrl SubsonicClient::buildUrl(const QString& endpoint, const QVector<QPair<QString, QString>>& params) const {
    QUrl url(QStringLiteral("%1/rest/%2.view").arg(m_serverUrl, endpoint));
    const QString salt = generateSalt();
    QVector<QPair<QString, QString>> allParams;
    allParams.reserve(6 + params.size());
    allParams.append({QStringLiteral("u"), m_username});
    allParams.append({QStringLiteral("t"), authToken(m_password, salt)});
    allParams.append({QStringLiteral("s"), salt});
    allParams.append({QStringLiteral("v"), QLatin1String(kApiVersion)});
    allParams.append({QStringLiteral("c"), QLatin1String(kClientName)});
    allParams.append({QStringLiteral("f"), QStringLiteral("json")});
    for (const auto& kv : params) {
        allParams.append(kv);
    }
    QStringList encodedPairs;
    encodedPairs.reserve(allParams.size());
    for (const auto& [k, v] : std::as_const(allParams)) {
        const QString ek = QString::fromLatin1(QUrl::toPercentEncoding(k));
        const QString ev = QString::fromLatin1(QUrl::toPercentEncoding(v));
        encodedPairs.append(ek + QLatin1Char('=') + ev);
    }
    url.setQuery(encodedPairs.join(QLatin1Char('&')), QUrl::StrictMode);
    return url;
}

QUrl SubsonicClient::buildStreamUrl(
    const QString& songId,
    const QString& format,
    int maxBitRate,
    int timeOffsetSec) const {
    if (!hasCredentials() || songId.isEmpty()) {
        return {};
    }
    const bool useMp3 = (format == QLatin1String("mp3"));
    QVector<QPair<QString, QString>> params{
        {QStringLiteral("id"), songId},
        {QStringLiteral("format"), useMp3 ? QStringLiteral("mp3") : QStringLiteral("raw")},
    };
    if (useMp3 && maxBitRate > 0) {
        params.append({QStringLiteral("maxBitRate"), QString::number(maxBitRate)});
    }
    if (useMp3 && timeOffsetSec > 0) {
        params.append({QStringLiteral("timeOffset"), QString::number(timeOffsetSec)});
    }
    return buildUrl(QStringLiteral("stream"), params);
}

QUrl SubsonicClient::buildCoverArtUrl(const QString& coverArtId, int size) const {
    if (!hasCredentials() || coverArtId.isEmpty()) {
        return {};
    }
    return buildUrl(
        QStringLiteral("getCoverArt"),
        {
            {QStringLiteral("id"), coverArtId},
            {QStringLiteral("size"), QString::number(size)},
        });
}

void SubsonicClient::requestJson(
    const QString& endpoint,
    const QVector<QPair<QString, QString>>& params,
    JsonCallback callback) {
    const quint64 epoch = m_sessionEpoch;
    if (!hasCredentials()) {
        if (callback) {
            const quint64 reqId = m_nextReqId++;
            m_pendingCallbacks.insert(reqId, std::move(callback));
            QMetaObject::invokeMethod(
                this,
                [this, reqId, epoch]() {
                    const auto cb = m_pendingCallbacks.take(reqId);
                    if (epoch == m_sessionEpoch && cb) {
                        cb({}, QStringLiteral("尚未配置 Navidrome 服务器凭据。"));
                    }
                },
                Qt::QueuedConnection);
        }
        return;
    }

    const quint64 reqId = m_nextReqId++;
    if (callback) {
        m_pendingCallbacks.insert(reqId, std::move(callback));
    }

    QNetworkRequest req(buildUrl(endpoint, params));
    req.setTransferTimeout(kRequestTimeoutMs);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("SonaMusic/" SONA_APP_VERSION));

    QNetworkReply* reply = m_nam.get(req);
    m_activeReplies.insert(reply);
    connect(reply, &QObject::destroyed, this, [this, reply]() {
        m_activeReplies.remove(reply);
    });
    connect(reply, &QNetworkReply::metaDataChanged, reply, [reply]() {
        const QVariant lenVar = reply->header(QNetworkRequest::ContentLengthHeader);
        if (lenVar.isValid() && lenVar.toLongLong() > kMaxJsonResponseBytes) {
            reply->setProperty("sonaOversized", true);
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::readyRead, reply, [reply]() {
        if (reply->bytesAvailable() > kMaxJsonResponseBytes) {
            reply->setProperty("sonaOversized", true);
            reply->abort();
        }
    });

    auto gate = m_gate;
    connect(reply, &QNetworkReply::finished, this, [this, gate, reply, reqId, epoch, endpoint]() {
        m_activeReplies.remove(reply);
        reply->deleteLater();
        if (epoch != m_sessionEpoch) {
            m_pendingCallbacks.remove(reqId);
            return;
        }
        const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->property("sonaOversized").toBool() || reply->bytesAvailable() > kMaxJsonResponseBytes) {
            const auto cb = m_pendingCallbacks.take(reqId);
            if (cb) {
                cb({}, QStringLiteral("%1 响应体积超出上限。").arg(endpoint));
            }
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            const QString msg = statusCode > 0
                ? QStringLiteral("%1 请求失败（HTTP %2）").arg(endpoint).arg(statusCode)
                : QStringLiteral("%1 网络请求失败：%2").arg(endpoint, sanitizeUrlSecrets(reply->errorString()));
            const auto cb = m_pendingCallbacks.take(reqId);
            if (cb) {
                cb({}, msg);
            }
            return;
        }

        const QByteArray bytes = reply->readAll();
        if (bytes.size() <= kOffThreadJsonThresholdBytes) {
            const ParsedSubsonicJson res = parseSubsonicEnvelope(bytes, endpoint);
            const auto cb = m_pendingCallbacks.take(reqId);
            if (cb) {
                cb(res.root, res.error);
            }
            return;
        }

        // Keep callback strictly on the owning thread in m_pendingCallbacks.
        (void)QtConcurrent::run(&m_parsePool, [this, gate, reqId, epoch, bytes, endpoint]() {
            if (!gate->isAlive()) {
                return;
            }
            const ParsedSubsonicJson res = parseSubsonicEnvelope(bytes, endpoint);
            gate->postTo(this, [this, reqId, epoch, res]() {
                const auto cb = m_pendingCallbacks.take(reqId);
                if (epoch == m_sessionEpoch && cb) {
                    cb(res.root, res.error);
                }
            });
        });
    });
}

void SubsonicClient::ping(std::function<void(const ServerInfoResult&, const QString&)> callback) {
    requestJson(QStringLiteral("ping"), {}, [callback = std::move(callback)](const QJsonObject& payload, const QString& error) {
        if (!error.isEmpty()) {
            callback({}, error);
            return;
        }
        ServerInfoResult info;
        info.serverType = payload.value(QStringLiteral("type")).toString();
        info.serverVersion = payload.value(QStringLiteral("serverVersion")).toString();
        info.openSubsonic = payload.value(QStringLiteral("openSubsonic")).toBool(false);
        callback(info, {});
    });
}

void SubsonicClient::getAlbumList2(
    const QString& listType,
    int size,
    int offset,
    const QString& genre,
    std::function<void(QVector<AlbumItem>, const QString&)> callback) {
    QVector<QPair<QString, QString>> params{
        {QStringLiteral("type"), listType},
        {QStringLiteral("size"), QString::number(size)},
        {QStringLiteral("offset"), QString::number(offset)},
    };
    if (!genre.isEmpty()) {
        params.append({QStringLiteral("genre"), genre});
    }
    requestJson(QStringLiteral("getAlbumList2"), params, [callback = std::move(callback)](const QJsonObject& payload, const QString& error) {
        if (!error.isEmpty()) {
            callback({}, error);
            return;
        }
        QVector<AlbumItem> albums;
        const QJsonArray arr = payload.value(QStringLiteral("albumList2")).toObject().value(QStringLiteral("album")).toArray();
        albums.reserve(arr.size());
        for (const QJsonValue& val : arr) {
            albums.append(parseAlbum(val.toObject()));
        }
        callback(std::move(albums), {});
    });
}

void SubsonicClient::getAlbum(
    const QString& albumId,
    std::function<void(AlbumItem, QVector<TrackItem>, const QString&)> callback) {
    requestJson(
        QStringLiteral("getAlbum"),
        {{QStringLiteral("id"), albumId}},
        [callback = std::move(callback)](const QJsonObject& payload, const QString& error) {
            if (!error.isEmpty()) {
                callback({}, {}, error);
                return;
            }
            const QJsonObject albumObj = payload.value(QStringLiteral("album")).toObject();
            AlbumItem album = parseAlbum(albumObj);
            QVector<TrackItem> tracks;
            const QJsonArray songArr = albumObj.value(QStringLiteral("song")).toArray();
            tracks.reserve(songArr.size());
            for (const QJsonValue& val : songArr) {
                tracks.append(parseTrack(val.toObject()));
            }
            callback(std::move(album), std::move(tracks), {});
        });
}

void SubsonicClient::getAlbumInfo2(
    const QString& albumId,
    std::function<void(const AlbumInfoResult&, const QString&)> callback) {
    requestJson(
        QStringLiteral("getAlbumInfo2"),
        {{QStringLiteral("id"), albumId}},
        [callback = std::move(callback)](const QJsonObject& payload, const QString& error) {
            if (!error.isEmpty()) {
                callback({}, error);
                return;
            }
            AlbumInfoResult info;
            const QJsonObject obj = payload.value(QStringLiteral("albumInfo")).toObject();
            info.notes = cleanEditorialText(obj.value(QStringLiteral("notes")).toString());
            callback(info, {});
        });
}

void SubsonicClient::getArtists(std::function<void(QVector<ArtistItem>, const QString&)> callback) {
    requestJson(QStringLiteral("getArtists"), {}, [callback = std::move(callback)](const QJsonObject& payload, const QString& error) {
        if (!error.isEmpty()) {
            callback({}, error);
            return;
        }
        QVector<ArtistItem> artists;
        const QJsonArray indices = payload.value(QStringLiteral("artists")).toObject().value(QStringLiteral("index")).toArray();
        for (const QJsonValue& groupVal : indices) {
            const QJsonArray arr = groupVal.toObject().value(QStringLiteral("artist")).toArray();
            for (const QJsonValue& val : arr) {
                artists.append(parseArtist(val.toObject()));
            }
        }
        callback(std::move(artists), {});
    });
}

void SubsonicClient::getArtist(
    const QString& artistId,
    std::function<void(ArtistItem, QVector<AlbumItem>, const QString&)> callback) {
    requestJson(
        QStringLiteral("getArtist"),
        {{QStringLiteral("id"), artistId}},
        [callback = std::move(callback)](const QJsonObject& payload, const QString& error) {
            if (!error.isEmpty()) {
                callback({}, {}, error);
                return;
            }
            const QJsonObject artistObj = payload.value(QStringLiteral("artist")).toObject();
            ArtistItem artist = parseArtist(artistObj);
            QVector<AlbumItem> albums;
            const QJsonArray arr = artistObj.value(QStringLiteral("album")).toArray();
            albums.reserve(arr.size());
            for (const QJsonValue& val : arr) {
                albums.append(parseAlbum(val.toObject()));
            }
            callback(std::move(artist), std::move(albums), {});
        });
}

void SubsonicClient::getArtistInfo2(
    const QString& artistId,
    std::function<void(const ArtistInfoResult&, const QString&)> callback) {
    requestJson(
        QStringLiteral("getArtistInfo2"),
        {{QStringLiteral("id"), artistId}, {QStringLiteral("count"), QStringLiteral("8")}},
        [callback = std::move(callback)](const QJsonObject& payload, const QString& error) {
            if (!error.isEmpty()) {
                callback({}, error);
                return;
            }
            const QJsonObject obj = payload.value(QStringLiteral("artistInfo2")).toObject();
            ArtistInfoResult info;
            info.biography = cleanEditorialText(obj.value(QStringLiteral("biography")).toString());
            info.largeImageUrl = obj.value(QStringLiteral("largeImageUrl")).toString();
            callback(info, {});
        });
}

void SubsonicClient::getTopSongs(
    const QString& artistName,
    int count,
    std::function<void(QVector<TrackItem>, const QString&)> callback) {
    requestJson(
        QStringLiteral("getTopSongs"),
        {{QStringLiteral("artist"), artistName}, {QStringLiteral("count"), QString::number(count)}},
        [callback = std::move(callback)](const QJsonObject& payload, const QString& error) {
            if (!error.isEmpty()) {
                callback({}, error);
                return;
            }
            QVector<TrackItem> tracks;
            const QJsonArray arr = payload.value(QStringLiteral("topSongs")).toObject().value(QStringLiteral("song")).toArray();
            tracks.reserve(arr.size());
            for (const QJsonValue& val : arr) {
                tracks.append(parseTrack(val.toObject()));
            }
            callback(std::move(tracks), {});
        });
}

void SubsonicClient::getPlaylists(std::function<void(QVector<PlaylistItem>, const QString&)> callback) {
    requestJson(QStringLiteral("getPlaylists"), {}, [callback = std::move(callback)](const QJsonObject& payload, const QString& error) {
        if (!error.isEmpty()) {
            callback({}, error);
            return;
        }
        QVector<PlaylistItem> list;
        const QJsonArray arr = payload.value(QStringLiteral("playlists")).toObject().value(QStringLiteral("playlist")).toArray();
        list.reserve(arr.size());
        for (const QJsonValue& val : arr) {
            list.append(parsePlaylist(val.toObject()));
        }
        callback(std::move(list), {});
    });
}

void SubsonicClient::getPlaylist(
    const QString& playlistId,
    std::function<void(PlaylistItem, QVector<TrackItem>, const QString&)> callback) {
    requestJson(
        QStringLiteral("getPlaylist"),
        {{QStringLiteral("id"), playlistId}},
        [callback = std::move(callback)](const QJsonObject& payload, const QString& error) {
            if (!error.isEmpty()) {
                callback({}, {}, error);
                return;
            }
            const QJsonObject plObj = payload.value(QStringLiteral("playlist")).toObject();
            PlaylistItem pl = parsePlaylist(plObj);
            QVector<TrackItem> tracks;
            const QJsonArray arr = plObj.value(QStringLiteral("entry")).toArray();
            tracks.reserve(arr.size());
            for (const QJsonValue& val : arr) {
                tracks.append(parseTrack(val.toObject()));
            }
            callback(std::move(pl), std::move(tracks), {});
        });
}

void SubsonicClient::getRandomSongs(int size, std::function<void(QVector<TrackItem>, const QString&)> callback) {
    requestJson(
        QStringLiteral("getRandomSongs"),
        {{QStringLiteral("size"), QString::number(size)}},
        [callback = std::move(callback)](const QJsonObject& payload, const QString& error) {
            if (!error.isEmpty()) {
                callback({}, error);
                return;
            }
            QVector<TrackItem> tracks;
            const QJsonArray arr = payload.value(QStringLiteral("randomSongs")).toObject().value(QStringLiteral("song")).toArray();
            tracks.reserve(arr.size());
            for (const QJsonValue& val : arr) {
                tracks.append(parseTrack(val.toObject()));
            }
            callback(std::move(tracks), {});
        });
}

void SubsonicClient::getGenres(std::function<void(QVector<GenreItem>, const QString&)> callback) {
    requestJson(QStringLiteral("getGenres"), {}, [callback = std::move(callback)](const QJsonObject& payload, const QString& error) {
        if (!error.isEmpty()) {
            callback({}, error);
            return;
        }
        QVector<GenreItem> genres;
        const QJsonArray arr = payload.value(QStringLiteral("genres")).toObject().value(QStringLiteral("genre")).toArray();
        genres.reserve(arr.size());
        for (const QJsonValue& val : arr) {
            const QJsonObject obj = val.toObject();
            GenreItem item;
            item.name = obj.value(QStringLiteral("value")).toString().trimmed();
            if (item.name.isEmpty()) {
                continue;
            }
            item.songCount = obj.value(QStringLiteral("songCount")).toInt();
            item.albumCount = obj.value(QStringLiteral("albumCount")).toInt();
            item.accentColor = MediaFormat::genreAccentColor(item.name);
            genres.append(std::move(item));
        }
        callback(std::move(genres), {});
    });
}

void SubsonicClient::getStarred2(
    std::function<void(QVector<ArtistItem>, QVector<AlbumItem>, QVector<TrackItem>, const QString&)> callback) {
    requestJson(QStringLiteral("getStarred2"), {}, [callback = std::move(callback)](const QJsonObject& payload, const QString& error) {
        if (!error.isEmpty()) {
            callback({}, {}, {}, error);
            return;
        }
        const QJsonObject starred = payload.value(QStringLiteral("starred2")).toObject();
        QVector<ArtistItem> artists;
        for (const QJsonValue& val : starred.value(QStringLiteral("artist")).toArray()) {
            ArtistItem a = parseArtist(val.toObject());
            a.starred = true;
            artists.append(std::move(a));
        }
        QVector<AlbumItem> albums;
        for (const QJsonValue& val : starred.value(QStringLiteral("album")).toArray()) {
            AlbumItem a = parseAlbum(val.toObject());
            a.starred = true;
            albums.append(std::move(a));
        }
        QVector<TrackItem> tracks;
        for (const QJsonValue& val : starred.value(QStringLiteral("song")).toArray()) {
            TrackItem t = parseTrack(val.toObject());
            t.starred = true;
            tracks.append(std::move(t));
        }
        callback(std::move(artists), std::move(albums), std::move(tracks), {});
    });
}

void SubsonicClient::getSimilarSongs2(
    const QString& songId,
    int count,
    std::function<void(QVector<TrackItem>, const QString&)> callback) {
    requestJson(
        QStringLiteral("getSimilarSongs2"),
        {{QStringLiteral("id"), songId}, {QStringLiteral("count"), QString::number(count)}},
        [callback = std::move(callback)](const QJsonObject& payload, const QString& error) {
            if (!error.isEmpty()) {
                callback({}, error);
                return;
            }
            QVector<TrackItem> tracks;
            const QJsonArray arr = payload.value(QStringLiteral("similarSongs2")).toObject().value(QStringLiteral("song")).toArray();
            tracks.reserve(arr.size());
            for (const QJsonValue& val : arr) {
                tracks.append(parseTrack(val.toObject()));
            }
            callback(std::move(tracks), {});
        });
}

void SubsonicClient::search3(
    const QString& query,
    int artistCount,
    int albumCount,
    int songCount,
    std::function<void(QVector<ArtistItem>, QVector<AlbumItem>, QVector<TrackItem>, const QString&)> callback,
    int songOffset) {
    QVector<QPair<QString, QString>> params = {
        {QStringLiteral("query"), query},
        {QStringLiteral("artistCount"), QString::number(artistCount)},
        {QStringLiteral("albumCount"), QString::number(albumCount)},
        {QStringLiteral("songCount"), QString::number(songCount)},
    };
    if (songOffset > 0) {
        params.append({QStringLiteral("songOffset"), QString::number(songOffset)});
    }
    requestJson(
        QStringLiteral("search3"),
        params,
        [callback = std::move(callback)](const QJsonObject& payload, const QString& error) {
            if (!error.isEmpty()) {
                callback({}, {}, {}, error);
                return;
            }
            const QJsonObject result = payload.value(QStringLiteral("searchResult3")).toObject();
            QVector<ArtistItem> artists;
            for (const QJsonValue& val : result.value(QStringLiteral("artist")).toArray()) {
                artists.append(parseArtist(val.toObject()));
            }
            QVector<AlbumItem> albums;
            for (const QJsonValue& val : result.value(QStringLiteral("album")).toArray()) {
                albums.append(parseAlbum(val.toObject()));
            }
            QVector<TrackItem> tracks;
            for (const QJsonValue& val : result.value(QStringLiteral("song")).toArray()) {
                tracks.append(parseTrack(val.toObject()));
            }
            callback(std::move(artists), std::move(albums), std::move(tracks), {});
        });
}

void SubsonicClient::setStarred(
    const QString& kind,
    const QString& id,
    bool starred,
    std::function<void(const QString&)> callback) {
    QString paramKey = QStringLiteral("id");
    if (kind == QLatin1String("album")) {
        paramKey = QStringLiteral("albumId");
    } else if (kind == QLatin1String("artist")) {
        paramKey = QStringLiteral("artistId");
    }
    requestJson(
        starred ? QStringLiteral("star") : QStringLiteral("unstar"),
        {{paramKey, id}},
        [callback = std::move(callback)](const QJsonObject&, const QString& error) {
            if (callback) {
                callback(error);
            }
        });
}

void SubsonicClient::getLyricsBySongId(
    const QString& songId,
    std::function<void(const QJsonObject&, const QString&)> callback) {
    requestJson(
        QStringLiteral("getLyricsBySongId"),
        {{QStringLiteral("id"), songId}, {QStringLiteral("enhanced"), QStringLiteral("true")}},
        std::move(callback));
}

void SubsonicClient::getLyricsFallback(
    const QString& artist,
    const QString& title,
    std::function<void(const QString&, const QString&)> callback) {
    requestJson(
        QStringLiteral("getLyrics"),
        {{QStringLiteral("artist"), artist}, {QStringLiteral("title"), title}},
        [callback = std::move(callback)](const QJsonObject& payload, const QString& error) {
            if (!error.isEmpty()) {
                callback({}, error);
                return;
            }
            const QString content = payload.value(QStringLiteral("lyrics")).toObject().value(QStringLiteral("value")).toString();
            callback(content, {});
        });
}

void SubsonicClient::scrobble(const QString& songId, bool submission) {
    if (songId.isEmpty() || !hasCredentials()) {
        return;
    }
    requestJson(
        QStringLiteral("scrobble"),
        {
            {QStringLiteral("id"), songId},
            {QStringLiteral("time"), QString::number(QDateTime::currentMSecsSinceEpoch())},
            {QStringLiteral("submission"), submission ? QStringLiteral("true") : QStringLiteral("false")},
        },
        nullptr);
}

QString SubsonicClient::cleanEditorialText(const QString& raw) {
    QString cleaned = raw;
    // Decode entities before stripping HTML tags (decoding &amp; last prevents single-pass double-unescape).
    for (int pass = 0; pass < 2; ++pass) {
        const QString prev = cleaned;
        cleaned.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
        cleaned.replace(QStringLiteral("&apos;"), QStringLiteral("'"));
        cleaned.replace(QStringLiteral("&#39;"), QStringLiteral("'"));
        cleaned.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
        cleaned.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
        cleaned.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
        static const QRegularExpression kHtmlTags(QStringLiteral("<[^>]*>"));
        cleaned.replace(kHtmlTags, QString());
        if (cleaned == prev) {
            break;
        }
    }
    const int readMore = cleaned.indexOf(QStringLiteral("Read more on Last.fm"));
    if (readMore >= 0) {
        cleaned = cleaned.left(readMore);
    }
    return cleaned.trimmed();
}

TrackItem SubsonicClient::parseTrack(const QJsonObject& obj) {
    TrackItem t;
    t.id = jsonIdToString(obj.value(QStringLiteral("id")));
    t.title = obj.value(QStringLiteral("title")).toString();
    t.artist = obj.value(QStringLiteral("artist")).toString();
    if (t.artist.isEmpty()) {
        t.artist = QStringLiteral("未知艺术家");
    }
    t.artistId = jsonIdToString(obj.value(QStringLiteral("artistId")));
    t.album = obj.value(QStringLiteral("album")).toString();
    t.albumId = jsonIdToString(obj.value(QStringLiteral("albumId")));
    t.coverArtId = jsonIdToString(obj.value(QStringLiteral("coverArt")));
    if (t.coverArtId.isEmpty()) {
        t.coverArtId = t.albumId;
    }
    t.durationSec = obj.value(QStringLiteral("duration")).toInt();
    t.trackNumber = obj.value(QStringLiteral("track")).toInt();
    t.year = obj.value(QStringLiteral("year")).toInt();
    t.bitRate = obj.value(QStringLiteral("bitRate")).toInt();
    t.suffix = obj.value(QStringLiteral("suffix")).toString();
    t.starred = jsonIsStarred(obj);
    t.created = obj.value(QStringLiteral("created")).toString();
    t.monthGroup = MediaFormat::extractMonthGroup(t.created, t.year);
    t.durationText = MediaFormat::formatDuration(t.durationSec);
    t.audioBadge = MediaFormat::formatAudioBadge(t.suffix, t.bitRate);
    t.playCount = obj.value(QStringLiteral("playCount")).toInt();
    return t;
}

AlbumItem SubsonicClient::parseAlbum(const QJsonObject& obj) {
    AlbumItem a;
    a.id = jsonIdToString(obj.value(QStringLiteral("id")));
    a.name = obj.value(QStringLiteral("name")).toString();
    if (a.name.isEmpty()) {
        a.name = obj.value(QStringLiteral("title")).toString();
    }
    a.artist = obj.value(QStringLiteral("artist")).toString();
    if (a.artist.isEmpty()) {
        a.artist = QStringLiteral("未知艺术家");
    }
    a.artistId = jsonIdToString(obj.value(QStringLiteral("artistId")));
    a.coverArtId = jsonIdToString(obj.value(QStringLiteral("coverArt")));
    if (a.coverArtId.isEmpty()) {
        a.coverArtId = a.id;
    }
    a.year = obj.value(QStringLiteral("year")).toInt();
    a.songCount = obj.value(QStringLiteral("songCount")).toInt();
    a.durationSec = obj.value(QStringLiteral("duration")).toInt();
    a.genre = obj.value(QStringLiteral("genre")).toString();
    a.playCount = obj.value(QStringLiteral("playCount")).toInt();
    a.starred = jsonIsStarred(obj);
    a.created = obj.value(QStringLiteral("created")).toString();

    const QString spineKey = a.id + QLatin1Char(':') + a.name;
    a.spineColor = MediaFormat::albumSpineColor(spineKey);
    const uint32_t h = fnv1a32(spineKey.toUtf8());
    a.spineWidth = 36 + static_cast<int>(h % 14);
    a.spineHeight = 188 + static_cast<int>((h >> 4) % 28);
    return a;
}

ArtistItem SubsonicClient::parseArtist(const QJsonObject& obj) {
    ArtistItem a;
    a.id = jsonIdToString(obj.value(QStringLiteral("id")));
    a.name = obj.value(QStringLiteral("name")).toString();
    a.coverArtId = jsonIdToString(obj.value(QStringLiteral("coverArt")));
    a.albumCount = obj.value(QStringLiteral("albumCount")).toInt();
    a.starred = jsonIsStarred(obj);
    return a;
}

PlaylistItem SubsonicClient::parsePlaylist(const QJsonObject& obj) {
    PlaylistItem p;
    p.id = jsonIdToString(obj.value(QStringLiteral("id")));
    p.name = obj.value(QStringLiteral("name")).toString();
    p.coverArtId = jsonIdToString(obj.value(QStringLiteral("coverArt")));
    p.songCount = obj.value(QStringLiteral("songCount")).toInt();
    p.durationSec = obj.value(QStringLiteral("duration")).toInt();
    p.comment = obj.value(QStringLiteral("comment")).toString();
    return p;
}
