import QtQuick
import QtQuick.Controls
import QtQuick.Window
import YesPlayMusic

Item {
    id: root

    property bool isOpen: false
    property int activeTab: 0 // Lyrics, queue, similar tracks
    property int lastTab: 0
    property int tabSlideDir: 1
    readonly property color secondaryTextColor: Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.80)

    onActiveTabChanged: {
        tabSlideDir = activeTab >= lastTab ? 1 : -1
        lastTab = activeTab
        npTabAnim.restart()
    }

    signal tabSelected(int index)
    signal closeRequested()
    signal openAlbumRequested(string albumId)
    signal openArtistRequested(string artistId)

    // Flowing Apple Music-style GPU ambient mesh backdrop matching active album art
    Rectangle {
        id: ambientBackdrop
        anchors.fill: parent
        color: Theme.isDark ? "#0D0E12" : "#EEF1F7"

        property real phase: 0.0
        property color meshColor1: Theme.dynamicPrimary
        property color meshColor2: Theme.dynamicSecondary
        property color meshColor3: Theme.dynamicAccent

        Behavior on meshColor1 { enabled: ambientBackdrop.canAnimate; ColorAnimation { duration: 750; easing.type: Easing.InOutQuad } }
        Behavior on meshColor2 { enabled: ambientBackdrop.canAnimate; ColorAnimation { duration: 750; easing.type: Easing.InOutQuad } }
        Behavior on meshColor3 { enabled: ambientBackdrop.canAnimate; ColorAnimation { duration: 750; easing.type: Easing.InOutQuad } }

        readonly property bool windowVisible: !!Window.window
            && Window.window.visible && Window.window.visibility !== Window.Minimized

        readonly property bool canAnimate: root.isOpen && root.visible && windowVisible
            && GraphicsInfo.api !== GraphicsInfo.Software

        Timer {
            interval: root.Window.active ? 50 : 100
            repeat: true
            running: ambientBackdrop.canAnimate
                && Theme.useDynamicCover && playerController.playing && !playerController.buffering
            // Every wave completes a whole number of cycles before phase wraps.
            onTriggered: ambientBackdrop.phase = (ambientBackdrop.phase + interval * 0.0001) % (2 * Math.PI)
        }

        ShaderEffect {
            anchors.fill: parent
            // Soft gradients only need one small, linearly filtered render target.
            visible: GraphicsInfo.api !== GraphicsInfo.Software
            layer.enabled: visible && ambientBackdrop.windowVisible
            layer.textureSize: Qt.size(160, 96)
            layer.smooth: true
            property color color1: ambientBackdrop.meshColor1
            property color color2: ambientBackdrop.meshColor2
            property color color3: ambientBackdrop.meshColor3
            property color baseColor: ambientBackdrop.color
            property real phase: ambientBackdrop.phase
            property real isDark: Theme.isDark ? 1.0 : 0.0

            fragmentShader: "qrc:/qt/qml/YesPlayMusic/shaders/ambient_mesh.frag.qsb"
        }
    }

    // Absorb stray clicks, hover, and wheel events so underlying pages cannot react behind Now Playing
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        onClicked: {}
    }
    WheelHandler {
        onWheel: function(event) { event.accepted = true }
    }

    // Top bar (aligned with top-left window traffic lights; drag empty area to move window)
    Item {
        id: npTopBar
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 56

        WindowDragArea {
            anchors.fill: parent
        }

        IconButton {
            id: collapseButton
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.rightMargin: 20
            width: 36
            height: 36
            radius: 18
            bgColor: Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.08)
            hoverColor: Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.16)
            iconName: "chevron-down"
            iconSize: 18
            onClicked: root.closeRequested()
        }

        SegmentedTabs {
            anchors.right: collapseButton.left
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            tabHeight: 38
            horizontalPadding: 13
            fontSize: 13
            bgColor: "transparent"
            borderColor: "transparent"
            pillColor: Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.18)
            activeTextColor: Theme.textPrimary
            inactiveTextColor: root.secondaryTextColor
            currentIndex: root.activeTab
            items: [
                { label: "歌词" },
                { label: "播放队列 (" + playerController.queueModel.count + ")" },
                { label: "相似推荐" }
            ]
            onActivated: function(idx) { root.tabSelected(idx) }
        }
    }

    // Two-column main body: Left (Cover + Controls), Right (Lyrics / Queue / Similar)
    Row {
        anchors.top: npTopBar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: Math.round(Math.max(32, parent.width * 0.05))
        anchors.rightMargin: Math.round(Math.max(32, parent.width * 0.05))
        anchors.bottomMargin: 32
        spacing: Math.round(Math.max(32, parent.width * 0.05))

        // LEFT COLUMN: Cover + Metadata + Progress + Transport
        Item {
            width: Math.round(Math.min(400, (parent.width - parent.spacing) * 0.44))
            height: parent.height

            Column {
                anchors.centerIn: parent
                width: parent.width
                spacing: 22

                // Elevated Cover Jacket (ambient halo + rounded corners + playing/paused scale)
                Item {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Math.min(340, parent.width, Math.round(root.height * 0.48))
                    height: width

                    // Soft ambient shadow halo behind jacket
                    Rectangle {
                        anchors.centerIn: parent
                        anchors.verticalCenterOffset: parent.height * 0.08
                        width: parent.width * 0.90
                        height: parent.height * 0.90
                        radius: Theme.radiusXl
                        color: Qt.rgba(Theme.dynamicPrimary.r, Theme.dynamicPrimary.g, Theme.dynamicPrimary.b, playerController.playing ? 0.34 : 0.16)
                        scale: playerController.playing ? 1.02 : 0.90

                        Behavior on scale { NumberAnimation { duration: 380; easing.type: Easing.OutCubic } }
                        Behavior on color { ColorAnimation { duration: 700 } }
                    }

                    RoundedImage {
                        anchors.centerIn: parent
                        width: parent.width
                        height: parent.height
                        radius: Theme.radiusXl
                        source: Theme.coverUrl(playerController.currentCoverId, 512)
                        sourceSizeWidth: 512
                        cacheImage: false
                        fallbackIcon: "disc"
                        fallbackIconSize: 86
                        bgColor: Theme.bgCard
                        borderWidth: 1
                        borderColor: Qt.rgba(1, 1, 1, 0.16)
                        scale: playerController.playing ? 1.0 : 0.92

                        Behavior on scale {
                            NumberAnimation { duration: 380; easing.type: Easing.OutCubic }
                        }
                    }
                }

                // Track Title / Artist / Album / Star
                Row {
                    width: Math.min(340, parent.width)
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 12

                    Column {
                        width: parent.width - 42
                        spacing: 4

                        Text {
                            width: parent.width
                            text: playerController.hasTrack ? playerController.currentTitle : "尚未播放"
                            textFormat: Text.PlainText
                            color: Theme.textPrimary
                            font.pixelSize: 22
                            font.weight: Font.Bold
                            elide: Text.ElideRight
                        }

                        Row {
                            width: parent.width
                            spacing: 6

                            Text {
                                width: Math.min(implicitWidth, playerController.currentAlbum.length > 0 ? parent.width * 0.56 : parent.width)
                                text: playerController.currentArtist
                                textFormat: Text.PlainText
                                color: (artLinkMouse.enabled && artLinkMouse.containsMouse) ? Theme.textPrimary : root.secondaryTextColor
                                font.pixelSize: 14
                                font.underline: artLinkMouse.enabled && artLinkMouse.containsMouse
                                elide: Text.ElideRight

                                MouseArea {
                                    id: artLinkMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    enabled: playerController.currentArtistId.length > 0
                                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                    onClicked: root.openArtistRequested(playerController.currentArtistId)
                                }
                            }

                            Text {
                                visible: playerController.currentAlbum.length > 0
                                text: "·"
                                color: root.secondaryTextColor
                                font.pixelSize: 14
                            }

                            Text {
                                visible: playerController.currentAlbum.length > 0
                                width: Math.max(0, parent.width - x)
                                text: playerController.currentAlbum
                                textFormat: Text.PlainText
                                color: (albLinkMouse.enabled && albLinkMouse.containsMouse) ? Theme.textPrimary : root.secondaryTextColor
                                font.pixelSize: 14
                                font.underline: albLinkMouse.enabled && albLinkMouse.containsMouse
                                elide: Text.ElideRight

                                MouseArea {
                                    id: albLinkMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    enabled: playerController.currentAlbumId.length > 0
                                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                    onClicked: root.openAlbumRequested(playerController.currentAlbumId)
                                }
                            }
                        }
                    }

                    IconButton {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 34
                        height: 34
                        radius: 17
                        enabled: playerController.hasTrack
                        disabledOpacity: 1.0
                        bgColor: Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.08)
                        iconName: playerController.currentStarred ? "heart-filled" : "heart"
                        iconSize: 17
                        iconColor: playerController.currentStarred ? Theme.heartColor : Theme.textPrimary
                        onClicked: libraryController.toggleStarSong(playerController.currentTrackId)
                    }
                }

                // Seek bar + times
                Column {
                    width: Math.min(340, parent.width)
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 6

                    Item {
                        id: npSeekBar
                        width: parent.width
                        height: 18

                        readonly property bool draggingSameTrack: npSeekMouse.pressed && npSeekMouse.dragTrackId === playerController.currentTrackId
                        readonly property real frac: draggingSameTrack
                            ? Math.max(0, Math.min(1, npSeekMouse.mouseX / Math.max(1, width)))
                            : playerController.progress

                        Connections {
                            target: playerController
                            function onTrackChanged() { npSeekMouse.dragTrackId = "" }
                        }

                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            height: npSeekMouse.containsMouse || npSeekMouse.pressed ? 6 : 4
                            radius: 3
                            color: Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.16)

                            Behavior on height { NumberAnimation { duration: 100 } }

                            Rectangle {
                                height: parent.height
                                radius: 3
                                width: parent.width * npSeekBar.frac
                                color: Theme.textPrimary
                            }
                        }

                        Rectangle {
                            visible: playerController.hasTrack && (npSeekMouse.containsMouse || npSeekMouse.pressed)
                            x: Math.max(0, Math.min(parent.width - width, parent.width * parent.frac - width / 2))
                            anchors.verticalCenter: parent.verticalCenter
                            width: 13
                            height: 13
                            radius: 7
                            color: "#FFFFFF"
                        }

                        MouseArea {
                            id: npSeekMouse
                            property string dragTrackId: ""
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: playerController.hasTrack
                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onPressed: dragTrackId = playerController.currentTrackId
                            onReleased: function(mouse) {
                                if (dragTrackId.length > 0 && dragTrackId === playerController.currentTrackId) {
                                    playerController.seekFraction(Math.max(0, Math.min(1, mouse.x / Math.max(1, width))))
                                }
                                dragTrackId = ""
                            }
                            onCanceled: dragTrackId = ""
                        }
                    }

                    Item {
                        width: parent.width
                        height: Math.max(elapsedTime.implicitHeight, audioQuality.implicitHeight)

                        Text {
                            id: elapsedTime
                            text: npSeekBar.draggingSameTrack
                                ? Theme.formatDurationMs(npSeekBar.frac * playerController.durationMs)
                                : playerController.positionText
                            color: root.secondaryTextColor
                            font.pixelSize: 12
                            font.family: "monospace"
                        }

                        Text {
                            id: audioQuality
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: Math.max(0, parent.width - 2 * (Math.max(elapsedTime.implicitWidth, remainingTime.implicitWidth) + 8))
                            horizontalAlignment: Text.AlignHCenter
                            text: playerController.currentAudioBadge
                            textFormat: Text.PlainText
                            color: root.secondaryTextColor
                            font.pixelSize: 11
                            font.weight: Font.Medium
                            elide: Text.ElideRight
                        }

                        Text {
                            id: remainingTime
                            anchors.right: parent.right
                            text: npSeekBar.draggingSameTrack
                                ? ("-" + Theme.formatDurationMs(Math.max(0, (1.0 - npSeekBar.frac) * playerController.durationMs)))
                                : playerController.remainingText
                            color: root.secondaryTextColor
                            font.pixelSize: 12
                            font.family: "monospace"
                            horizontalAlignment: Text.AlignRight
                            width: parent.width / 2
                        }
                    }
                }

                // Transport buttons
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 20

                    IconButton {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 36
                        height: 36
                        radius: 18
                        iconName: "shuffle"
                        iconSize: 17
                        iconColor: playerController.shuffle ? Theme.accent : root.secondaryTextColor
                        onClicked: playerController.toggleShuffle()
                    }

                    IconButton {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 44
                        height: 44
                        radius: 22
                        hoverColor: Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.12)
                        iconName: "skip-back"
                        iconSize: 24
                        onClicked: playerController.previous()
                    }

                    IconButton {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 58
                        height: 58
                        radius: 29
                        bgColor: Theme.textPrimary
                        pressedScale: 0.94
                        scaleDuration: 100
                        iconName: playerController.playing ? "pause" : "play"
                        iconSize: 24
                        iconColor: Theme.bgBase
                        iconXOffset: playerController.playing ? 0 : 2
                        onClicked: playerController.togglePlayPause()
                    }

                    IconButton {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 44
                        height: 44
                        radius: 22
                        hoverColor: Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.12)
                        iconName: "skip-forward"
                        iconSize: 24
                        onClicked: playerController.next()
                    }

                    IconButton {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 36
                        height: 36
                        radius: 18
                        iconName: playerController.repeatMode === 2 ? "repeat-1" : "repeat"
                        iconSize: 17
                        iconColor: playerController.repeatMode === 0 ? root.secondaryTextColor : Theme.accent
                        onClicked: playerController.cycleRepeat()
                    }
                }
            }
        }

        // RIGHT COLUMN: Lyrics / Queue / Similar
        Item {
            width: Math.round(Math.max(260, parent.width - Math.round(Math.min(400, (parent.width - parent.spacing) * 0.44)) - parent.spacing))
            height: parent.height

            ParallelAnimation {
                id: npTabAnim
                NumberAnimation { target: npTabBody; property: "opacity"; from: 0.0; to: 1.0; duration: 190; easing.type: Easing.OutCubic }
                NumberAnimation { target: npTabBody; property: "x"; from: root.tabSlideDir * 22; to: 0; duration: 240; easing.type: Easing.OutQuint }
            }

            Item {
                id: npTabBody
                anchors.top: parent.top
                anchors.topMargin: 9
                width: parent.width
                anchors.bottom: parent.bottom

                // Release the lyrics layer and delegates while browsing other tabs.
                Loader {
                    anchors.fill: parent
                    active: root.activeTab === 0
                    sourceComponent: AppleLyricsView {
                        isOpen: root.isOpen
                    }
                }

            // TAB 1: Play Queue (lazy-mounted)
            Loader {
                anchors.fill: parent
                active: root.activeTab === 1
                visible: active
                sourceComponent: ListView {
                    id: queueList
                    anchors.fill: parent
                    clip: true
                    spacing: 4
                    boundsBehavior: Flickable.StopAtBounds
                    maximumFlickVelocity: 6500
                    flickDeceleration: 2400
                    cacheBuffer: 280
                    model: playerController.queueModel

                    FastWheelScroll { target: queueList }
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 5 }

                    delegate: TrackRow {
                        id: qRow
                        width: queueList.width - 6
                        showAlbum: false

                        onPlayRequested: playerController.jumpToQueueIndex(qRow.index)
                        onStarRequested: libraryController.toggleStarSong(qRow.trackId)
                        onAlbumClicked: if (qRow.albumId) root.openAlbumRequested(qRow.albumId)
                        onArtistClicked: if (qRow.artistId) root.openArtistRequested(qRow.artistId)
                    }

                    footer: Item {
                        width: parent ? parent.width : 200
                        height: playerController.queueModel.count === 0 ? 80 : 12

                        Text {
                            visible: playerController.queueModel.count === 0
                            anchors.centerIn: parent
                            text: "当前播放队列为空"
                            color: root.secondaryTextColor
                            font.pixelSize: 13
                        }
                    }
                }
            }

            // TAB 2: Similar Recommendations (lazy-mounted)
            Loader {
                anchors.fill: parent
                active: root.activeTab === 2
                visible: active
                sourceComponent: ListView {
                    id: similarList
                    anchors.fill: parent
                    clip: true
                    spacing: 4
                    boundsBehavior: Flickable.StopAtBounds
                    maximumFlickVelocity: 6500
                    flickDeceleration: 2400
                    cacheBuffer: 280
                    model: playerController.similarSongsModel

                    FastWheelScroll { target: similarList }
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 5 }

                    delegate: TrackRow {
                        id: simRow
                        width: similarList.width - 6
                        showAlbum: false

                        onPlayRequested: playerController.playFromModel(playerController.similarSongsModel, simRow.index)
                        onStarRequested: libraryController.toggleStarSong(simRow.trackId)
                        onAlbumClicked: if (simRow.albumId) root.openAlbumRequested(simRow.albumId)
                        onArtistClicked: if (simRow.artistId) root.openArtistRequested(simRow.artistId)
                    }

                    footer: Item {
                        width: parent ? parent.width : 200
                        height: playerController.similarSongsModel.count === 0 ? 80 : 12

                        Text {
                            visible: playerController.similarSongsModel.count === 0
                            anchors.centerIn: parent
                            text: "暂无相似歌曲推荐"
                            color: root.secondaryTextColor
                            font.pixelSize: 13
                        }
                    }
                }
            }
            }
        }
    }
}
