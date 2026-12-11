import QtQuick
import QtQuick.Controls
import QtQuick.Window
import YesPlayMusic

Item {
    id: root

    // 0 = Lyrics, 1 = Play Queue, 2 = Similar Tracks
    property bool isOpen: false
    property int activeTab: 0
    property int lastTab: 0
    property int tabSlideDir: 1

    onActiveTabChanged: {
        tabSlideDir = activeTab >= lastTab ? 1 : -1
        lastTab = activeTab
        npTabAnim.restart()
    }

    signal tabSelected(int index)
    signal closeRequested()
    signal pullOffsetChanged(real offsetY)
    signal pullFinished(bool dismiss)
    signal openAlbumRequested(string albumId)
    signal openArtistRequested(string artistId)

    function formatPreviewMs(ms) {
        const totalSec = Math.max(0, Math.floor(ms / 1000))
        const h = Math.floor(totalSec / 3600)
        const m = Math.floor((totalSec % 3600) / 60)
        const s = totalSec % 60
        const ss = (s < 10 ? "0" : "") + s
        if (h > 0)
            return h + ":" + (m < 10 ? "0" : "") + m + ":" + ss
        return m + ":" + ss
    }

    // Flowing Apple Music-style GPU ambient mesh backdrop matching active album art
    Rectangle {
        id: ambientBackdrop
        anchors.fill: parent
        color: Theme.isDark ? "#0D0E12" : "#EEF1F7"

        property real meshTime: 0.0
        property color meshColor1: Theme.dynamicPrimary
        property color meshColor2: Theme.dynamicSecondary
        property color meshColor3: Theme.dynamicAccent

        Behavior on meshColor1 { ColorAnimation { duration: 750; easing.type: Easing.InOutQuad } }
        Behavior on meshColor2 { ColorAnimation { duration: 750; easing.type: Easing.InOutQuad } }
        Behavior on meshColor3 { ColorAnimation { duration: 750; easing.type: Easing.InOutQuad } }

        readonly property bool windowActive: !!Window.window
            && Window.window.visible
            && Window.window.visibility !== Window.Minimized

        Timer {
            interval: 42
            repeat: true
            running: root.isOpen && root.visible && ambientBackdrop.windowActive && playerController.playing
            onTriggered: ambientBackdrop.meshTime = (ambientBackdrop.meshTime + 0.042) % 6283.185
        }

        ShaderEffect {
            anchors.fill: parent
            // Keep the downsampled 256x144 layer attached during the slide-out animation.
            layer.enabled: root.visible && ambientBackdrop.windowActive
            layer.textureSize: Qt.size(256, 144)
            layer.smooth: true
            property color color1: ambientBackdrop.meshColor1
            property color color2: ambientBackdrop.meshColor2
            property color color3: ambientBackdrop.meshColor3
            property color baseColor: ambientBackdrop.color
            property real time: ambientBackdrop.meshTime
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

        MouseArea {
            anchors.fill: parent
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

        Row {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: 94
            spacing: 10

            Rectangle {
                height: 24
                width: qualityTxt.implicitWidth + 16
                radius: 12
                visible: playerController.currentAudioBadge.length > 0
                color: Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.10)

                Text {
                    id: qualityTxt
                    anchors.centerIn: parent
                    text: playerController.currentAudioBadge
                    textFormat: Text.PlainText
                    color: Theme.textPrimary
                    font.pixelSize: 11
                    font.weight: Font.Bold
                }
            }
        }

        // Interactive center drag pill (click or pull downward to slide Now Playing closed)
        Item {
            anchors.centerIn: parent
            width: 140
            height: 34

            Rectangle {
                anchors.centerIn: parent
                width: sheetDragArea.containsMouse || sheetDragArea.pressed ? 56 : 48
                height: 5
                radius: 3
                color: Qt.rgba(
                    Theme.textPrimary.r,
                    Theme.textPrimary.g,
                    Theme.textPrimary.b,
                    sheetDragArea.containsMouse || sheetDragArea.pressed ? 0.40 : 0.22)

                Behavior on width { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                Behavior on color { ColorAnimation { duration: 140 } }
            }

            MouseArea {
                id: sheetDragArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                property real pressSceneY: 0
                property real lastOffset: 0
                property bool moved: false

                onPressed: function(mouse) {
                    pressSceneY = mapToItem(null, mouse.x, mouse.y).y
                    lastOffset = 0
                    moved = false
                }
                onPositionChanged: function(mouse) {
                    if (!pressed)
                        return
                    const curSceneY = mapToItem(null, mouse.x, mouse.y).y
                    const dy = Math.max(0, curSceneY - pressSceneY)
                    if (dy > 3)
                        moved = true
                    if (!moved)
                        return
                    lastOffset = dy
                    root.pullOffsetChanged(dy)
                }
                onReleased: {
                    if (!moved)
                        root.pullFinished(true)
                    else
                        root.pullFinished(lastOffset > Math.min(140, root.height * 0.18))
                }
                onCanceled: root.pullFinished(false)
            }
        }

        // Collapse button
        Rectangle {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.rightMargin: 20
            width: 36
            height: 36
            radius: 18
            color: closeHover.containsMouse
                ? Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.16)
                : Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.08)

            Icon {
                anchors.centerIn: parent
                name: "chevron-down"
                size: 18
                color: Theme.textPrimary
            }

            MouseArea {
                id: closeHover
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.closeRequested()
            }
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
                    width: Math.min(340, parent.width)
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
                        source: playerController.currentCoverId.length > 0
                            ? ("image://cover/" + encodeURIComponent(playerController.currentCoverId) + "?size=512")
                            : ""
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
                                color: (artLinkMouse.enabled && artLinkMouse.containsMouse) ? Theme.textPrimary : Theme.textSecondary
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
                                color: Theme.textMuted
                                font.pixelSize: 14
                            }

                            Text {
                                visible: playerController.currentAlbum.length > 0
                                width: Math.max(0, parent.width - x)
                                text: playerController.currentAlbum
                                textFormat: Text.PlainText
                                color: (albLinkMouse.enabled && albLinkMouse.containsMouse) ? Theme.textPrimary : Theme.textSecondary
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

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 34
                        height: 34
                        radius: 17
                        color: Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.08)

                        Icon {
                            anchors.centerIn: parent
                            name: playerController.currentStarred ? "heart-filled" : "heart"
                            size: 17
                            color: playerController.currentStarred ? Theme.heartColor : Theme.textPrimary
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            enabled: playerController.hasTrack
                            onClicked: libraryController.toggleStarSong(playerController.currentTrackId)
                        }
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

                    Row {
                        width: parent.width

                        Text {
                            text: npSeekBar.draggingSameTrack
                                ? root.formatPreviewMs(npSeekBar.frac * playerController.durationMs)
                                : playerController.positionText
                            color: Theme.textMuted
                            font.pixelSize: 12
                            font.family: "monospace"
                            width: parent.width / 2
                        }

                        Text {
                            text: npSeekBar.draggingSameTrack
                                ? ("-" + root.formatPreviewMs(Math.max(0, (1.0 - npSeekBar.frac) * playerController.durationMs)))
                                : playerController.remainingText
                            color: Theme.textMuted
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

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 36
                        height: 36
                        radius: 18
                        color: "transparent"

                        Icon {
                            anchors.centerIn: parent
                            name: "shuffle"
                            size: 17
                            color: playerController.shuffle ? Theme.accent : Theme.textSecondary
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: playerController.toggleShuffle()
                        }
                    }

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 44
                        height: 44
                        radius: 22
                        color: npPrevHover.containsMouse
                            ? Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.12)
                            : "transparent"

                        Icon {
                            anchors.centerIn: parent
                            name: "skip-back"
                            size: 24
                            color: Theme.textPrimary
                        }

                        MouseArea {
                            id: npPrevHover
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: playerController.previous()
                        }
                    }

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 58
                        height: 58
                        radius: 29
                        color: Theme.textPrimary
                        scale: npPlayHover.pressed ? 0.94 : 1.0
                        Behavior on scale { NumberAnimation { duration: 100 } }

                        Icon {
                            anchors.centerIn: parent
                            anchors.horizontalCenterOffset: playerController.playing ? 0 : 2
                            name: playerController.playing ? "pause" : "play"
                            size: 24
                            color: Theme.bgBase
                        }

                        MouseArea {
                            id: npPlayHover
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: playerController.togglePlayPause()
                        }
                    }

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 44
                        height: 44
                        radius: 22
                        color: npNextHover.containsMouse
                            ? Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.12)
                            : "transparent"

                        Icon {
                            anchors.centerIn: parent
                            name: "skip-forward"
                            size: 24
                            color: Theme.textPrimary
                        }

                        MouseArea {
                            id: npNextHover
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: playerController.next()
                        }
                    }

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 36
                        height: 36
                        radius: 18
                        color: "transparent"

                        Icon {
                            anchors.centerIn: parent
                            name: playerController.repeatMode === 2 ? "repeat-1" : "repeat"
                            size: 17
                            color: playerController.repeatMode === 0 ? Theme.textSecondary : Theme.accent
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: playerController.cycleRepeat()
                        }
                    }
                }
            }
        }

        // RIGHT COLUMN: Segmented Switcher + Lyrics / Queue / Similar
        Item {
            width: Math.round(Math.max(260, parent.width - Math.round(Math.min(400, (parent.width - parent.spacing) * 0.44)) - parent.spacing))
            height: parent.height

            // Segmented Tabs Header (smooth sliding indicator pill)
            SegmentedTabs {
                id: rightTabs
                anchors.top: parent.top
                anchors.left: parent.left
                tabHeight: 38
                horizontalPadding: 16
                fontSize: 13
                bgColor: Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.08)
                borderColor: Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.12)
                pillColor: Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.18)
                activeTextColor: Theme.textPrimary
                inactiveTextColor: Theme.textSecondary
                currentIndex: root.activeTab
                items: [
                    { label: "歌词" },
                    { label: "播放队列 (" + playerController.queueModel.count + ")" },
                    { label: "相似推荐" }
                ]
                onActivated: function(idx) { root.tabSelected(idx) }
            }

            ParallelAnimation {
                id: npTabAnim
                NumberAnimation { target: npTabBody; property: "opacity"; from: 0.0; to: 1.0; duration: 190; easing.type: Easing.OutCubic }
                NumberAnimation { target: npTabBody; property: "x"; from: root.tabSlideDir * 22; to: 0; duration: 240; easing.type: Easing.OutQuint }
            }

            Item {
                id: npTabBody
                anchors.top: rightTabs.bottom
                anchors.topMargin: 18
                width: parent.width
                anchors.bottom: parent.bottom

                // TAB 0: Apple Music 160Hz Lyrics
                AppleLyricsView {
                    anchors.fill: parent
                    visible: root.activeTab === 0
                    isOpen: root.isOpen
                    isTabActive: root.activeTab === 0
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

                    delegate: Item {
                        id: qItem
                        required property int index
                        required property string trackId
                        required property string title
                        required property string artist
                        required property string artistId
                        required property string album
                        required property string albumId
                        required property string coverArtId
                        required property string durationText
                        required property string audioBadge
                        required property bool starred

                        width: queueList.width - 6
                        height: 56

                        TrackRow {
                            anchors.fill: parent
                            rowIndex: qItem.index
                            trackId: qItem.trackId
                            title: qItem.title
                            artist: qItem.artist
                            artistId: qItem.artistId
                            album: qItem.album
                            albumId: qItem.albumId
                            coverArtId: qItem.coverArtId
                            durationText: qItem.durationText
                            audioBadge: qItem.audioBadge
                            starred: qItem.starred
                            showAlbum: false

                            onPlayRequested: playerController.jumpToQueueIndex(qItem.index)
                            onStarRequested: libraryController.toggleStarSong(qItem.trackId)
                            onAlbumClicked: if (qItem.albumId) root.openAlbumRequested(qItem.albumId)
                            onArtistClicked: if (qItem.artistId) root.openArtistRequested(qItem.artistId)
                        }
                    }

                    footer: Item {
                        width: parent ? parent.width : 200
                        height: playerController.queueModel.count === 0 ? 80 : 12

                        Text {
                            visible: playerController.queueModel.count === 0
                            anchors.centerIn: parent
                            text: "当前播放队列为空"
                            color: Theme.textSecondary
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

                    delegate: Item {
                        id: simItem
                        required property int index
                        required property string trackId
                        required property string title
                        required property string artist
                        required property string artistId
                        required property string album
                        required property string albumId
                        required property string coverArtId
                        required property string durationText
                        required property string audioBadge
                        required property bool starred

                        width: similarList.width - 6
                        height: 56

                        TrackRow {
                            anchors.fill: parent
                            rowIndex: simItem.index
                            trackId: simItem.trackId
                            title: simItem.title
                            artist: simItem.artist
                            artistId: simItem.artistId
                            album: simItem.album
                            albumId: simItem.albumId
                            coverArtId: simItem.coverArtId
                            durationText: simItem.durationText
                            audioBadge: simItem.audioBadge
                            starred: simItem.starred
                            showAlbum: false

                            onPlayRequested: playerController.playFromModel(playerController.similarSongsModel, simItem.index)
                            onStarRequested: libraryController.toggleStarSong(simItem.trackId)
                            onAlbumClicked: if (simItem.albumId) root.openAlbumRequested(simItem.albumId)
                            onArtistClicked: if (simItem.artistId) root.openArtistRequested(simItem.artistId)
                        }
                    }

                    footer: Item {
                        width: parent ? parent.width : 200
                        height: playerController.similarSongsModel.count === 0 ? 80 : 12

                        Text {
                            visible: playerController.similarSongsModel.count === 0
                            anchors.centerIn: parent
                            text: "暂无相似歌曲推荐"
                            color: Theme.textSecondary
                            font.pixelSize: 13
                        }
                    }
                }
            }
            }
        }
    }
}
