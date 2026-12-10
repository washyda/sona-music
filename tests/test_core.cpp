#include "test_core.h"

#include "core/CoverImageProvider.h"
#include "core/LyricsController.h"
#include "core/Models.h"
#include "core/SettingsStore.h"
#include "core/SubsonicClient.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>
#include <QQuickImageResponse>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest/QtTest>

#include <memory>

#ifdef Q_OS_UNIX
#include <sys/stat.h>
#include <unistd.h>
#endif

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
                    const QByteArray resp =
                        "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: "
                        + QByteArray::number(body.size())
                        + "\r\nConnection: close\r\n\r\n"
                        + body;
                    sock->write(resp);
                    sock->flush();
                    sock->disconnectFromHost();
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
                    const QByteArray resp =
                        "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: "
                        + QByteArray::number(largePayload.size())
                        + "\r\nConnection: close\r\n\r\n"
                        + largePayload;
                    sock->write(resp);
                    sock->flush();
                    payloadSent = true;
                    sock->disconnectFromHost();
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
                    const QByteArray resp =
                        "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: "
                        + QByteArray::number(body.size())
                        + "\r\nConnection: close\r\n\r\n"
                        + body;
                    sock->write(resp);
                    sock->flush();
                    sock->disconnectFromHost();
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
                    const QByteArray resp =
                        "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: "
                        + QByteArray::number(body.size())
                        + "\r\nConnection: close\r\n\r\n"
                        + body;
                    sock->write(resp);
                    sock->flush();
                    sock->disconnectFromHost();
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
                    const QByteArray resp =
                        "HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nContent-Length: "
                        + QByteArray::number(pngBytes.size())
                        + "\r\nConnection: close\r\n\r\n"
                        + pngBytes;
                    sock->write(resp);
                    sock->flush();
                    sock->disconnectFromHost();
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

QTEST_MAIN(SonaCoreTests)
