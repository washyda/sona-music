import QtQuick
import QtQuick.Controls
import QtQuick.Window
import YesPlayMusic

Rectangle {
    id: root

    property string currentRoute: "home"
    property string activePlaylistId: ""

    signal navigateRequested(string route)
    signal playlistRequested(string playlistId)

    width: Theme.sidebarWidth
    color: Theme.bgSidebar

    Rectangle {
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        width: 1
        color: Theme.borderSubtle
    }

    readonly property var navItems: [
        { route: "home",        label: "探索发现", icon: "home" },
        { route: "recordshelf", label: "唱片架",   icon: "layers" },
        { route: "coverflow",   label: "Coverflow", icon: "disc" },
        { route: "genres",      label: "音乐曲风", icon: "tags" },
        { route: "favorites",   label: "我喜欢的", icon: "heart" },
        { route: "settings",    label: "偏好设置", icon: "settings" }
    ]

    // Top drag region covering the traffic-light strip and brand header
    MouseArea {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 92
        acceptedButtons: Qt.LeftButton
        property real pressX: 0
        property real pressY: 0
        property bool moveStarted: false

        onPressed: function(mouse) {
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

    component BounceHighlight: Rectangle {
        id: hlRoot
        property bool active: false
        property real barHeight: 18

        function pulse() {
            pulseAnim.restart()
        }

        anchors.fill: parent
        radius: Theme.radiusSm
        color: Theme.accentBg
        opacity: 0.0
        scale: 0.92
        visible: opacity > 0.005
        state: active ? "active" : "inactive"

        Rectangle {
            id: hlFlash
            anchors.fill: parent
            radius: parent.radius
            color: Theme.accent
            opacity: 0.0
            visible: opacity > 0.005
        }

        Rectangle {
            id: hlBar
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            width: 3
            height: 6
            radius: 2
            color: Theme.accent
        }

        ParallelAnimation {
            id: pulseAnim
            NumberAnimation {
                target: hlRoot
                property: "scale"
                from: 0.96
                to: 1.0
                duration: 280
                easing.type: Easing.OutBack
                easing.overshoot: 1.6
            }
            SequentialAnimation {
                NumberAnimation {
                    target: hlFlash
                    property: "opacity"
                    to: 0.16
                    duration: 80
                    easing.type: Easing.OutQuad
                }
                NumberAnimation {
                    target: hlFlash
                    property: "opacity"
                    to: 0.0
                    duration: 230
                    easing.type: Easing.OutCubic
                }
            }
        }

        states: [
            State {
                name: "active"
                PropertyChanges { target: hlRoot; opacity: 1.0; scale: 1.0 }
                PropertyChanges { target: hlBar; height: hlRoot.barHeight }
            },
            State {
                name: "inactive"
                PropertyChanges { target: hlRoot; opacity: 0.0; scale: 0.92 }
                PropertyChanges { target: hlBar; height: 6 }
            }
        ]

        transitions: [
            Transition {
                from: "inactive"
                to: "active"
                ParallelAnimation {
                    NumberAnimation {
                        target: hlRoot
                        property: "opacity"
                        duration: 170
                        easing.type: Easing.OutCubic
                    }
                    NumberAnimation {
                        target: hlRoot
                        property: "scale"
                        from: 0.92
                        to: 1.0
                        duration: 320
                        easing.type: Easing.OutBack
                        easing.overshoot: 1.6
                    }
                    NumberAnimation {
                        target: hlBar
                        property: "height"
                        from: 6
                        to: hlRoot.barHeight
                        duration: 320
                        easing.type: Easing.OutBack
                        easing.overshoot: 1.8
                    }
                    SequentialAnimation {
                        NumberAnimation {
                            target: hlFlash
                            property: "opacity"
                            to: 0.16
                            duration: 85
                            easing.type: Easing.OutQuad
                        }
                        NumberAnimation {
                            target: hlFlash
                            property: "opacity"
                            to: 0.0
                            duration: 240
                            easing.type: Easing.OutCubic
                        }
                    }
                }
            },
            Transition {
                from: "active"
                to: "inactive"
                ParallelAnimation {
                    NumberAnimation {
                        target: hlRoot
                        property: "opacity"
                        duration: 150
                        easing.type: Easing.OutQuad
                    }
                    NumberAnimation {
                        target: hlRoot
                        property: "scale"
                        duration: 160
                        easing.type: Easing.OutCubic
                    }
                    NumberAnimation {
                        target: hlBar
                        property: "height"
                        duration: 150
                        easing.type: Easing.OutQuad
                    }
                    NumberAnimation {
                        target: hlFlash
                        property: "opacity"
                        to: 0.0
                        duration: 80
                    }
                }
            }
        ]
    }

    Column {
        anchors.fill: parent
        anchors.topMargin: 50
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        anchors.bottomMargin: 12
        spacing: 16

        Row {
            width: parent.width
            leftPadding: 8
            spacing: 10

            Image {
                width: 30
                height: 30
                source: "qrc:/qt/qml/YesPlayMusic/assets/app/sona-music.svg"
                sourceSize.width: 60
                sourceSize.height: 60
                fillMode: Image.PreserveAspectFit
                smooth: true
            }

            Column {
                anchors.verticalCenter: parent.verticalCenter
                spacing: 0

                Text {
                    text: "Sona 音乐"
                    color: Theme.textPrimary
                    font.pixelSize: 15
                    font.weight: Font.Bold
                }

                Text {
                    text: "NAVIDROME"
                    color: Theme.textMuted
                    font.pixelSize: 9
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.9
                }
            }
        }

        // Primary nav items with in-place bounce light-up highlight
        Column {
            width: parent.width
            spacing: 4

            Repeater {
                model: root.navItems

                delegate: Item {
                    id: navBtn
                    required property var modelData
                    readonly property bool selected: root.currentRoute === modelData.route

                    width: parent.width
                    height: 38
                    scale: navHover.pressed ? 0.96 : 1.0
                    Behavior on scale { NumberAnimation { duration: 85; easing.type: Easing.OutQuad } }

                    Rectangle {
                        anchors.fill: parent
                        radius: Theme.radiusSm
                        color: (!navBtn.selected && navHover.containsMouse) ? Theme.bgCardHover : "transparent"
                        Behavior on color { ColorAnimation { duration: 110 } }
                    }

                    BounceHighlight {
                        id: navActiveBg
                        active: navBtn.selected
                        barHeight: 18
                    }

                    Row {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 11

                        Icon {
                            anchors.verticalCenter: parent.verticalCenter
                            name: navBtn.modelData.icon
                            size: 17
                            color: navBtn.selected ? Theme.accent : Theme.textSecondary
                        }

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: navBtn.modelData.label
                            color: navBtn.selected ? Theme.accent : Theme.textPrimary
                            font.pixelSize: 14
                            font.weight: navBtn.selected ? Font.DemiBold : Font.Medium
                            elide: Text.ElideRight

                            Behavior on color { ColorAnimation { duration: 130 } }
                        }
                    }

                    MouseArea {
                        id: navHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (navBtn.selected)
                                navActiveBg.pulse()
                            root.navigateRequested(navBtn.modelData.route)
                        }
                    }
                }
            }
        }

        Column {
            width: parent.width
            spacing: 8

            Rectangle {
                width: parent.width
                height: 1
                color: Theme.borderSubtle
            }

            Row {
                width: parent.width
                leftPadding: 10
                rightPadding: 8

                Text {
                    text: "创建的歌单"
                    color: Theme.textMuted
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.6
                }
            }
        }

        ListView {
            id: playlistList
            width: parent.width
            height: Math.max(0, parent.height - y)
            clip: true
            spacing: 3
            boundsBehavior: Flickable.StopAtBounds
            maximumFlickVelocity: 5500
            flickDeceleration: 2200
            model: libraryController.playlists

            FastWheelScroll { target: playlistList; stepPx: 140 }

            ScrollBar.vertical: ScrollBar {
                policy: ScrollBar.AsNeeded
                width: 4
            }

            delegate: Item {
                id: plItem
                required property string playlistId
                required property string name
                required property string coverArtId
                required property int songCount

                readonly property bool isActive: root.currentRoute === "detail"
                    && libraryController.detailKind === "playlist"
                    && root.activePlaylistId === plItem.playlistId

                width: playlistList.width
                height: 36
                scale: plMouse.pressed ? 0.96 : 1.0
                Behavior on scale { NumberAnimation { duration: 85; easing.type: Easing.OutQuad } }

                Rectangle {
                    anchors.fill: parent
                    radius: Theme.radiusSm
                    color: (!plItem.isActive && plMouse.containsMouse) ? Theme.bgCardHover : "transparent"
                    Behavior on color { ColorAnimation { duration: 110 } }
                }

                BounceHighlight {
                    id: plActiveBg
                    active: plItem.isActive
                    barHeight: 16
                }

                Row {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 8
                    spacing: 9

                    RoundedImage {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 24
                        height: 24
                        radius: 6
                        source: plItem.coverArtId.length > 0
                            ? ("image://cover/" + encodeURIComponent(plItem.coverArtId) + "?size=128")
                            : ""
                        sourceSizeWidth: 128
                        fallbackIcon: "list-music"
                        fallbackIconSize: 13
                    }

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.max(24, parent.width - 24 - 20 - songCountText.implicitWidth)
                        text: plItem.name
                        textFormat: Text.PlainText
                        color: plItem.isActive ? Theme.accent : Theme.textPrimary
                        font.pixelSize: 13
                        font.weight: plItem.isActive ? Font.DemiBold : Font.Normal
                        elide: Text.ElideRight

                        Behavior on color { ColorAnimation { duration: 130 } }
                    }

                    Text {
                        id: songCountText
                        anchors.verticalCenter: parent.verticalCenter
                        text: plItem.songCount > 0 ? plItem.songCount.toString() : ""
                        textFormat: Text.PlainText
                        color: Theme.textMuted
                        font.pixelSize: 11
                    }
                }

                MouseArea {
                    id: plMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        if (plItem.isActive)
                            plActiveBg.pulse()
                        root.playlistRequested(plItem.playlistId)
                    }
                }
            }

            footer: Item {
                width: playlistList.width
                height: playlistList.count === 0 ? 52 : 8

                Text {
                    visible: playlistList.count === 0
                    anchors.centerIn: parent
                    text: libraryController.playlistsLoading
                        ? "正在加载歌单..."
                        : (libraryController.playlistsError.length > 0 ? "歌单加载失败，点击重试" : "暂无 Navidrome 歌单")
                    color: libraryController.playlistsError.length > 0 ? Theme.dangerColor : Theme.textMuted
                    font.pixelSize: 12
                }

                MouseArea {
                    anchors.fill: parent
                    enabled: playlistList.count === 0 && !libraryController.playlistsLoading && libraryController.playlistsError.length > 0
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: libraryController.ensurePlaylistsLoaded()
                }
            }
        }
    }
}
