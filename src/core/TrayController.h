#pragma once

#include <QAction>
#include <QMenu>
#include <QObject>
#include <QPointer>
#include <QSystemTrayIcon>

class PlayerController;

class TrayController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ isAvailable CONSTANT)
    Q_PROPERTY(bool quitting READ isQuitting NOTIFY quittingChanged)

public:
    explicit TrayController(PlayerController* player, bool enableTray = true, QObject* parent = nullptr);
    ~TrayController() override;

    bool isAvailable() const { return m_available; }
    bool isQuitting() const { return m_quitting; }

    Q_INVOKABLE void requestQuit();

signals:
    void toggleWindowRequested();
    void showWindowRequested();
    void quittingChanged();

private slots:
    void syncPlaybackState();

private:
    QPointer<PlayerController> m_player;
    QSystemTrayIcon* m_tray = nullptr;
    QMenu* m_menu = nullptr;
    QAction* m_trackAction = nullptr;
    QAction* m_playPauseAction = nullptr;
    bool m_available = false;
    bool m_quitting = false;
};
