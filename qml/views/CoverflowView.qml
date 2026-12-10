import QtQuick
import QtQuick.Controls
import YesPlayMusic

Item {
    id: root

    property bool isActiveView: false
    // 0 = Albums, 1 = Playlists
    property int sourceMode: 0

    signal openAlbumRequested(string albumId)
    signal openPlaylistRequested(string playlistId)

    property int modelEpoch: 0
    property real wheelAccum: 0

    readonly property var activeModel: sourceMode === 0
        ? libraryController.libraryAlbums
        : libraryController.playlists

    Connections {
        target: root.activeModel
        function onModelReset() { root.modelEpoch += 1 }
        function onRowsInserted() { root.modelEpoch += 1 }
        function onRowsRemoved() { root.modelEpoch += 1 }
        function onDataChanged() { root.modelEpoch += 1 }
    }

    onIsActiveViewChanged: {
        if (isActiveView)
            coverFlow.forceActiveFocus()
    }
    Component.onCompleted: {
        if (isActiveView)
            coverFlow.forceActiveFocus()
    }

    // Ambient backdrop responding to centered cover or theme
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.0; color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, Theme.isDark ? 0.14 : 0.08) }
            GradientStop { position: 0.55; color: Theme.bgBase }
            GradientStop { position: 1.0; color: Theme.bgBase }
        }
    }

    // Header + Source Switcher
    Row {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 28
        spacing: 12
        z: 10

        Column {
            spacing: 4
            width: Math.max(0, parent.width - sourceSwitch.width - 12 - (genreClearPill.visible ? genreClearPill.width + 12 : 0))

            Text {
                width: parent.width
                text: "3D Coverflow 唱片墙"
                color: Theme.textPrimary
                font.pixelSize: 26
                font.weight: Font.Bold
                elide: Text.ElideRight
            }

            Text {
                width: parent.width
                text: (root.sourceMode === 0 && libraryController.activeGenre.length > 0)
                    ? ("当前筛选曲风: " + libraryController.activeGenre)
                    : "使用鼠标滚轮、拖拽或左右方向键翻阅唱片 · 回车立即播放"
                textFormat: Text.PlainText
                color: Theme.textSecondary
                font.pixelSize: 13
                elide: Text.ElideRight
            }
        }

        Rectangle {
            id: genreClearPill
            visible: root.sourceMode === 0 && libraryController.activeGenre.length > 0
            anchors.verticalCenter: parent.verticalCenter
            height: 32
            width: Math.min(220, genreClearRow.implicitWidth + 18)
            radius: 16
            color: genreClearHover.containsMouse
                ? Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.24)
                : Theme.accentBg
            border.width: 1
            border.color: Theme.accentBorder

            Row {
                id: genreClearRow
                anchors.centerIn: parent
                spacing: 6

                Text {
                    width: Math.min(implicitWidth, 176)
                    text: libraryController.activeGenre
                    textFormat: Text.PlainText
                    color: Theme.accent
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }

                Icon {
                    name: "x"
                    size: 12
                    color: Theme.accent
                    anchors.verticalCenter: parent.verticalCenter
                }
            }

            MouseArea {
                id: genreClearHover
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: libraryController.filterAlbumsByGenre("")
            }
        }

        SegmentedTabs {
            id: sourceSwitch
            anchors.verticalCenter: parent.verticalCenter
            tabHeight: 36
            horizontalPadding: 20
            fontSize: 12
            currentIndex: root.sourceMode
            items: [
                { label: "专辑" },
                { label: "歌单" }
            ]
            onActivated: function(idx) {
                root.sourceMode = idx
                if (idx === 0)
                    libraryController.ensureLibraryAlbumsLoaded()
                else
                    libraryController.ensurePlaylistsLoaded()
            }
        }
    }

    // 3D PathView Coverflow
    PathView {
        id: coverFlow
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.verticalCenterOffset: -18
        height: 400
        model: root.activeModel
        visible: count > 0
        interactive: count > 1
        pathItemCount: 7
        preferredHighlightBegin: 0.5
        preferredHighlightEnd: 0.5
        highlightRangeMode: PathView.StrictlyEnforceRange
        highlightMoveDuration: 360
        dragMargin: width
        focus: root.isActiveView

        onCurrentIndexChanged: {
            if (root.sourceMode === 0
                && count > 0
                && currentIndex >= count - 8
                && libraryController.hasMoreAlbums
                && !libraryController.loadingMoreAlbums
                && libraryController.albumsError.length === 0) {
                libraryController.loadMoreAlbums()
            }
        }

        Keys.onLeftPressed: if (count > 1) decrementCurrentIndex()
        Keys.onRightPressed: if (count > 1) incrementCurrentIndex()
        Keys.onReturnPressed: playCurrentCover()
        Keys.onEnterPressed: playCurrentCover()

        path: Path {
            startX: 0
            startY: coverFlow.height / 2

            PathAttribute { name: "coverScale"; value: 0.62 }
            PathAttribute { name: "coverAngle"; value: 52 }
            PathAttribute { name: "coverZ"; value: 1 }
            PathAttribute { name: "coverOpacity"; value: 0.45 }

            PathLine {
                x: coverFlow.width * 0.30
                y: coverFlow.height / 2
            }
            PathAttribute { name: "coverScale"; value: 0.80 }
            PathAttribute { name: "coverAngle"; value: 36 }
            PathAttribute { name: "coverZ"; value: 25 }
            PathAttribute { name: "coverOpacity"; value: 0.78 }

            PathLine {
                x: coverFlow.width * 0.50
                y: coverFlow.height / 2
            }
            PathAttribute { name: "coverScale"; value: 1.0 }
            PathAttribute { name: "coverAngle"; value: 0 }
            PathAttribute { name: "coverZ"; value: 100 }
            PathAttribute { name: "coverOpacity"; value: 1.0 }

            PathLine {
                x: coverFlow.width * 0.70
                y: coverFlow.height / 2
            }
            PathAttribute { name: "coverScale"; value: 0.80 }
            PathAttribute { name: "coverAngle"; value: -36 }
            PathAttribute { name: "coverZ"; value: 25 }
            PathAttribute { name: "coverOpacity"; value: 0.78 }

            PathLine {
                x: coverFlow.width
                y: coverFlow.height / 2
            }
            PathAttribute { name: "coverScale"; value: 0.62 }
            PathAttribute { name: "coverAngle"; value: -52 }
            PathAttribute { name: "coverZ"; value: 1 }
            PathAttribute { name: "coverOpacity"; value: 0.45 }
        }

        delegate: Item {
            id: coverDelegate
            required property int index
            required property string name
            required property string coverArtId

            readonly property real cardScale: PathView.coverScale !== undefined ? PathView.coverScale : 1.0
            readonly property real cardAngle: PathView.coverAngle !== undefined ? PathView.coverAngle : 0.0
            readonly property real cardOpacity: PathView.coverOpacity !== undefined ? PathView.coverOpacity : 1.0
            readonly property bool isCenter: PathView.isCurrentItem

            width: 280
            height: 340
            scale: cardScale
            z: PathView.coverZ !== undefined ? PathView.coverZ : 1
            opacity: cardOpacity

            transform: Rotation {
                origin.x: width / 2
                origin.y: height / 2
                axis { x: 0; y: 1; z: 0 }
                angle: cardAngle
            }

            Column {
                anchors.centerIn: parent
                spacing: 0

                RoundedImage {
                    id: mainCover
                    width: 266
                    height: 266
                    radius: Theme.radiusLg
                    source: coverArtId.length > 0
                        ? ("image://cover/" + encodeURIComponent(coverArtId) + "?size=512")
                        : ""
                    sourceSizeWidth: 512
                    cacheImage: false
                    fallbackIcon: "disc"
                    fallbackIconSize: 64
                    bgColor: Theme.bgCard
                    borderWidth: isCenter ? 2 : 1
                    borderColor: isCenter ? Theme.accent : Theme.borderSubtle
                }

                // Soft Rounded Floor Reflection Strip reusing the bottom rim of mainCover
                Item {
                    width: 266
                    height: 46
                    clip: true

                    ShaderEffectSource {
                        id: reflectionSource
                        width: 266
                        height: 46
                        live: reflectionRefreshTimer.running
                        hideSource: false
                        sourceItem: mainCover
                        sourceRect: Qt.rect(0, mainCover.height - 46, mainCover.width, 46)
                        opacity: isCenter ? 0.24 : 0.10
                        transform: Scale { yScale: -1; origin.y: 23 }

                        Timer {
                            id: reflectionRefreshTimer
                            interval: 220
                            running: true
                            repeat: false
                            onTriggered: reflectionSource.scheduleUpdate()
                        }

                        Connections {
                            target: mainCover
                            function onStatusChanged() { reflectionRefreshTimer.restart() }
                            function onSourceChanged() { reflectionRefreshTimer.restart() }
                        }
                        Connections {
                            target: coverDelegate
                            function onIsCenterChanged() { reflectionRefreshTimer.restart() }
                        }
                        Connections {
                            target: Theme
                            function onIsDarkChanged() { reflectionRefreshTimer.restart() }
                            function onAccentChanged() { reflectionRefreshTimer.restart() }
                        }
                    }

                    Rectangle {
                        anchors.fill: parent
                        gradient: Gradient {
                            GradientStop { position: 0.0; color: Qt.rgba(Theme.bgBase.r, Theme.bgBase.g, Theme.bgBase.b, 0.25) }
                            GradientStop { position: 1.0; color: Theme.bgBase }
                        }
                    }
                }
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    if (!isCenter)
                        coverFlow.currentIndex = index
                    else
                        root.openCurrentDetail()
                }
            }
        }
    }

    // Wheel scroll handler over Coverflow
    MouseArea {
        anchors.fill: coverFlow
        enabled: coverFlow.visible && coverFlow.count > 1
        acceptedButtons: Qt.NoButton
        onWheel: function(wheel) {
            const delta = wheel.angleDelta.y !== 0 ? wheel.angleDelta.y : wheel.angleDelta.x
            if (delta === 0) {
                wheel.accepted = false
                return
            }
            root.wheelAccum += delta
            if (Math.abs(root.wheelAccum) < 120)
                return
            if (root.wheelAccum > 0)
                coverFlow.decrementCurrentIndex()
            else
                coverFlow.incrementCurrentIndex()
            root.wheelAccum = 0
        }
    }

    // Empty / Loading / Error fallback when activeModel has no items
    Column {
        anchors.centerIn: parent
        width: Math.min(420, parent.width - 80)
        spacing: 14
        visible: coverFlow.count === 0

        readonly property bool isLoading: root.sourceMode === 0
            ? libraryController.loadingMoreAlbums
            : libraryController.playlistsLoading
        readonly property string errorText: root.sourceMode === 0
            ? libraryController.albumsError
            : libraryController.playlistsError

        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: parent.isLoading
                ? (root.sourceMode === 0 ? "正在加载专辑..." : "正在加载歌单...")
                : (parent.errorText.length > 0
                    ? parent.errorText
                    : (root.sourceMode === 0
                        ? (libraryController.activeGenre.length > 0 ? "该曲风下暂无专辑" : "曲库暂无专辑")
                        : "暂无 Navidrome 歌单"))
            color: (!parent.isLoading && parent.errorText.length > 0) ? Theme.dangerColor : Theme.textSecondary
            font.pixelSize: 14
        }

        Rectangle {
            visible: !parent.isLoading && parent.errorText.length > 0
            anchors.horizontalCenter: parent.horizontalCenter
            width: 128
            height: 36
            radius: 18
            color: cfRetryHover.containsMouse ? Theme.bgCardHover : Theme.bgElevated
            border.width: 1
            border.color: Theme.dangerColor

            Text {
                anchors.centerIn: parent
                text: "重新加载"
                color: Theme.dangerColor
                font.pixelSize: 13
                font.weight: Font.DemiBold
            }

            MouseArea {
                id: cfRetryHover
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    if (root.sourceMode === 0)
                        libraryController.ensureLibraryAlbumsLoaded()
                    else
                        libraryController.ensurePlaylistsLoaded()
                }
            }
        }
    }

    // Centered Metadata & Action Controls at bottom
    Column {
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 34
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.min(540, parent.width - 80)
        spacing: 12
        visible: coverFlow.count > 0

        readonly property var currentEntry: (root.modelEpoch >= 0 && root.activeModel && root.activeModel.count > 0)
            ? root.activeModel.get(coverFlow.currentIndex)
            : null

        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: (parent.currentEntry && parent.currentEntry.name) ? parent.currentEntry.name : ""
            textFormat: Text.PlainText
            color: Theme.textPrimary
            font.pixelSize: 21
            font.weight: Font.Bold
            elide: Text.ElideRight
        }

        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: {
                const e = parent.currentEntry
                if (!e || !e.name) return ""
                if (root.sourceMode === 0)
                    return (e.artist || "") + (e.year > 0 ? (" · " + e.year) : "")
                return (e.songCount || 0) + " 首曲目"
            }
            textFormat: Text.PlainText
            color: Theme.textSecondary
            font.pixelSize: 14
            elide: Text.ElideRight
        }

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 12

            Rectangle {
                height: 38
                width: 118
                radius: 19
                color: cfPlayHover.containsMouse ? Theme.accentSoft : Theme.accent

                Row {
                    anchors.centerIn: parent
                    spacing: 6
                    Icon { name: "play"; size: 14; color: "#FFFFFF"; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: "立即播放"; color: "#FFFFFF"; font.pixelSize: 13; font.weight: Font.DemiBold }
                }

                MouseArea {
                    id: cfPlayHover
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.playCurrentCover()
                }
            }

            Rectangle {
                height: 38
                width: 112
                radius: 19
                color: cfDetailHover.containsMouse ? Theme.bgCardHover : Theme.bgElevated
                border.width: 1
                border.color: Theme.borderSubtle

                Text {
                    anchors.centerIn: parent
                    text: "查看详情"
                    color: Theme.textPrimary
                    font.pixelSize: 13
                    font.weight: Font.Medium
                }

                MouseArea {
                    id: cfDetailHover
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.openCurrentDetail()
                }
            }
        }
    }

    function playCurrentCover() {
        if (!activeModel || coverFlow.count <= 0) return
        const entry = activeModel.get(coverFlow.currentIndex)
        if (!entry) return
        if (sourceMode === 0 && entry.albumId)
            playerController.playAlbum(entry.albumId)
        else if (sourceMode !== 0 && entry.playlistId)
            playerController.playPlaylist(entry.playlistId)
    }

    function openCurrentDetail() {
        if (!activeModel || coverFlow.count <= 0) return
        const entry = activeModel.get(coverFlow.currentIndex)
        if (!entry) return
        if (sourceMode === 0 && entry.albumId)
            root.openAlbumRequested(entry.albumId)
        else if (sourceMode !== 0 && entry.playlistId)
            root.openPlaylistRequested(entry.playlistId)
    }
}
