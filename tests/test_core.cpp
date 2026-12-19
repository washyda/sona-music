#include "test_core.h"

#include "core/CoverColorExtractor.h"
#include "core/CoverImageProvider.h"
#include "core/LibraryController.h"
#include "core/LyricsController.h"
#include "core/MediaRuntime.h"
#include "core/Models.h"
#include "core/PlayerController.h"
#include "core/SettingsStore.h"
#include "core/SubsonicClient.h"

#include <QBuffer>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMediaDevices>
#include <QObject>
#include <QQuickImageResponse>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QThread>
#include <QtEndian>
#include <QtTest/QtTest>

#include <memory>

#ifdef Q_OS_UNIX
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace {
TrackItem makeTestTrack(
    const QString& id,
    const QString& title,
    int durationSec,
    const QString& suffix = QStringLiteral("flac"),
    int bitRate = 950,
    bool starred = false) {
    TrackItem t;
    t.id = id;
    t.title = title;
    t.artist = QStringLiteral("Artist %1").arg(id);
    t.artistId = QStringLiteral("ar-%1").arg(id);
    t.album = QStringLiteral("Album %1").arg(id);
    t.albumId = QStringLiteral("al-%1").arg(id);
    t.coverArtId = QStringLiteral("cov-%1").arg(id);
    t.durationSec = durationSec;
    t.trackNumber = 2;
    t.year = 2024;
    t.bitRate = bitRate;
    t.suffix = suffix;
    t.starred = starred;
    t.created = QStringLiteral("2024-06-15T12:00:00Z");
    t.playCount = 7;
    return t;
}

void sendHttpResponse(QTcpSocket* sock, const QByteArray& body, const QByteArray& contentType = "application/json") {
    const QByteArray resp =
        "HTTP/1.1 200 OK\r\nContent-Type: " + contentType
        + "\r\nContent-Length: " + QByteArray::number(body.size())
        + "\r\nConnection: close\r\n\r\n" + body;
    sock->write(resp);
    sock->flush();
    sock->disconnectFromHost();
}

QByteArray buildSilentWav(int durationSec = 6, int sampleRate = 8000) {
    const quint16 channels = 1;
    const quint16 bitsPerSample = 16;
    const quint32 dataSize = static_cast<quint32>(durationSec * sampleRate * channels * (bitsPerSample / 8));
    const quint32 riffSize = 36 + dataSize;
    const quint32 byteRate = static_cast<quint32>(sampleRate * channels * (bitsPerSample / 8));
    const quint16 blockAlign = static_cast<quint16>(channels * (bitsPerSample / 8));

    QByteArray wav;
    wav.reserve(static_cast<int>(44 + dataSize));
    auto appendU16 = [&wav](quint16 v) {
        char buf[2];
        qToLittleEndian(v, buf);
        wav.append(buf, 2);
    };
    auto appendU32 = [&wav](quint32 v) {
        char buf[4];
        qToLittleEndian(v, buf);
        wav.append(buf, 4);
    };

    wav.append("RIFF", 4);
    appendU32(riffSize);
    wav.append("WAVEfmt ", 8);
    appendU32(16);
    appendU16(1);  // PCM
    appendU16(channels);
    appendU32(static_cast<quint32>(sampleRate));
    appendU32(byteRate);
    appendU16(blockAlign);
    appendU16(bitsPerSample);
    wav.append("data", 4);
    appendU32(dataSize);
    wav.append(QByteArray(static_cast<int>(dataSize), '\0'));
    return wav;
}

class ThreadedAudioServer {
public:
    explicit ThreadedAudioServer(QByteArray audioBytes)
        : m_audioBytes(std::move(audioBytes)) {}

    ~ThreadedAudioServer() { stop(); }

    bool start() {
        m_thread = std::make_unique<QThread>();
        m_worker = new QObject();
        m_worker->moveToThread(m_thread.get());
        m_thread->start();

        quint16 boundPort = 0;
        QMetaObject::invokeMethod(
            m_worker,
            [this, &boundPort]() {
                m_server = new QTcpServer(m_worker);
                if (!m_server->listen(QHostAddress::LocalHost, 0)) {
                    return;
                }
                boundPort = m_server->serverPort();
                QObject::connect(m_server, &QTcpServer::newConnection, m_server, [this]() {
                    while (QTcpSocket* sock = m_server->nextPendingConnection()) {
                        QObject::connect(sock, &QTcpSocket::readyRead, sock, [this, sock]() {
                            const QByteArray req = sock->readAll();
                            if (req.contains("/rest/stream.view")) {
                                if (req.contains("id=broken")) {
                                    const QByteArray resp =
                                        "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
                                    sock->write(resp);
                                    sock->flush();
                                    sock->disconnectFromHost();
                                    return;
                                }
                                // Serve chunked without Accept-Ranges to mirror Navidrome transcoding streams.
                                QByteArray resp =
                                    "HTTP/1.1 200 OK\r\n"
                                    "Content-Type: audio/wav\r\n"
                                    "Transfer-Encoding: chunked\r\n"
                                    "Connection: close\r\n\r\n";
                                for (qsizetype off = 0; off < m_audioBytes.size(); off += 16384) {
                                    const QByteArray chunk = m_audioBytes.mid(off, 16384);
                                    resp.append(QByteArray::number(chunk.size(), 16));
                                    resp.append("\r\n");
                                    resp.append(chunk);
                                    resp.append("\r\n");
                                }
                                resp.append("0\r\n\r\n");
                                sock->write(resp);
                                sock->flush();
                                sock->disconnectFromHost();
                                return;
                            }
                            QByteArray body = R"({"subsonic-response":{"status":"ok"}})";
                            if (req.contains("/rest/getSimilarSongs2.view")) {
                                body = R"({"subsonic-response":{"status":"ok","similarSongs2":{"song":[]}}})";
                            } else if (req.contains("/rest/getLyricsBySongId.view")) {
                                body = R"({"subsonic-response":{"status":"ok","lyricsList":{"structuredLyrics":[]}}})";
                            }
                            sendHttpResponse(sock, body);
                        });
                        QObject::connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
                    }
                });
            },
            Qt::BlockingQueuedConnection);
        m_port = boundPort;
        return m_port != 0;
    }

    void stop() {
        if (!m_thread) {
            return;
        }
        if (m_worker) {
            QMetaObject::invokeMethod(
                m_worker,
                [this]() {
                    if (m_server) {
                        m_server->close();
                    }
                    delete m_worker;
                    m_worker = nullptr;
                    m_server = nullptr;
                },
                Qt::BlockingQueuedConnection);
        }
        m_thread->quit();
        m_thread->wait();
        m_thread.reset();
    }

    quint16 port() const { return m_port; }

private:
    QByteArray m_audioBytes;
    std::unique_ptr<QThread> m_thread;
    QObject* m_worker = nullptr;
    QTcpServer* m_server = nullptr;
    quint16 m_port = 0;
};
}  // namespace

void SonaCoreTests::initTestCase() {
    configureAudioOnlyMediaRuntime();
}

void SonaCoreTests::pagedModelReleasesStorage() {
    TrackListModel tracks;
    QSignalSpy inserted(&tracks, &QAbstractItemModel::rowsInserted);
    for (int page = 0; page < 8; ++page) {
        QVector<TrackItem> batch(128);
        batch.first().id = QString::number(page);
        tracks.appendItems(std::move(batch));
    }
    QCOMPARE(inserted.count(), 8);
    QCOMPARE(tracks.count(), 1024);
    TrackListModel queue;
    queue.setItems(tracks.items());
    QVERIFY(!queue.setStarred("missing", true));
    QVERIFY(!queue.syncStarredSet({}));
    QVERIFY(queue.items().isSharedWith(tracks.items()));
    QVERIFY(queue.setStarred("7", true));
    QVERIFY(!tracks.items().at(896).starred);
    QVERIFY(queue.items().at(896).starred);
    const auto snapshot = tracks.items();
    tracks.clear();
    QCOMPARE(tracks.items().capacity(), 0);
    QCOMPARE(snapshot.size(), 1024);
    QCOMPARE(queue.items().at(896).id, QStringLiteral("7"));
}

void SonaCoreTests::playlistGetAndArtistInitial() {
        static_assert(AlbumListModel::StarredRole == 267, "Keep RecordShelfView.qml StarredRole check in sync");

        PlaylistListModel playlists;
        QVERIFY(playlists.get(0).isEmpty());
        QVERIFY(playlists.get(-1).isEmpty());

        PlaylistItem item;
        item.id = QStringLiteral("pl-42");
        item.name = QStringLiteral("Late Night");
        item.coverArtId = QStringLiteral("cov-9");
        item.songCount = 12;
        item.durationSec = 2400;
        item.comment = QStringLiteral("chill");
        playlists.setItems({item});

        const QVariantMap row = playlists.get(0);
        QCOMPARE(row.value(QStringLiteral("playlistId")).toString(), QStringLiteral("pl-42"));
        QCOMPARE(row.value(QStringLiteral("name")).toString(), QStringLiteral("Late Night"));
        QCOMPARE(row.value(QStringLiteral("coverArtId")).toString(), QStringLiteral("cov-9"));
        QCOMPARE(row.value(QStringLiteral("songCount")).toInt(), 12);
        QVERIFY(playlists.get(1).isEmpty());

        ArtistListModel artists;
        ArtistItem nonBmp;
        nonBmp.id = QStringLiteral("ar-1");
        nonBmp.name = QString::fromUtf8("\xF0\x9F\x8E\xB5" "Band");
        artists.setItems({nonBmp});
        const QString initial = artists.data(artists.index(0, 0), ArtistListModel::InitialRole).toString();
        QCOMPARE(initial, QString::fromUtf8("\xF0\x9F\x8E\xB5"));
    }

void SonaCoreTests::subsonicEncodingSanitizationAndEditorial() {
        SubsonicClient client;
        client.setCredentials(QStringLiteral("https://music.example.com///"), QStringLiteral("a+b%20c"), QStringLiteral("s3cr3t"));
        QCOMPARE(client.serverUrl(), QStringLiteral("https://music.example.com"));

        const QUrl url = client.buildUrl(
            QStringLiteral("search3"),
            {{QStringLiteral("query"), QStringLiteral("Florence + The Machine 100% %2F & =")}});
        const QString rawQuery = url.query(QUrl::FullyEncoded);
        QVERIFY2(rawQuery.contains(QStringLiteral("u=a%2Bb%2520c")), qPrintable(rawQuery));
        QVERIFY2(rawQuery.contains(QStringLiteral("Florence%20%2B%20The%20Machine%20100%25%20%252F%20%26%20%3D")), qPrintable(rawQuery));

        const QString err = QStringLiteral("Error downloading https://host/rest/ping.view?u=alice&t=deadbeef&s=12345&f=json - timeout");
        const QString cleanErr = SubsonicClient::sanitizeUrlSecrets(err);
        QVERIFY(!cleanErr.contains(QStringLiteral("alice")));
        QVERIFY(!cleanErr.contains(QStringLiteral("deadbeef")));
        QVERIFY(!cleanErr.contains(QStringLiteral("12345")));
        QVERIFY(cleanErr.contains(QStringLiteral("f=json")));

        const QString dirtyBio = QStringLiteral("Hello &lt;img src=&quot;http://evil/x.png&quot;&gt; &amp;lt;b&amp;gt;world&amp;lt;/b&amp;gt; <a href='x'>Read more on Last.fm</a>");
        const QString cleanBio = SubsonicClient::cleanEditorialText(dirtyBio);
        QVERIFY2(!cleanBio.contains(QLatin1Char('<')), qPrintable(cleanBio));
        QVERIFY2(!cleanBio.contains(QLatin1Char('>')), qPrintable(cleanBio));
        QCOMPARE(cleanBio, QStringLiteral("Hello  world"));

        // Numeric JSON IDs, boolean starred flags, and scrobble time= parameter
        QTcpServer compatServer;
        QVERIFY(compatServer.listen(QHostAddress::LocalHost, 0));
        QByteArray lastScrobbleReq;
        connect(&compatServer, &QTcpServer::newConnection, &compatServer, [&compatServer, &lastScrobbleReq]() {
            if (QTcpSocket* sock = compatServer.nextPendingConnection()) {
                connect(sock, &QTcpSocket::readyRead, sock, [sock, &lastScrobbleReq]() {
                    const QByteArray req = sock->readAll();
                    QByteArray body;
                    if (req.contains("getPlaylists")) {
                        body = R"({"subsonic-response":{"status":"ok","playlists":{"playlist":[{"id":42,"name":"Numeric PL","coverArt":99,"songCount":3,"duration":600}]}}})";
                    } else if (req.contains("getAlbum")) {
                        body = R"({"subsonic-response":{"status":"ok","album":{"id":7,"name":"NumAlb","artistId":11,"starred":true,"song":[{"id":101,"title":"T","albumId":7,"artistId":11,"starred":true,"duration":180}]}}})";
                    } else {
                        if (req.contains("scrobble")) {
                            lastScrobbleReq = req;
                        }
                        body = R"({"subsonic-response":{"status":"ok"}})";
                    }
                    sendHttpResponse(sock, body);
                });
            }
        });

        SubsonicClient compatClient;
        compatClient.setCredentials(
            QStringLiteral("http://127.0.0.1:%1").arg(compatServer.serverPort()),
            QStringLiteral("u"),
            QStringLiteral("p"));
        QVector<PlaylistItem> gotPlaylists;
        compatClient.getPlaylists([&gotPlaylists](QVector<PlaylistItem> list, const QString& err) {
            if (err.isEmpty()) {
                gotPlaylists = std::move(list);
            }
        });
        QTRY_COMPARE(gotPlaylists.size(), 1);
        QCOMPARE(gotPlaylists[0].id, QStringLiteral("42"));
        QCOMPARE(gotPlaylists[0].coverArtId, QStringLiteral("99"));

        AlbumItem gotAlbum;
        QVector<TrackItem> gotTracks;
        compatClient.getAlbum(QStringLiteral("7"), [&gotAlbum, &gotTracks](AlbumItem alb, QVector<TrackItem> trks, const QString& err) {
            if (err.isEmpty()) {
                gotAlbum = std::move(alb);
                gotTracks = std::move(trks);
            }
        });
        QTRY_COMPARE(gotTracks.size(), 1);
        QCOMPARE(gotAlbum.id, QStringLiteral("7"));
        QVERIFY(gotAlbum.starred);
        QCOMPARE(gotTracks[0].id, QStringLiteral("101"));
        QCOMPARE(gotTracks[0].artistId, QStringLiteral("11"));
        QVERIFY(gotTracks[0].starred);

        compatClient.scrobble(QStringLiteral("101"), true);
        QTRY_VERIFY(!lastScrobbleReq.isEmpty());
        QVERIFY2(lastScrobbleReq.contains("time="), lastScrobbleReq.constData());
        QVERIFY2(lastScrobbleReq.contains("submission=true"), lastScrobbleReq.constData());
    }

void SonaCoreTests::subsonicAsyncNoCredsAndMidParseDestroy() {
        SubsonicClient noCredClient;
        bool calledSync = false;
        noCredClient.ping([&calledSync](const ServerInfoResult&, const QString& err) {
            calledSync = !err.isEmpty();
        });
        QVERIFY(!calledSync);
        QTRY_VERIFY(calledSync);

        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        QByteArray largePayload = R"({"subsonic-response":{"status":"ok","type":"Navidrome","serverVersion":"0.55","pad":")";
        largePayload.append(QByteArray(32768, 'x'));
        largePayload.append(R"("}})");
        bool payloadSent = false;
        connect(&server, &QTcpServer::newConnection, &server, [&server, &payloadSent, largePayload]() {
            if (QTcpSocket* sock = server.nextPendingConnection()) {
                connect(sock, &QTcpSocket::readyRead, sock, [sock, &payloadSent, largePayload]() {
                    sock->readAll();
                    payloadSent = true;
                    sendHttpResponse(sock, largePayload);
                });
            }
        });

        auto client = std::make_unique<SubsonicClient>();
        client->setCredentials(QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()), QStringLiteral("u"), QStringLiteral("p"));
        bool destroyed = false;
        bool calledAfterDestroy = false;
        client->ping([&destroyed, &calledAfterDestroy](const ServerInfoResult&, const QString&) {
            if (destroyed) {
                calledAfterDestroy = true;
            }
        });
        QTRY_VERIFY(payloadSent);
        destroyed = true;
        client.reset();
        QTest::qWait(30);
        QVERIFY(!calledAfterDestroy);
    }

void SonaCoreTests::completedReplyTeardown() {
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    connect(&server, &QTcpServer::newConnection, &server, [&server]() {
        while (auto* socket = server.nextPendingConnection()) {
            connect(socket, &QTcpSocket::readyRead, socket, [socket]() {
                socket->readAll();
                sendHttpResponse(socket, R"({"subsonic-response":{"status":"ok"}})");
            });
        }
    });

    // Exit the event loop before the finished reply's deferred delete runs.
    QEventLoop loop;
    auto client = std::make_unique<SubsonicClient>();
    client->setCredentials(QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()), "u", "p");
    bool completed = false;
    client->ping([&](const ServerInfoResult&, const QString& error) {
        completed = error.isEmpty();
        loop.quit();
    });
    QTimer::singleShot(3000, &loop, &QEventLoop::quit);
    loop.exec();
    QVERIFY(completed);
    client.reset();
}

void SonaCoreTests::pendingCoverTeardown() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    SubsonicClient client;
    auto provider = std::make_unique<CoverImageProvider>(&client, dir.path());
    std::unique_ptr<QQuickImageResponse> pending(provider->requestImageResponse("pending", QSize(128, 128)));
    QSignalSpy finished(pending.get(), &QQuickImageResponse::finished);
    provider.reset();
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 1000);
    QVERIFY(!pending->textureFactory());
    pending->cancel();
    QCoreApplication::processEvents();
    QCOMPARE(finished.count(), 1);
}

void SonaCoreTests::lyricsInterludeAndStructuredEdgeCases() {
        bool synced = false;
        const QString lrc = QStringLiteral("[00:10.00]Line one\n[00:20.00]Line two\n");
        const QVector<LyricLineItem> parsedLrc = LyricsController::parseLrcText(lrc, &synced);
        QVERIFY(synced);
        QCOMPARE(parsedLrc.size(), 2);
        QVERIFY(!parsedLrc[0].hasExplicitEnd);
        QCOMPARE(parsedLrc[0].endMs, 20000);

        // Structured payload with block-grouped translations, null timestamp + positive offset, and negative shifted cue
        QJsonObject payload;
        QJsonArray rawLines;
        rawLines.append(QJsonObject{{QStringLiteral("start"), 500}, {QStringLiteral("value"), QStringLiteral("First")}});
        rawLines.append(QJsonObject{{QStringLiteral("start"), 12000}, {QStringLiteral("value"), QStringLiteral("Second")}});
        rawLines.append(QJsonObject{{QStringLiteral("start"), 500}, {QStringLiteral("value"), QStringLiteral("第一句")}});
        rawLines.append(QJsonObject{{QStringLiteral("start"), 12000}, {QStringLiteral("value"), QStringLiteral("第二句")}});
        rawLines.append(QJsonObject{{QStringLiteral("start"), QJsonValue::Null}, {QStringLiteral("value"), QStringLiteral("NoTime")}});
        QJsonObject setObj{
            {QStringLiteral("synced"), true},
            {QStringLiteral("offset"), 1000},
            {QStringLiteral("line"), rawLines},
        };
        payload.insert(
            QStringLiteral("lyricsList"),
            QJsonObject{{QStringLiteral("structuredLyrics"), QJsonArray{setObj}}});

        bool structSynced = false;
        const QVector<LyricLineItem> lines = LyricsController::parseStructuredLyrics(payload, &structSynced);
        QVERIFY(structSynced);
        QCOMPARE(lines.size(), 2);  // Null-timestamp row is dropped from synced tracks so introActive stays accurate
        QCOMPARE(lines[0].startMs, 1500);
        QCOMPARE(lines[0].translation, QStringLiteral("第一句"));
        QCOMPARE(lines[1].startMs, 13000);
        QCOMPARE(lines[1].translation, QStringLiteral("第二句"));

        // Negative offset clamps valid timestamps to 0 rather than -1
        QJsonObject negSet{
            {QStringLiteral("synced"), true},
            {QStringLiteral("offset"), -800},
            {QStringLiteral("line"), QJsonArray{QJsonObject{{QStringLiteral("start"), 500}, {QStringLiteral("value"), QStringLiteral("Early")}}}},
        };
        const QVector<LyricLineItem> clamped = LyricsController::parseStructuredLyrics(
            QJsonObject{{QStringLiteral("lyricsList"), QJsonObject{{QStringLiteral("structuredLyrics"), QJsonArray{negSet}}}}},
            &structSynced);
        QVERIFY(structSynced);
        QCOMPARE(clamped.size(), 1);
        QCOMPARE(clamped[0].startMs, 0);

        // synced:true with zero timed rows downgrades to unsynced
        QJsonObject untimedSet{
            {QStringLiteral("synced"), true},
            {QStringLiteral("line"), QJsonArray{QJsonObject{{QStringLiteral("value"), QStringLiteral("Plain")}}}},
        };
        const QVector<LyricLineItem> downgraded = LyricsController::parseStructuredLyrics(
            QJsonObject{{QStringLiteral("lyricsList"), QJsonObject{{QStringLiteral("structuredLyrics"), QJsonArray{untimedSet}}}}},
            &structSynced);
        QVERIFY(!structSynced);
        QCOMPARE(downgraded.size(), 1);

        // Multi-track structuredLyrics merges secondary language translation into primary track
        QJsonObject jaTrack{
            {QStringLiteral("lang"), QStringLiteral("jpn")},
            {QStringLiteral("synced"), true},
            {QStringLiteral("line"), QJsonArray{QJsonObject{{QStringLiteral("start"), 2000}, {QStringLiteral("value"), QStringLiteral("君の名は")}}}},
        };
        QJsonObject zhTrack{
            {QStringLiteral("lang"), QStringLiteral("zho")},
            {QStringLiteral("synced"), true},
            {QStringLiteral("line"), QJsonArray{QJsonObject{{QStringLiteral("start"), 2010}, {QStringLiteral("value"), QStringLiteral("你的名字")}}}},
        };
        QJsonObject zhOutOfWindow{
            {QStringLiteral("lang"), QStringLiteral("eng")},
            {QStringLiteral("synced"), true},
            {QStringLiteral("line"), QJsonArray{QJsonObject{{QStringLiteral("start"), 2041}, {QStringLiteral("value"), QStringLiteral("Too late")}}}},
        };
        const QVector<LyricLineItem> dualTrack = LyricsController::parseStructuredLyrics(
            QJsonObject{{QStringLiteral("lyricsList"), QJsonObject{{QStringLiteral("structuredLyrics"), QJsonArray{jaTrack, zhTrack, zhOutOfWindow}}}}},
            &structSynced);
        QVERIFY(structSynced);
        QCOMPARE(dualTrack.size(), 1);
        QCOMPARE(dualTrack[0].text, QStringLiteral("君の名は"));
        QCOMPARE(dualTrack[0].translation, QStringLiteral("你的名字"));

        // 3-line same-timestamp LRC (Original + Romaji + Translation) merges without zero-duration skip
        bool triSynced = false;
        const QVector<LyricLineItem> triLrc = LyricsController::parseLrcText(
            QStringLiteral("[00:05.00]君の名は\n[00:05.00]Kimi no na wa\n[00:05.00]你的名字\n[00:10.00]Next\n"),
            &triSynced);
        QVERIFY(triSynced);
        QCOMPARE(triLrc.size(), 2);
        QCOMPARE(triLrc[0].text, QStringLiteral("君の名は"));
        QCOMPARE(triLrc[0].translation, QStringLiteral("Kimi no na wa\n你的名字"));

        // Verify live interludeActive emission for LRC via loopback Subsonic server
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        connect(&server, &QTcpServer::newConnection, &server, [&server]() {
            if (QTcpSocket* sock = server.nextPendingConnection()) {
                connect(sock, &QTcpSocket::readyRead, sock, [sock]() {
                    const QByteArray req = sock->readAll();
                    QByteArray body;
                    if (req.contains("getLyricsBySongId")) {
                        body = R"({"subsonic-response":{"status":"ok","lyricsList":{"structuredLyrics":[{"synced":true,"line":[{"start":10000,"value":"A"},{"start":17500,"value":"B"},{"start":27500,"value":"C"}]}]}}})";
                    } else {
                        body = R"({"subsonic-response":{"status":"ok"}})";
                    }
                    sendHttpResponse(sock, body);
                });
            }
        });
        SubsonicClient client;
        client.setCredentials(QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()), QStringLiteral("u"), QStringLiteral("p"));
        LyricsController ctrl(&client);
        ctrl.loadForTrack(QStringLiteral("s1"), QStringLiteral("ar"), QStringLiteral("ti"));
        QTRY_VERIFY(ctrl.hasLyrics());
        ctrl.updatePosition(15000);
        QCOMPARE(ctrl.activeIndex(), 0);
        QVERIFY(!ctrl.interludeActive());  // 7.5s line gap is normal slow singing, not an interlude
        ctrl.updatePosition(20500);
        QCOMPARE(ctrl.activeIndex(), 1);
        QVERIFY(!ctrl.interludeActive());  // Wait past initial line-singing delay on 10s gap
        ctrl.updatePosition(22500);
        QVERIFY(ctrl.interludeActive());
        ctrl.updatePosition(27000);
        QVERIFY(!ctrl.interludeActive());

        // Verify explicit line end requires a true silent gap instead of start-to-start span
        QTcpServer explicitServer;
        QVERIFY(explicitServer.listen(QHostAddress::LocalHost, 0));
        connect(&explicitServer, &QTcpServer::newConnection, &explicitServer, [&explicitServer]() {
            if (QTcpSocket* sock = explicitServer.nextPendingConnection()) {
                connect(sock, &QTcpSocket::readyRead, sock, [sock]() {
                    const QByteArray body =
                        R"({"subsonic-response":{"status":"ok","lyricsList":{"structuredLyrics":[{"synced":true,"cueLine":[{"start":10000,"end":15000,"value":"A"},{"start":17500,"end":21000,"value":"B"},{"start":27500,"end":30000,"value":"C"}]}]}}})";
                    sendHttpResponse(sock, body);
                });
            }
        });
        SubsonicClient explicitClient;
        explicitClient.setCredentials(QStringLiteral("http://127.0.0.1:%1").arg(explicitServer.serverPort()), QStringLiteral("u"), QStringLiteral("p"));
        LyricsController explicitCtrl(&explicitClient);
        explicitCtrl.loadForTrack(QStringLiteral("s2"), QStringLiteral("ar"), QStringLiteral("ti"));
        QTRY_VERIFY(explicitCtrl.hasLyrics());
        explicitCtrl.updatePosition(16000);
        QVERIFY(!explicitCtrl.interludeActive());  // 2.5s actual silence after explicit end
        explicitCtrl.updatePosition(22000);
        QVERIFY(explicitCtrl.interludeActive());   // 6.5s actual silence after explicit end
        explicitCtrl.updatePosition(26900);
        QVERIFY(!explicitCtrl.interludeActive());
    }

void SonaCoreTests::lyricsAsyncFallbackAndTrackSwitch() {
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    SubsonicClient client;
    client.setCredentials(QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()),
                          QStringLiteral("alice"), QStringLiteral("secret"));
    LyricsController lyrics(&client);
    int fallbackCount = 0;
    connect(&server, &QTcpServer::newConnection, &server, [&]() {
        while (auto* sock = server.nextPendingConnection()) {
            connect(sock, &QTcpSocket::readyRead, sock, [&, sock]() {
                const auto request = sock->readAll();
                if (request.contains("/rest/getLyrics.view")) {
                    ++fallbackCount;
                    sendHttpResponse(sock, R"({"subsonic-response":{"status":"ok","lyrics":{"value":"[00:00]Intro\n[00:03]<00:03>One <00:04>two"}}})");
                } else {
                    sendHttpResponse(sock, R"({"subsonic-response":{"status":"ok","lyricsList":{"structuredLyrics":[]}}})");
                }
            });
        }
    });

    lyrics.loadForTrack("old", "artist", "old");
    lyrics.loadForTrack("new", "artist", "new");
    lyrics.updatePosition(3500);
    QTRY_VERIFY(!lyrics.loading() && lyrics.hasLyrics());
    QCOMPARE(fallbackCount, 1);
    QCOMPARE(lyrics.activeIndex(), 1);
    QVERIFY(lyrics.hasWordTiming());
    QCOMPARE(lyrics.model()->wordsAt(1).size(), 2);
    QCOMPARE(lyrics.cachedTrackCount(), 1);

    lyrics.prefetchForTrack("next", "artist", "next");
    lyrics.loadForTrack("next", "artist", "next");
    QTRY_VERIFY(!lyrics.loading() && lyrics.hasLyrics());
    QCOMPARE(fallbackCount, 2);
    QCOMPARE(lyrics.activeIndex(), 0);
    QCOMPARE(lyrics.cachedTrackCount(), 2);
}

void SonaCoreTests::coverCancelContractAndShutdownSafety() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SubsonicClient client;

        QCOMPARE(
            CoverImageProvider::buildCacheKeyForNamespace(QStringLiteral("ns"), QStringLiteral("foo%3bar"), 128),
            QStringLiteral("ns:foo%3bar_128"));
        QCOMPARE(
            CoverImageProvider::buildCacheKeyForNamespace(QStringLiteral("a"), QStringLiteral("1"), 320)
                != CoverImageProvider::buildCacheKeyForNamespace(QStringLiteral("b"), QStringLiteral("1"), 320),
            true);

        auto provider = std::make_unique<CoverImageProvider>(&client, dir.path());
        int finishedCount = 0;
        constexpr int kCount = 32;
        QVector<QQuickImageResponse*> responses;
        responses.reserve(kCount);
        for (int i = 0; i < kCount; ++i) {
            QQuickImageResponse* resp = provider->requestImageResponse(QStringLiteral("cov-%1?size=320").arg(i), QSize(320, 320));
            connect(resp, &QQuickImageResponse::finished, resp, [&finishedCount, resp]() {
                ++finishedCount;
                resp->deleteLater();
            });
            responses.append(resp);
        }
        for (QQuickImageResponse* resp : responses) {
            resp->cancel();
        }
        QTRY_COMPARE(finishedCount, kCount);

        // Verify clearCache() mid-decode does not clobber a post-clear download of the same cover key.
        QImage sampleImg(8, 8, QImage::Format_RGB32);
        sampleImg.fill(QColor(0x66, 0x33, 0x99));
        QByteArray pngBytes;
        {
            QBuffer pngBuf(&pngBytes);
            QVERIFY(pngBuf.open(QIODevice::WriteOnly));
            QVERIFY(sampleImg.save(&pngBuf, "PNG"));
        }
        QTcpServer artServer;
        QVERIFY(artServer.listen(QHostAddress::LocalHost, 0));
        int artRequests = 0;
        connect(&artServer, &QTcpServer::newConnection, &artServer, [&artServer, &artRequests, pngBytes]() {
            while (QTcpSocket* sock = artServer.nextPendingConnection()) {
                connect(sock, &QTcpSocket::readyRead, sock, [sock, &artRequests, pngBytes]() {
                    sock->readAll();
                    ++artRequests;
                    sendHttpResponse(sock, pngBytes, "image/png");
                });
            }
        });
        client.setCredentials(
            QStringLiteral("http://127.0.0.1:%1").arg(artServer.serverPort()),
            QStringLiteral("u"),
            QStringLiteral("p"));

        QImage firstResult;
        QString firstErr;
        bool firstDone = false;
        provider->fetchCoverAsync(
            QStringLiteral("epoch-cov"),
            128,
            &client,
            [&firstResult, &firstErr, &firstDone](const QImage& img, const QString& err) {
                firstResult = img;
                firstErr = err;
                firstDone = true;
            });
        QTRY_VERIFY(artRequests >= 1);
        provider->clearCache();

        QImage secondResult;
        QString secondErr;
        bool secondDone = false;
        provider->fetchCoverAsync(
            QStringLiteral("epoch-cov"),
            128,
            &client,
            [&secondResult, &secondErr, &secondDone](const QImage& img, const QString& err) {
                secondResult = img;
                secondErr = err;
                secondDone = true;
            });
        QTRY_VERIFY(firstDone);
        QTRY_VERIFY(secondDone);
        QVERIFY2(secondErr.isEmpty(), qPrintable(secondErr));
        QVERIFY(!secondResult.isNull());

        // Exhaust all download slots several times. Finishing a decode must admit more work.
        int delivered = 0;
        int failures = 0;
        QObject receiver;
        for (int i = 0; i < 24; ++i) {
            provider->fetchCoverAsync(QStringLiteral("burst-%1").arg(i), 128, &receiver,
                [&](const QImage& image, const QString& error) {
                    ++delivered;
                    if (image.isNull() || !error.isEmpty()) {
                        ++failures;
                    }
                });
        }
        QTRY_COMPARE(delivered, 24);
        QCOMPARE(failures, 0);

        // Queue fresh requests and destroy provider immediately to exercise teardown ordering.
        for (int i = 0; i < 16; ++i) {
            provider->prefetchCover(QStringLiteral("race-%1").arg(i), 320);
        }
        provider.reset();
        QCoreApplication::processEvents();
    }

void SonaCoreTests::settingsStorePrivateStorageAndDebounce() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString cfgDir = QDir(dir.path()).filePath(QStringLiteral("SonaMusic"));

        {
            SettingsStore store(cfgDir);
            QSignalSpy savedSpy(&store, &SettingsStore::credentialsSavedChanged);
            store.setServerUrl(QStringLiteral("https://example.com"));
            store.setUsername(QStringLiteral("alice"));
            QCOMPARE(savedSpy.count(), 0);

            store.saveCredentials(QStringLiteral("https://example.com/"), QStringLiteral("alice"), QStringLiteral("topsecret!"));
            QCOMPARE(savedSpy.count(), 1);
            QVERIFY(store.hasSavedCredentials());

            QFile ini(store.settingsPath());
            QVERIFY(ini.open(QIODevice::ReadOnly));
            const QByteArray iniBytes = ini.readAll();
            QVERIFY2(!iniBytes.contains("topsecret!"), iniBytes.constData());

#ifdef Q_OS_UNIX
            struct stat st{};
            QCOMPARE(::stat(QFile::encodeName(cfgDir).constData(), &st), 0);
            QCOMPARE(static_cast<int>(st.st_mode & 0777), 0700);
            QCOMPARE(::stat(QFile::encodeName(store.settingsPath()).constData(), &st), 0);
            QCOMPARE(static_cast<int>(st.st_mode & 0777), 0600);
            const QString credDir = QDir(cfgDir).filePath(QStringLiteral("credentials"));
            const QFileInfoList creds = QDir(credDir).entryInfoList(QDir::Files);
            QCOMPARE(creds.size(), 1);
            QCOMPARE(::stat(QFile::encodeName(creds.first().absoluteFilePath()).constData(), &st), 0);
            QCOMPARE(static_cast<int>(st.st_mode & 0777), 0600);
#endif

            // Volume update is debounced until flush() (read raw file directly to avoid live QConfFile caching)
            auto readIniRaw = [&store]() -> QByteArray {
                QFile f(store.settingsPath());
                return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
            };
            store.setVolume(0.42);
            QVERIFY(!readIniRaw().contains("volume=0.42"));
            store.flush();
            QVERIFY(readIniRaw().contains("volume=0.42"));
        }

        // Reload recovers secret from private credential file
        {
            SettingsStore reloaded(cfgDir);
            QVERIFY(reloaded.hasSavedCredentials());
            QCOMPARE(reloaded.password(), QStringLiteral("topsecret!"));

#ifdef Q_OS_UNIX
            // Reject world-readable credential file
            const QString credDir = QDir(cfgDir).filePath(QStringLiteral("credentials"));
            const QString credFile = QDir(credDir).entryInfoList(QDir::Files).first().absoluteFilePath();
            QCOMPARE(::chmod(QFile::encodeName(credFile).constData(), 0644), 0);
            SettingsStore unsafeStore(cfgDir);
            QVERIFY(unsafeStore.password().isEmpty());
            QCOMPARE(::chmod(QFile::encodeName(credFile).constData(), 0600), 0);
#endif
            reloaded.forgetSavedCredentials();
            QVERIFY(!reloaded.hasSavedCredentials());
            QVERIFY(reloaded.password().isEmpty());
            QVERIFY(QDir(QDir(cfgDir).filePath(QStringLiteral("credentials"))).entryInfoList(QDir::Files).isEmpty());
        }

        // Inline legacy password in settings.ini is migrated out and stripped
        {
            QSettings legacyIni(QDir(cfgDir).filePath(QStringLiteral("settings.ini")), QSettings::IniFormat);
            legacyIni.setValue(QStringLiteral("server/url"), QStringLiteral("https://example.com"));
            legacyIni.setValue(QStringLiteral("server/username"), QStringLiteral("bob"));
            legacyIni.setValue(QStringLiteral("server/password"), QStringLiteral("inline-pw"));
            legacyIni.sync();

            SettingsStore migrated(cfgDir);
            QCOMPARE(migrated.password(), QStringLiteral("inline-pw"));
            QFile ini(migrated.settingsPath());
            QVERIFY(ini.open(QIODevice::ReadOnly));
            QVERIFY(!ini.readAll().contains("inline-pw"));
        }
}

void SonaCoreTests::playbackStatePersistenceAndValidation() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString cfgDir = QDir(dir.path()).filePath(QStringLiteral("SonaMusic"));
        const QString playbackDir = QDir(cfgDir).filePath(QStringLiteral("playback"));
        const QString serverUrl = QStringLiteral("https://music.example.com");
        const QString alice = QStringLiteral("alice");
        SettingsStore store(cfgDir);

        SavedPlaybackState state;
        state.queue = {
            makeTestTrack(QStringLiteral("t1"), QStringLiteral("One"), 180),
            makeTestTrack(QStringLiteral("t2"), QStringLiteral("Two"), 240, QStringLiteral("flac"), 950, true),
            makeTestTrack(QStringLiteral("t3"), QStringLiteral("Three"), 200),
        };
        state.currentIndex = 1;
        state.positionMs = 84200;

        QVERIFY(store.savePlaybackState(serverUrl + QLatin1Char('/'), alice, state));

#ifdef Q_OS_UNIX
        struct stat st{};
        QCOMPARE(::stat(QFile::encodeName(playbackDir).constData(), &st), 0);
        QCOMPARE(static_cast<int>(st.st_mode & 0777), 0700);
        const QFileInfoList files = QDir(playbackDir).entryInfoList(QDir::Files);
        QCOMPARE(files.size(), 1);
        QCOMPARE(::stat(QFile::encodeName(files.first().absoluteFilePath()).constData(), &st), 0);
        QCOMPARE(static_cast<int>(st.st_mode & 0777), 0600);
#endif

        // Normalized URL and trimmed username match the same saved file
        const SavedPlaybackState loaded = store.loadPlaybackState(serverUrl, QStringLiteral(" alice "));
        QVERIFY(loaded.isValid());
        QCOMPARE(loaded.queue.size(), 3);
        QCOMPARE(loaded.currentIndex, 1);
        QCOMPARE(loaded.positionMs, qint64(84200));
        QCOMPARE(loaded.queue[1].id, QStringLiteral("t2"));
        QCOMPARE(loaded.queue[1].title, QStringLiteral("Two"));
        QCOMPARE(loaded.queue[1].artist, QStringLiteral("Artist t2"));
        QCOMPARE(loaded.queue[1].albumId, QStringLiteral("al-t2"));
        QCOMPARE(loaded.queue[1].coverArtId, QStringLiteral("cov-t2"));
        QCOMPARE(loaded.queue[1].durationSec, 240);
        QCOMPARE(loaded.queue[1].bitRate, 950);
        QCOMPARE(loaded.queue[1].suffix, QStringLiteral("flac"));
        QCOMPARE(loaded.queue[1].starred, true);
        QCOMPARE(loaded.queue[1].durationText, QStringLiteral("4:00"));
        QCOMPARE(loaded.queue[1].audioBadge, QStringLiteral("FLAC · 950k"));

        // Account isolation
        QVERIFY(!store.loadPlaybackState(serverUrl, QStringLiteral("bob")).isValid());
        QVERIFY(!store.loadPlaybackState(QStringLiteral("https://other.example.com"), alice).isValid());

        // Tail position clamping avoids instant EOF on resume
        SavedPlaybackState nearEnd = state;
        nearEnd.positionMs = 239800;
        QVERIFY(store.savePlaybackState(serverUrl, alice, nearEnd));
        QCOMPARE(store.loadPlaybackState(serverUrl, alice).positionMs, qint64(239000));

        SavedPlaybackState pastEnd = state;
        pastEnd.positionMs = 240500;
        QVERIFY(store.savePlaybackState(serverUrl, alice, pastEnd));
        QCOMPARE(store.loadPlaybackState(serverUrl, alice).positionMs, qint64(0));

        // Large queues preserve a window centered around currentIndex
        SavedPlaybackState large;
        large.queue.reserve(2200);
        for (int i = 0; i < 2200; ++i) {
            large.queue.append(makeTestTrack(QStringLiteral("big-%1").arg(i), QStringLiteral("Song %1").arg(i), 180));
        }
        large.currentIndex = 2150;
        large.positionMs = 31000;
        QVERIFY(store.savePlaybackState(serverUrl, alice, large));
        const SavedPlaybackState loadedLarge = store.loadPlaybackState(serverUrl, alice);
        QVERIFY(loadedLarge.isValid());
        QCOMPARE(loadedLarge.queue.size(), 2000);
        QCOMPARE(loadedLarge.queue[loadedLarge.currentIndex].id, QStringLiteral("big-2150"));
        QCOMPARE(loadedLarge.positionMs, qint64(31000));

#ifdef Q_OS_UNIX
        // Reject world-readable playback state file
        const QString playbackFile = QDir(playbackDir).entryInfoList(QDir::Files).first().absoluteFilePath();
        QCOMPARE(::chmod(QFile::encodeName(playbackFile).constData(), 0644), 0);
        QVERIFY(!store.loadPlaybackState(serverUrl, alice).isValid());
        QCOMPARE(::chmod(QFile::encodeName(playbackFile).constData(), 0600), 0);
        QVERIFY(store.loadPlaybackState(serverUrl, alice).isValid());
#endif

        // forgetSavedCredentials clears both credentials and saved playback state for that account
        store.saveCredentials(serverUrl, alice, QStringLiteral("pw"));
        QVERIFY(store.loadPlaybackState(serverUrl, alice).isValid());
        store.forgetSavedCredentials();
        QVERIFY(!store.loadPlaybackState(serverUrl, alice).isValid());

        // Non-durable atomic checkpoint write persists cleanly
        QVERIFY(store.savePlaybackState(serverUrl, alice, state, false));
        QCOMPARE(store.loadPlaybackState(serverUrl, alice).positionMs, qint64(84200));

        // Corrupt JSON, unsupported version, and malformed queue entry fallback handling
        const QString savedFile = QDir(playbackDir).entryInfoList(QDir::Files).first().absoluteFilePath();
        auto overwritePrivateJson = [&savedFile](const QByteArray& raw) {
            QFile f(savedFile);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            QCOMPARE(f.write(raw), raw.size());
            f.close();
#ifdef Q_OS_UNIX
            QCOMPARE(::chmod(QFile::encodeName(savedFile).constData(), 0600), 0);
#endif
        };

        overwritePrivateJson("{not-valid-json");
        QVERIFY(!store.loadPlaybackState(serverUrl, alice).isValid());

        overwritePrivateJson(R"({"version":99,"currentIndex":0,"positionMs":1000,"queue":[{"id":"t1","title":"One","durationSec":180}]})");
        QVERIFY(!store.loadPlaybackState(serverUrl, alice).isValid());

        // Bad entry before currentIndex shifts resolved index while preserving positionMs for matching currentTrackId
        overwritePrivateJson(
            R"({"version":1,"currentIndex":1,"currentTrackId":"t2","positionMs":42000,"queue":[{"id":"","title":"Bad"},{"id":"t2","title":"Two","durationSec":240}]})");
        const SavedPlaybackState shifted = store.loadPlaybackState(serverUrl, alice);
        QVERIFY(shifted.isValid());
        QCOMPARE(shifted.queue.size(), 1);
        QCOMPARE(shifted.currentIndex, 0);
        QCOMPARE(shifted.queue[0].id, QStringLiteral("t2"));
        QCOMPARE(shifted.positionMs, qint64(42000));

        // Falling back to a different track resets positionMs to 0 instead of reusing the missing track's position
        overwritePrivateJson(
            R"({"version":1,"currentIndex":1,"currentTrackId":"missing","positionMs":55000,"queue":[{"id":"t1","title":"One","durationSec":180},{"id":"","title":"Broken"}]})");
        const SavedPlaybackState fallback = store.loadPlaybackState(serverUrl, alice);
        QVERIFY(fallback.isValid());
        QCOMPARE(fallback.queue.size(), 1);
        QCOMPARE(fallback.currentIndex, 0);
        QCOMPARE(fallback.queue[0].id, QStringLiteral("t1"));
        QCOMPARE(fallback.positionMs, qint64(0));
}

void SonaCoreTests::playerControllerSaveAndRestoreSession() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString cfgDir = QDir(dir.path()).filePath(QStringLiteral("SonaMusic"));
        const QString cacheDir = QDir(dir.path()).filePath(QStringLiteral("Cache"));
        const QString alice = QStringLiteral("alice");
        const QString bob = QStringLiteral("bob");

        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        QList<QByteArray> streamReqs;
        QList<QByteArray> scrobbleReqs;
        connect(&server, &QTcpServer::newConnection, &server, [&server, &streamReqs, &scrobbleReqs]() {
            while (QTcpSocket* sock = server.nextPendingConnection()) {
                connect(sock, &QTcpSocket::readyRead, sock, [sock, &streamReqs, &scrobbleReqs]() {
                    const QByteArray req = sock->readAll();
                    QByteArray body = R"({"subsonic-response":{"status":"ok"}})";
                    QByteArray contentType = "application/json";
                    if (req.contains("/rest/stream.view")) {
                        streamReqs.append(req);
                        contentType = "audio/mpeg";
                        body = QByteArray(128, '\0');
                    } else if (req.contains("/rest/scrobble.view")) {
                        scrobbleReqs.append(req);
                    } else if (req.contains("/rest/getSimilarSongs2.view")) {
                        body = R"({"subsonic-response":{"status":"ok","similarSongs2":{"song":[]}}})";
                    } else if (req.contains("/rest/getLyricsBySongId.view")) {
                        body = R"({"subsonic-response":{"status":"ok","lyricsList":{"structuredLyrics":[]}}})";
                    }
                    sendHttpResponse(sock, body, contentType);
                });
            }
        });

        const QString baseUrl = QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
        SettingsStore settings(cfgDir);
        SubsonicClient client;
        client.setCredentials(baseUrl, alice, QStringLiteral("secret"));
        CoverImageProvider coverProvider(&client, cacheDir);
        CoverColorExtractor colorExtractor(&coverProvider);
        LyricsController lyrics(&client);

        TrackListModel source;
        source.setItems({
            makeTestTrack(QStringLiteral("t1"), QStringLiteral("Track One"), 180, QStringLiteral("flac"), 900),
            makeTestTrack(QStringLiteral("t2"), QStringLiteral("Track Two"), 200, QStringLiteral("flac"), 950),
            makeTestTrack(QStringLiteral("t3"), QStringLiteral("Track Three"), 210, QStringLiteral("mp3"), 320),
        });

        // Session 1: play track #2, seek to 67.5s, then disconnect (credentials cleared before resetForDisconnect)
        {
            PlayerController player(&client, &settings, &lyrics, &colorExtractor, &coverProvider);
            player.playFromModel(&source, 1);
            QTRY_VERIFY(!scrobbleReqs.isEmpty());
            QTRY_VERIFY(!streamReqs.isEmpty());
            player.seekMs(67500);
            QCOMPARE(player.currentTrackId(), QStringLiteral("t2"));
            QCOMPARE(player.positionMs(), qint64(67500));

            client.clearCredentials();
            player.resetForDisconnect();
            QVERIFY(!player.hasTrack());
            QCOMPARE(player.queueModel()->count(), 0);
        }
        QTest::qWait(50);

        const SavedPlaybackState persisted = settings.loadPlaybackState(baseUrl, alice);
        QVERIFY(persisted.isValid());
        QCOMPARE(persisted.queue.size(), 3);
        QCOMPARE(persisted.currentIndex, 1);
        QCOMPARE(persisted.positionMs, qint64(67500));

        // Session 2 (different user): must not see alice's playback state
        client.setCredentials(baseUrl, bob, QStringLiteral("other"));
        {
            PlayerController bobPlayer(&client, &settings, &lyrics, &colorExtractor, &coverProvider);
            bobPlayer.restoreSavedPlaybackState();
            QVERIFY(!bobPlayer.hasTrack());
            QCOMPARE(bobPlayer.queueModel()->count(), 0);
        }

        // Session 3 (alice reconnects): restores paused at 67.5s without now-playing scrobble or stream fetch
        streamReqs.clear();
        scrobbleReqs.clear();
        client.setCredentials(baseUrl, alice, QStringLiteral("secret"));
        {
            PlayerController restored(&client, &settings, &lyrics, &colorExtractor, &coverProvider);
            restored.restoreSavedPlaybackState();

            QVERIFY(restored.hasTrack());
            QCOMPARE(restored.queueModel()->count(), 3);
            QCOMPARE(restored.currentIndex(), 1);
            QCOMPARE(restored.currentTrackId(), QStringLiteral("t2"));
            QCOMPARE(restored.currentTitle(), QStringLiteral("Track Two"));
            QCOMPARE(restored.currentAudioBadge(), QStringLiteral("FLAC · 950k"));
            QCOMPARE(restored.positionMs(), qint64(67500));
            QVERIFY(!restored.playing());
            QVERIFY(!restored.currentStarred());

            // Calling restore again in the same session is a no-op
            restored.restoreSavedPlaybackState();
            QCOMPARE(restored.positionMs(), qint64(67500));

            // Starred sync updates restored queue metadata
            restored.syncStarredSet({QStringLiteral("t2")});
            QVERIFY(restored.currentStarred());

            // Seeking while paused in MP3 transcoding mode updates target position without opening a stream
            settings.setAudioFormat(QStringLiteral("mp3"));
            restored.seekMs(91000);
            QCOMPARE(restored.positionMs(), qint64(91000));
            QVERIFY(!restored.playing());
            QTest::qWait(50);
            QCOMPARE(streamReqs.size(), 0);
            QCOMPARE(scrobbleReqs.size(), 0);

            // Pressing play resumes from 91s with timeOffset=91 and reports Now Playing
            restored.togglePlayPause();
            QTRY_VERIFY(!scrobbleReqs.isEmpty());
            QVERIFY2(scrobbleReqs.last().contains("submission=false"), scrobbleReqs.last().constData());
            QTRY_VERIFY(!streamReqs.isEmpty());
            QVERIFY2(streamReqs.last().contains("id=t2"), streamReqs.last().constData());
            QVERIFY2(streamReqs.last().contains("timeOffset=91"), streamReqs.last().constData());

            // Switching SubsonicClient credentials while alice's track is still loaded must not contaminate bob
            client.setCredentials(baseUrl, bob, QStringLiteral("other"));
            restored.restoreSavedPlaybackState();
            restored.flushPlaybackState();
            QVERIFY(!settings.loadPlaybackState(baseUrl, bob).isValid());
        }

        // Destructor flushes updated position (91s) and synced starred flag to alice only
        const SavedPlaybackState afterDestruct = settings.loadPlaybackState(baseUrl, alice);
        QVERIFY(afterDestruct.isValid());
        QCOMPARE(afterDestruct.currentIndex, 1);
        QCOMPARE(afterDestruct.positionMs, qint64(91000));
        QVERIFY(afterDestruct.queue[1].starred);
        QVERIFY(!settings.loadPlaybackState(baseUrl, bob).isValid());
}

void SonaCoreTests::playerControllerAudioSwitchAndErrorResilience() {
        ThreadedAudioServer server(buildSilentWav(8, 8000));
        QVERIFY(server.start());

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString cfgDir = QDir(dir.path()).filePath(QStringLiteral("SonaMusic"));
        const QString cacheDir = QDir(dir.path()).filePath(QStringLiteral("Cache"));
        const QString baseUrl = QStringLiteral("http://127.0.0.1:%1").arg(server.port());

        SettingsStore settings(cfgDir);
        settings.setVolume(0.0);
        SubsonicClient client;
        client.setCredentials(baseUrl, QStringLiteral("alice"), QStringLiteral("secret"));
        CoverImageProvider coverProvider(&client, cacheDir);
        CoverColorExtractor colorExtractor(&coverProvider);
        LyricsController lyrics(&client);

        TrackListModel source;
        source.setItems({
            makeTestTrack(QStringLiteral("ok-wav"), QStringLiteral("Silent Track"), 8, QStringLiteral("wav"), 128),
            makeTestTrack(QStringLiteral("broken"), QStringLiteral("Broken Track"), 8, QStringLiteral("wav"), 128),
        });

        PlayerController player(&client, &settings, &lyrics, &colorExtractor, &coverProvider);
        player.toggleMute();  // Ensure silent test execution even on hosts with live audio sinks.
        QVERIFY(player.muted());

        // Start playback on chunked non-Range audio stream and confirm progress advances.
        player.playFromModel(&source, 0);
        QTRY_VERIFY_WITH_TIMEOUT(player.playing(), 4000);
        QTRY_VERIFY_WITH_TIMEOUT(player.positionMs() >= 150, 4000);
        QVERIFY(player.m_hasActiveStream);
        QVERIFY(player.errorText().isEmpty());

        // 1. In-place audio output device switch must not recreate QAudioOutput or break stream progress.
        const QAudioOutput* const initialOutputPtr = player.m_audioOutput.get();
        const QAudioDevice defaultDev = QMediaDevices::defaultAudioOutput();
        const auto outputs = QMediaDevices::audioOutputs();
        QAudioDevice altDev;
        for (const auto& dev : outputs) {
            if (!dev.isNull() && dev.id() != defaultDev.id()) {
                altDev = dev;
                break;
            }
        }
        if (!altDev.isNull() && !defaultDev.isNull()) {
            const qint64 posBeforeSwitch = player.positionMs();
            player.applyAudioOutputDevice(altDev, true);
            QCOMPARE(player.m_audioOutput.get(), initialOutputPtr);
            QCOMPARE(player.m_audioOutput->device().id(), altDev.id());
            QVERIFY(player.m_hasActiveStream);
            QVERIFY(player.errorText().isEmpty());
            QTRY_VERIFY_WITH_TIMEOUT(player.positionMs() > posBeforeSwitch + 150, 3000);

            const qint64 posBeforeBack = player.positionMs();
            player.applyAudioOutputDevice(defaultDev, true);
            QCOMPARE(player.m_audioOutput.get(), initialOutputPtr);
            QCOMPARE(player.m_audioOutput->device().id(), defaultDev.id());
            QVERIFY(player.m_hasActiveStream);
            QVERIFY(player.errorText().isEmpty());
            QTRY_VERIFY_WITH_TIMEOUT(player.positionMs() > posBeforeBack + 150, 3000);
        }

        // 2. Same-device preferredFormat change while playing defers recreation instead of interrupting demuxer.
        if (!defaultDev.isNull()) {
            QAudioFormat differentFmt = defaultDev.preferredFormat();
            differentFmt.setSampleRate(differentFmt.sampleRate() == 48000 ? 44100 : 48000);
            player.m_activeAudioFormat = differentFmt;
            const qint64 posBeforeFmt = player.positionMs();
            player.applyAudioOutputDevice(defaultDev, true);
            QCOMPARE(player.m_audioOutput.get(), initialOutputPtr);
            QVERIFY(player.m_audioFormatStale);
            QVERIFY(player.m_hasActiveStream);
            QVERIFY(player.errorText().isEmpty());
            QTRY_VERIFY_WITH_TIMEOUT(player.positionMs() > posBeforeFmt + 150, 3000);
        }

        // 3. Non-fatal backend error while playback stays active must NOT clear m_hasActiveStream or freeze progress.
        const qint64 posBeforeNonFatal = player.positionMs();
        player.handlePlayerError(
            QMediaPlayer::ResourceError,
            QStringLiteral("Failed to seek: Function not implemented"));
        QVERIFY(player.m_hasActiveStream);
        QVERIFY(player.m_desiredPlaying);
        QVERIFY(player.errorText().isEmpty());
        QTRY_VERIFY_WITH_TIMEOUT(player.positionMs() > posBeforeNonFatal + 150, 3000);

        // 4. Pause & resume keep working cleanly at the live position.
        player.togglePlayPause();
        QTRY_VERIFY_WITH_TIMEOUT(!player.playing(), 2000);
        const qint64 pausedPos = player.positionMs();
        player.togglePlayPause();
        QTRY_VERIFY_WITH_TIMEOUT(player.playing(), 2000);
        QTRY_VERIFY_WITH_TIMEOUT(player.positionMs() > pausedPos + 150, 3000);

        // 5. A stale m_awaitingMediaLoad flag self-heals when media is already BufferedMedia/LoadedMedia.
        const qint64 posBeforeHeal = player.positionMs();
        player.m_awaitingMediaLoad = true;
        QTRY_VERIFY_WITH_TIMEOUT(!player.m_awaitingMediaLoad, 2000);
        QTRY_VERIFY_WITH_TIMEOUT(player.positionMs() > posBeforeHeal + 150, 3000);

        // 6. Same-second seek in transcoding mode does not leave m_awaitingMediaLoad stuck.
        settings.setAudioFormat(QStringLiteral("mp3"));
        player.playFromModel(&source, 0);
        QTRY_VERIFY_WITH_TIMEOUT(player.playing(), 4000);
        QTRY_VERIFY_WITH_TIMEOUT(!player.m_awaitingMediaLoad, 4000);
        player.seekMs(500);
        QTRY_VERIFY_WITH_TIMEOUT(!player.m_awaitingMediaLoad, 4000);
        QTRY_VERIFY_WITH_TIMEOUT(player.positionMs() > 650, 4000);

        // 7. Deferred format recreation completes once stopped.
        if (!defaultDev.isNull()) {
            player.m_audioFormatStale = true;
            player.stopPlayerQuietly(false);
            player.applyAudioOutputDevice(defaultDev, false);
            QVERIFY(!player.m_audioFormatStale);
        }

        // 8. Fatal load failure (HTTP 404) still clears stream lifecycle and reports errorText.
        settings.setAudioFormat(QStringLiteral("raw"));
        player.playFromModel(&source, 1);
        QTRY_VERIFY_WITH_TIMEOUT(!player.errorText().isEmpty(), 4000);
        QVERIFY(!player.m_hasActiveStream);
        QVERIFY(!player.playing());
}

void SonaCoreTests::cacheManagementLyricsCoverAndLibrary() {
        auto makePng = [](const QColor& color) {
            QImage img(32, 32, QImage::Format_ARGB32);
            img.fill(color);
            QByteArray bytes;
            QBuffer buf(&bytes);
            buf.open(QIODevice::WriteOnly);
            img.save(&buf, "PNG");
            return bytes;
        };
        const QByteArray redPng = makePng(QColor(220, 40, 40));
        const QByteArray bluePng = makePng(QColor(40, 90, 230));

        int lyricsVersion = 1;
        int catalogVersion = 1;
        bool serveBlueCover = false;

        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        connect(&server, &QTcpServer::newConnection, &server, [&]() {
            while (QTcpSocket* sock = server.nextPendingConnection()) {
                connect(sock, &QTcpSocket::readyRead, sock, [&, sock]() {
                    const QByteArray req = sock->readAll();
                    if (req.contains("/rest/getCoverArt.view")) {
                        sendHttpResponse(sock, serveBlueCover ? bluePng : redPng, "image/png");
                        return;
                    }
                    if (req.contains("/rest/getLyricsBySongId.view")) {
                        const QString prefix = lyricsVersion == 1
                            ? QStringLiteral("Old")
                            : (lyricsVersion == 2 ? QStringLiteral("New") : QStringLiteral("Fresh"));
                        const QByteArray body = QStringLiteral(
                            R"({"subsonic-response":{"status":"ok","lyricsList":{"structuredLyrics":[{"synced":true,"line":[{"start":0,"value":"%1 line 1"},{"start":10000,"value":"%1 line 2"}]}]}}})")
                            .arg(prefix)
                            .toUtf8();
                        sendHttpResponse(sock, body);
                        return;
                    }
                    if (req.contains("/rest/ping.view")) {
                        sendHttpResponse(
                            sock,
                            R"({"subsonic-response":{"status":"ok","type":"Navidrome","serverVersion":"0.54.0","openSubsonic":true}})");
                        return;
                    }
                    if (req.contains("/rest/getAlbumList2.view")) {
                        const QString name = catalogVersion == 1 ? QStringLiteral("Album V1") : QStringLiteral("Album V2");
                        const QByteArray body = QStringLiteral(
                            R"({"subsonic-response":{"status":"ok","albumList2":{"album":[{"id":"al-1","name":"%1","artist":"Artist","songCount":5,"duration":600}]}}})")
                            .arg(name)
                            .toUtf8();
                        sendHttpResponse(sock, body);
                        return;
                    }
                    if (req.contains("/rest/getRandomSongs.view")) {
                        sendHttpResponse(
                            sock,
                            R"({"subsonic-response":{"status":"ok","randomSongs":{"song":[{"id":"sg-1","title":"Song One","artist":"Artist","album":"Album","duration":180}]}}})");
                        return;
                    }
                    if (req.contains("/rest/getPlaylists.view")) {
                        const QString name = catalogVersion == 1 ? QStringLiteral("Playlist V1") : QStringLiteral("Playlist V2");
                        const QByteArray body = QStringLiteral(
                            R"({"subsonic-response":{"status":"ok","playlists":{"playlist":[{"id":"pl-1","name":"%1","songCount":3,"duration":300}]}}})")
                            .arg(name)
                            .toUtf8();
                        sendHttpResponse(sock, body);
                        return;
                    }
                    if (req.contains("/rest/getStarred2.view")) {
                        sendHttpResponse(
                            sock,
                            R"({"subsonic-response":{"status":"ok","starred2":{"artist":[],"album":[],"song":[]}}})");
                        return;
                    }
                    sendHttpResponse(sock, R"({"subsonic-response":{"status":"ok"}})");
                });
            }
        });

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString cfgDir = QDir(dir.path()).filePath(QStringLiteral("SonaMusic"));
        const QString cacheDir = QDir(dir.path()).filePath(QStringLiteral("Covers"));
        const QString baseUrl = QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());

        SettingsStore settings(cfgDir);
        SubsonicClient client;
        client.setCredentials(baseUrl, QStringLiteral("alice"), QStringLiteral("secret"));

        // 1. LyricsController cache stats, single-track reload, and clearCacheAndReload preserving position
        {
            LyricsController lyrics(&client);
            QCOMPARE(lyrics.cachedTrackCount(), 0);
            QCOMPARE(lyrics.cacheBytes(), qint64(0));
            QCOMPARE(lyrics.cacheSummaryText(), QStringLiteral("暂无内存缓存"));

            lyrics.loadForTrack(QStringLiteral("s1"), QStringLiteral("Artist"), QStringLiteral("Title"));
            QTRY_VERIFY(!lyrics.loading() && lyrics.hasLyrics());
            QCOMPARE(lyrics.cachedTrackCount(), 1);
            QVERIFY(lyrics.cacheBytes() > 0);
            QVERIFY(lyrics.cacheSummaryText().contains(QStringLiteral("1 首")));
            QCOMPARE(lyrics.model()->items().first().text, QStringLiteral("Old line 1"));

            lyrics.updatePosition(12000);
            QCOMPARE(lyrics.activeIndex(), 1);

            lyrics.prefetchForTrack(QStringLiteral("s2"), QStringLiteral("Artist 2"), QStringLiteral("Title 2"));
            QTRY_COMPARE(lyrics.cachedTrackCount(), 2);

            // reloadCurrentLyrics refreshes only current track and preserves active line position
            lyricsVersion = 2;
            lyrics.reloadCurrentLyrics();
            QTRY_VERIFY(!lyrics.loading() && lyrics.hasLyrics()
                        && lyrics.model()->items().first().text == QStringLiteral("New line 1"));
            QCOMPARE(lyrics.activeIndex(), 1);
            QCOMPARE(lyrics.cachedTrackCount(), 2);

            // clearCacheAndReload clears all cached tracks then reloads current track preserving position
            lyricsVersion = 3;
            lyrics.clearCacheAndReload();
            QCOMPARE(lyrics.cachedTrackCount(), 0);
            QTRY_VERIFY(!lyrics.loading() && lyrics.hasLyrics()
                        && lyrics.model()->items().first().text == QStringLiteral("Fresh line 1"));
            QCOMPARE(lyrics.activeIndex(), 1);
            QCOMPARE(lyrics.cachedTrackCount(), 1);

            lyrics.clearCache();
            QCOMPARE(lyrics.cachedTrackCount(), 0);
            QCOMPARE(lyrics.cacheBytes(), qint64(0));
            QCOMPARE(lyrics.cacheSummaryText(), QStringLiteral("暂无内存缓存"));
        }

        // 2. CoverCacheController stats, RAM-only clear, generation busting & CoverColorExtractor refresh
        {
            CoverImageProvider coverProvider(&client, cacheDir);
            CoverCacheController coverCache(&coverProvider);
            CoverColorExtractor colorExtractor(&coverProvider);
            auto conn = connect(&coverCache, &CoverCacheController::cacheGenerationChanged, &colorExtractor, [&colorExtractor]() {
                colorExtractor.refreshCurrentCover();
            });

            QCOMPARE(coverCache.cacheDirPath(), cacheDir);
            QCOMPARE(coverCache.cacheGeneration(), 0);

            colorExtractor.extractForCover(QStringLiteral("cov1"));
            QTRY_VERIFY(coverCache.cachedFileCount() >= 1);
            QTRY_VERIFY(coverProvider.cacheBytes() > 0);
            QTRY_VERIFY(coverProvider.memoryCacheBytes() > 0);
            QVERIFY(coverCache.cacheSummaryText().contains(QStringLiteral("1 张")));
            QTRY_VERIFY(colorExtractor.ambientTint().red() > colorExtractor.ambientTint().blue());

            // RAM-only clear frees memory cache while keeping disk files intact
            coverCache.clearMemoryCache();
            QCOMPARE(coverProvider.memoryCacheBytes(), qint64(0));
            QCOMPARE(coverCache.memoryCacheSizeText(), QStringLiteral("0 B"));
            QVERIFY(coverCache.cachedFileCount() >= 1);
            QVERIFY(coverProvider.cacheBytes() > 0);

            // Full clear bumps cacheGeneration and refreshes active CoverColorExtractor to new blue art
            serveBlueCover = true;
            coverCache.clearCache();
            QCOMPARE(coverCache.cacheGeneration(), 1);
            QTRY_VERIFY(colorExtractor.ambientTint().blue() > colorExtractor.ambientTint().red());

            // Clearing without an active refetch drops both disk and memory counts to zero immediately
            QObject::disconnect(conn);
            coverCache.clearCache();
            QCOMPARE(coverCache.cacheGeneration(), 2);
            QCOMPARE(coverCache.cachedFileCount(), 0);
            QCOMPARE(coverProvider.cacheBytes(), qint64(0));
            QCOMPARE(coverProvider.memoryCacheBytes(), qint64(0));
        }

        // 3. LibraryController cacheSummaryText and clearCatalogCache reload while staying connected
        {
            LibraryController library(&client, &settings);
            QCOMPARE(library.cacheSummaryText(), QStringLiteral("暂无缓存"));

            library.connectToServer(baseUrl, QStringLiteral("alice"), QStringLiteral("secret"));
            QTRY_VERIFY(library.connected());
            QTRY_VERIFY(library.frequentAlbums()->count() == 1 && library.playlists()->count() == 1
                        && library.randomSongs()->count() == 1);
            QCOMPARE(library.frequentAlbums()->items().first().name, QStringLiteral("Album V1"));
            QCOMPARE(library.playlists()->items().first().name, QStringLiteral("Playlist V1"));
            QVERIFY(library.cacheSummaryText().contains(QStringLiteral("1 专辑")));
            QVERIFY(library.cacheSummaryText().contains(QStringLiteral("1 歌曲")));
            QVERIFY(library.cacheSummaryText().contains(QStringLiteral("1 歌单")));

            catalogVersion = 2;
            library.clearCatalogCache();
            QVERIFY(library.connected());
            QTRY_VERIFY(library.frequentAlbums()->count() == 1
                        && library.frequentAlbums()->items().first().name == QStringLiteral("Album V2"));
            QTRY_VERIFY(library.playlists()->count() == 1
                        && library.playlists()->items().first().name == QStringLiteral("Playlist V2"));
        }
}

QTEST_MAIN(SonaCoreTests)
