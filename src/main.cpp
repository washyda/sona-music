#include "core/CoverColorExtractor.h"
#include "core/CoverImageProvider.h"
#include "core/IconImageProvider.h"
#include "core/LibraryController.h"
#include "core/LyricsController.h"
#include "core/MediaRuntime.h"
#include "core/Models.h"
#include "core/PlayerController.h"
#include "core/SettingsStore.h"
#include "core/SubsonicClient.h"
#include "core/TrayController.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QIcon>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#ifndef QT_NO_SESSIONMANAGER
#include <QSessionManager>
#endif
#include <QStandardPaths>
#include <QTimer>

#include <memory>

#ifdef Q_OS_UNIX
#include <sys/stat.h>
#include <unistd.h>
#endif

#ifdef __GLIBC__
#include <malloc.h>
#endif

namespace {
QString instanceRuntimeDir() {
    QString base = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (base.isEmpty()) {
#ifdef Q_OS_UNIX
        base = QDir(QDir::tempPath()).filePath(QStringLiteral("sona-music-%1").arg(::getuid()));
#else
        base = QDir(QDir::tempPath()).filePath(QStringLiteral("sona-music"));
#endif
    } else {
        base = QDir(base).filePath(QStringLiteral("sona-music"));
    }
    QDir().mkpath(base);
#ifdef Q_OS_UNIX
    ::chmod(QFile::encodeName(base).constData(), 0700);
#endif
    return base;
}

bool sendInstanceCommand(const QString& socketPath, const QByteArray& command) {
    QLocalSocket probe;
    probe.connectToServer(socketPath);
    if (!probe.waitForConnected(250)) {
        return false;
    }
    const qint64 written = probe.write(command);
    probe.flush();
    const bool flushed = (written == command.size()) && (probe.bytesToWrite() == 0 || probe.waitForBytesWritten(400));
    probe.disconnectFromServer();
    return flushed;
}
}

int main(int argc, char* argv[]) {
    bool rawWantsQuit = false;
    for (int i = 1; i < argc; ++i) {
        if (argv[i] && QLatin1String(argv[i]) == QLatin1String("--quit")) {
            rawWantsQuit = true;
            break;
        }
    }
    const bool isOffscreen = qEnvironmentVariable("QT_QPA_PLATFORM") == QLatin1String("offscreen");
    const bool multiInstance = qEnvironmentVariableIntValue("SONA_ALLOW_MULTI_INSTANCE") == 1;
    if (rawWantsQuit) {
        if (isOffscreen || multiInstance) {
            return 1;
        }
        QCoreApplication cliApp(argc, argv);
        const QString sockPath = QDir(instanceRuntimeDir()).filePath(QStringLiteral("instance.sock"));
        return sendInstanceCommand(sockPath, "quit\n") ? 0 : 1;
    }

    // Enable Qt's vsync-locked threaded render loop on Wayland/X11 desktops (e.g. 160Hz)
    // instead of the 60Hz basic fallback loop, unless overridden or running offscreen.
    if (!qEnvironmentVariableIsSet("QSG_RENDER_LOOP") && !isOffscreen) {
        qputenv("QSG_RENDER_LOOP", "threaded");
    }
    if (!qEnvironmentVariableIsSet("QSG_ATLAS_WIDTH") && !isOffscreen) {
        qputenv("QSG_ATLAS_WIDTH", "2048");
    }
    if (!qEnvironmentVariableIsSet("QSG_ATLAS_HEIGHT") && !isOffscreen) {
        qputenv("QSG_ATLAS_HEIGHT", "1024");
    }
#ifdef Q_OS_LINUX
    // Prefer Qt's PulseAudio backend (via pipewire-pulse when available) unless overridden,
    // avoiding a Qt 6.11 native PipeWire stream-teardown crash in libpipewire's on_remote_data.
    if (!qEnvironmentVariableIsSet("QT_AUDIO_BACKEND")) {
        const QString runtimeBase = qEnvironmentVariable("XDG_RUNTIME_DIR");
        const bool hasPulse = !qEnvironmentVariable("PULSE_SERVER").trimmed().isEmpty()
            || (!runtimeBase.isEmpty() && QFileInfo::exists(QDir(runtimeBase).filePath(QStringLiteral("pulse/native"))));
        if (hasPulse) {
            qputenv("QT_AUDIO_BACKEND", "pulseaudio");
        }
    }
#endif

    configureAudioOnlyMediaRuntime();
    QApplication app(argc, argv);
    QFont defaultFont = app.font();
    defaultFont.setStyleStrategy(static_cast<QFont::StyleStrategy>(
        defaultFont.styleStrategy() | QFont::PreferAntialias | QFont::NoSubpixelAntialias));
    app.setFont(defaultFont);
    app.setApplicationName(QStringLiteral("SonaMusic"));
    app.setOrganizationName(QStringLiteral("SonaMusic"));
    app.setApplicationDisplayName(QStringLiteral("Sona 音乐"));
    app.setDesktopFileName(QStringLiteral("sona-music"));
    app.setWindowIcon(QIcon(QStringLiteral(":/qt/qml/YesPlayMusic/assets/app/sona-music.svg")));

    const QString runtimeDir = (!isOffscreen && !multiInstance) ? instanceRuntimeDir() : QString();
    const QString instanceSocketPath = runtimeDir.isEmpty() ? QString() : QDir(runtimeDir).filePath(QStringLiteral("instance.sock"));
    const QString instanceLockPath = runtimeDir.isEmpty() ? QString() : QDir(runtimeDir).filePath(QStringLiteral("instance.lock"));
    std::unique_ptr<QLockFile> instanceLock;

    if (!isOffscreen && !multiInstance) {
        instanceLock = std::make_unique<QLockFile>(instanceLockPath);
        instanceLock->setStaleLockTime(0);
        if (!instanceLock->tryLock(0)) {
            if (sendInstanceCommand(instanceSocketPath, "show\n")) {
                return 0;
            }
            return 1;
        }
    }

    QQuickStyle::setStyle(QStringLiteral("Basic"));

    qmlRegisterUncreatableType<TrackListModel>("YesPlayMusic", 1, 0, "TrackListModel", QStringLiteral("Owned by C++ controller"));
    qmlRegisterUncreatableType<AlbumListModel>("YesPlayMusic", 1, 0, "AlbumListModel", QStringLiteral("Owned by C++ controller"));
    qmlRegisterUncreatableType<ArtistListModel>("YesPlayMusic", 1, 0, "ArtistListModel", QStringLiteral("Owned by C++ controller"));
    qmlRegisterUncreatableType<PlaylistListModel>("YesPlayMusic", 1, 0, "PlaylistListModel", QStringLiteral("Owned by C++ controller"));
    qmlRegisterUncreatableType<GenreListModel>("YesPlayMusic", 1, 0, "GenreListModel", QStringLiteral("Owned by C++ controller"));
    qmlRegisterUncreatableType<LyricsListModel>("YesPlayMusic", 1, 0, "LyricsListModel", QStringLiteral("Owned by C++ controller"));

    SettingsStore settingsStore;
    SubsonicClient subsonicClient;
    auto* coverProvider = new CoverImageProvider(&subsonicClient);
    CoverCacheController coverCache(coverProvider);
    CoverColorExtractor coverColors(coverProvider);
    LyricsController lyricsController(&subsonicClient);
    LibraryController libraryController(&subsonicClient, &settingsStore);
    PlayerController playerController(&subsonicClient, &settingsStore, &lyricsController, &coverColors, coverProvider);
    TrayController trayController(&playerController, !isOffscreen);

    if (trayController.isAvailable()) {
        app.setQuitOnLastWindowClosed(false);
    }

    QLocalServer instanceServer;
    if (!isOffscreen && !multiInstance) {
        instanceServer.setSocketOptions(QLocalServer::UserAccessOption);
        QLocalServer::removeServer(instanceSocketPath);
        if (instanceServer.listen(instanceSocketPath)) {
            QObject::connect(&instanceServer, &QLocalServer::newConnection, &trayController, [&instanceServer, &trayController]() {
                while (QLocalSocket* client = instanceServer.nextPendingConnection()) {
                    auto buffer = std::make_shared<QByteArray>();
                    QObject::connect(client, &QLocalSocket::readyRead, client, [client, buffer, &trayController]() {
                        buffer->append(client->read(64 - buffer->size()));
                        const int nl = buffer->indexOf('\n');
                        if (nl < 0 && buffer->size() < 64) {
                            return;
                        }
                        const QByteArray cmd = (nl >= 0 ? buffer->left(nl) : *buffer).trimmed();
                        if (cmd == "quit") {
                            trayController.requestQuit();
                        } else if (cmd == "show") {
                            emit trayController.showWindowRequested();
                        }
                        client->disconnectFromServer();
                    });
                    QObject::connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
                }
            });
        }
    }

    libraryController.setSongStarLookup([&playerController](const QString& songId) -> std::optional<bool> {
        for (const auto* model : {playerController.queueModel(), playerController.similarSongsModel()}) {
            for (const auto& item : model->items()) {
                if (item.id == songId) {
                    return item.starred;
                }
            }
        }
        return std::nullopt;
    });
    QObject::connect(
        &libraryController,
        &LibraryController::songStarredUpdated,
        &playerController,
        &PlayerController::syncStarred);
    QObject::connect(
        &libraryController,
        &LibraryController::starredSongsSynced,
        &playerController,
        &PlayerController::syncStarredSet);
    QObject::connect(&libraryController, &LibraryController::connectionChanged, &playerController, [&libraryController, &playerController]() {
        if (!libraryController.connected() && !libraryController.connecting()) {
            playerController.resetForDisconnect();
        } else if (libraryController.connected()) {
            playerController.restoreSavedPlaybackState();
        }
    });
#ifndef QT_NO_SESSIONMANAGER
    QObject::connect(&app, &QGuiApplication::commitDataRequest, &playerController, [&playerController, &settingsStore](QSessionManager&) {
        playerController.flushPlaybackState();
        settingsStore.flush();
    });
#endif

    QQmlApplicationEngine engine;
    QObject::connect(&coverCache, &CoverCacheController::cacheGenerationChanged, &coverColors, [&coverColors]() {
        coverColors.refreshCurrentCover();
    });
    QObject::connect(&coverCache, &CoverCacheController::trimMemoryRequested, &engine, [&engine, &app]() {
        for (QObject* obj : engine.rootObjects()) {
            if (auto* win = qobject_cast<QQuickWindow*>(obj)) {
                if (!win->isVisible()) {
                    win->releaseResources();
                }
            }
        }
        engine.trimComponentCache();
        engine.collectGarbage();
        QTimer::singleShot(250, &app, []() {
#ifdef __GLIBC__
            malloc_trim(0);
#endif
        });
    });
    engine.addImageProvider(QStringLiteral("cover"), coverProvider);
    engine.addImageProvider(QStringLiteral("icon"), new IconImageProvider());
    engine.rootContext()->setContextProperty(QStringLiteral("settingsStore"), &settingsStore);
    engine.rootContext()->setContextProperty(QStringLiteral("libraryController"), &libraryController);
    engine.rootContext()->setContextProperty(QStringLiteral("playerController"), &playerController);
    engine.rootContext()->setContextProperty(QStringLiteral("lyricsController"), &lyricsController);
    engine.rootContext()->setContextProperty(QStringLiteral("coverColors"), &coverColors);
    engine.rootContext()->setContextProperty(QStringLiteral("coverCache"), &coverCache);
    engine.rootContext()->setContextProperty(QStringLiteral("trayController"), &trayController);

    const QUrl url(QStringLiteral("qrc:/qt/qml/YesPlayMusic/qml/Main.qml"));
    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection);
    engine.load(url);

    return app.exec();
}
