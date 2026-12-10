#include "TrayController.h"
#include "PlayerController.h"

#include <QCoreApplication>
#include <QIcon>

TrayController::TrayController(PlayerController* player, bool enableTray, QObject* parent)
    : QObject(parent)
    , m_player(player) {
    if (!enableTray || !QSystemTrayIcon::isSystemTrayAvailable()) {
        return;
    }

    m_available = true;
    const QIcon appIcon(QStringLiteral(":/qt/qml/YesPlayMusic/assets/app/sona-music.svg"));

    m_menu = new QMenu();
    m_trackAction = m_menu->addAction(QStringLiteral("未在播放"));
    m_trackAction->setEnabled(false);

    m_menu->addSeparator();

    QAction* toggleAction = m_menu->addAction(QStringLiteral("显示 / 隐藏窗口"));
    connect(toggleAction, &QAction::triggered, this, &TrayController::toggleWindowRequested);

    m_playPauseAction = m_menu->addAction(QStringLiteral("播放 / 暂停"));
    connect(m_playPauseAction, &QAction::triggered, this, [this]() {
        if (m_player) {
            m_player->togglePlayPause();
        }
    });

    QAction* prevAction = m_menu->addAction(QStringLiteral("上一首"));
    connect(prevAction, &QAction::triggered, this, [this]() {
        if (m_player) {
            m_player->previous();
        }
    });

    QAction* nextAction = m_menu->addAction(QStringLiteral("下一首"));
    connect(nextAction, &QAction::triggered, this, [this]() {
        if (m_player) {
            m_player->next();
        }
    });

    m_menu->addSeparator();

    QAction* quitAction = m_menu->addAction(QStringLiteral("退出 Sona 音乐"));
    connect(quitAction, &QAction::triggered, this, &TrayController::requestQuit);

    m_tray = new QSystemTrayIcon(appIcon, this);
    m_tray->setContextMenu(m_menu);
    m_tray->setToolTip(QStringLiteral("Sona 音乐 · Navidrome"));
    connect(m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger) {
            emit toggleWindowRequested();
        }
    });

    if (m_player) {
        connect(m_player, &PlayerController::trackChanged, this, &TrayController::syncPlaybackState);
        connect(m_player, &PlayerController::playbackStateChanged, this, &TrayController::syncPlaybackState);
    }

    syncPlaybackState();
    m_tray->show();
}

TrayController::~TrayController() {
    if (m_tray) {
        m_tray->setContextMenu(nullptr);
        m_tray->hide();
    }
    delete m_menu;
}

void TrayController::requestQuit() {
    if (m_quitting) {
        return;
    }
    m_quitting = true;
    emit quittingChanged();
    if (m_tray) {
        m_tray->hide();
    }
    QCoreApplication::quit();
}

void TrayController::syncPlaybackState() {
    if (!m_tray || !m_player) {
        return;
    }

    auto setActionTextIfChanged = [](QAction* action, const QString& text) {
        if (action && action->text() != text) {
            action->setText(text);
        }
    };
    auto setToolTipIfChanged = [this](const QString& tip) {
        if (m_tray && m_tray->toolTip() != tip) {
            m_tray->setToolTip(tip);
        }
    };

    if (m_player->hasTrack()) {
        const QString label = QStringLiteral("%1 - %2").arg(m_player->currentTitle(), m_player->currentArtist());
        QString escapedLabel = label;
        escapedLabel.replace(QLatin1Char('&'), QStringLiteral("&&"));
        const QString statusPrefix = m_player->playing() ? QStringLiteral("正在播放") : QStringLiteral("已暂停");
        setActionTextIfChanged(m_trackAction, QStringLiteral("%1: %2").arg(statusPrefix, escapedLabel));
        setActionTextIfChanged(m_playPauseAction, m_player->playing() ? QStringLiteral("暂停播放") : QStringLiteral("继续播放"));
        setToolTipIfChanged(QStringLiteral("%1\n%2 · Sona 音乐").arg(label, statusPrefix));
    } else {
        setActionTextIfChanged(m_trackAction, QStringLiteral("未在播放"));
        setActionTextIfChanged(m_playPauseAction, QStringLiteral("播放 / 暂停"));
        setToolTipIfChanged(QStringLiteral("Sona 音乐 · Navidrome"));
    }
}
