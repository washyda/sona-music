import QtQuick
import QtQuick.Window
import YesPlayMusic

Item {
    id: root

    Rectangle {
        anchors.fill: parent
        color: Theme.bgBase

        Rectangle {
            width: 520
            height: 520
            radius: 260
            x: -120
            y: -140
            color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.12)
        }

        Rectangle {
            width: 440
            height: 440
            radius: 220
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.rightMargin: -110
            anchors.bottomMargin: -130
            color: Qt.rgba(Theme.accentSoft.r, Theme.accentSoft.g, Theme.accentSoft.b, 0.10)
        }
    }

    // Click empty backdrop to release input focus cleanly; drag empty backdrop to move window
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton
        property real pressX: 0
        property real pressY: 0
        property bool moveStarted: false

        onPressed: function(mouse) {
            root.forceActiveFocus()
            pressX = mouse.x
            pressY = mouse.y
            moveStarted = false
        }
        onPositionChanged: function(mouse) {
            if (!pressed || moveStarted || !Window.window)
                return
            if (Math.abs(mouse.x - pressX) >= 3 || Math.abs(mouse.y - pressY) >= 3) {
                moveStarted = true
                Window.window.startSystemMove()
            }
        }
        onReleased: moveStarted = false
        onCanceled: moveStarted = false
        onDoubleClicked: {
            const w = Window.window
            if (!w)
                return
            if (w.visibility === Window.Maximized || w.visibility === Window.FullScreen)
                w.showNormal()
            else
                w.showMaximized()
        }
    }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(450, parent.width - 48)
        height: formCol.implicitHeight + 64
        radius: Theme.radiusXl
        color: Theme.bgCard
        border.width: 1
        border.color: Theme.borderSubtle
        antialiasing: true

        MouseArea {
            anchors.fill: parent
        }

        Column {
            id: formCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 32
            spacing: 18

            Row {
                spacing: 14

                Image {
                    width: 48
                    height: 48
                    source: "qrc:/qt/qml/YesPlayMusic/assets/app/sona-music.svg"
                    sourceSize.width: 96
                    sourceSize.height: 96
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                }

                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 3

                    Text {
                        text: "连接 Navidrome 音乐库"
                        color: Theme.textPrimary
                        font.pixelSize: 20
                        font.weight: Font.Bold
                    }

                    Text {
                        text: "Sona 音乐 · OpenSubsonic 桌面端"
                        color: Theme.textSecondary
                        font.pixelSize: 13
                    }
                }
            }

            Column {
                width: parent.width
                spacing: 6

                Text {
                    text: "服务器地址"
                    color: Theme.textSecondary
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }

                AppTextField {
                    id: urlField
                    width: parent.width
                    height: 44
                    leadingIcon: "server"
                    placeholderText: "https://music.example.com 或 http://localhost:4533"
                    text: settingsStore.serverUrl
                    enabled: !libraryController.connecting
                    nextFocusItem: userField
                    onTextEdited: libraryController.clearConnectError()
                    onAccepted: userField.focusInput()
                }
            }

            Column {
                width: parent.width
                spacing: 6

                Text {
                    text: "用户名"
                    color: Theme.textSecondary
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }

                AppTextField {
                    id: userField
                    width: parent.width
                    height: 44
                    placeholderText: "Navidrome 用户名"
                    text: settingsStore.username
                    enabled: !libraryController.connecting
                    prevFocusItem: urlField
                    nextFocusItem: passField
                    onTextEdited: libraryController.clearConnectError()
                    onAccepted: passField.focusInput()
                }
            }

            Column {
                width: parent.width
                spacing: 6

                Text {
                    text: "密码"
                    color: Theme.textSecondary
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }

                AppTextField {
                    id: passField
                    width: parent.width
                    height: 44
                    passwordField: true
                    placeholderText: "输入登录密码"
                    text: ""
                    enabled: !libraryController.connecting
                    prevFocusItem: userField
                    onTextEdited: libraryController.clearConnectError()
                    onAccepted: submitLogin()
                }
            }

            Rectangle {
                visible: libraryController.connectError.length > 0
                width: parent.width
                height: errText.implicitHeight + 18
                radius: Theme.radiusSm
                color: Qt.rgba(Theme.dangerColor.r, Theme.dangerColor.g, Theme.dangerColor.b, 0.14)
                border.width: 1
                border.color: Qt.rgba(Theme.dangerColor.r, Theme.dangerColor.g, Theme.dangerColor.b, 0.4)

                Text {
                    id: errText
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: 9
                    anchors.rightMargin: 9
                    text: libraryController.connectError
                    textFormat: Text.PlainText
                    color: Theme.dangerColor
                    font.pixelSize: 13
                    wrapMode: Text.Wrap
                    maximumLineCount: 4
                    elide: Text.ElideRight
                }
            }

            Rectangle {
                width: parent.width
                height: 46
                radius: Theme.radiusMd
                color: loginMouse.containsMouse && !libraryController.connecting ? Theme.accentSoft : Theme.accent
                opacity: libraryController.connecting ? 0.72 : 1.0
                scale: loginMouse.pressed ? 0.98 : 1.0

                Behavior on color { ColorAnimation { duration: 140 } }
                Behavior on scale { NumberAnimation { duration: 90 } }

                Text {
                    anchors.centerIn: parent
                    text: libraryController.connecting ? "正在握手认证..." : "连接并同步曲库"
                    color: "#FFFFFF"
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }

                MouseArea {
                    id: loginMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: !libraryController.connecting
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.WaitCursor
                    onClicked: submitLogin()
                }
            }

            Text {
                width: parent.width
                text: "登录采用 Subsonic salted MD5 Token 认证，凭据仅保存于本地用户配置目录。"
                color: Theme.textMuted
                font.pixelSize: 12
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
            }
        }
    }

    function submitLogin() {
        if (libraryController.connecting)
            return
        libraryController.connectToServer(urlField.text, userField.text, passField.text)
    }
}
