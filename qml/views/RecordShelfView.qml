import QtQuick
import QtQuick.Controls
import QtQuick.Window
import YesPlayMusic

Item {
    id: root

    // When favoritesMode is true, this page presents Starred Albums / Starred Songs / Starred Artists.
    property bool favoritesMode: false
    // Library tabs: 0=Albums, 1=Songs, 2=Artists, 3=Playlists
    property int activeTab: 0
    property int lastTab: 0
    property int tabSlideDir: 1
    // Album display mode: 0=3D Vinyl Shelf, 1=Cover Grid
    property int albumDisplayMode: 0
    property int modelEpoch: 0
    property int resetEpoch: 0
    readonly property int effectiveTab: favoritesMode ? Math.max(0, Math.min(activeTab, 2)) : activeTab

    signal tabSelected(int index)
    signal displayModeSelected(int mode)
    signal openAlbumRequested(string albumId)
    signal openArtistRequested(string artistId)
    signal openPlaylistRequested(string playlistId)

    Connections {
        target: root.activeAlbumModel
        function onModelReset() {
            ++root.modelEpoch
            ++root.resetEpoch
        }
        function onRowsInserted() { ++root.modelEpoch }
        function onRowsRemoved() { ++root.modelEpoch }
        function onDataChanged(_topLeft, _bottomRight, roles) {
            // AlbumListModel::StarredRole is Qt::UserRole + 11 (267); the 3D shelf does not render star badges.
            if (!roles || roles.length === 0 || roles.length > 1 || roles[0] !== 267)
                ++root.modelEpoch
        }
    }

    onActiveTabChanged: {
        tabSlideDir = activeTab >= lastTab ? 1 : -1
        lastTab = activeTab
        tabStageAnim.restart()

        if (favoritesMode)
            return
        if (activeTab === 0)
            libraryController.ensureLibraryAlbumsLoaded()
        else if (activeTab === 1)
            libraryController.ensureAllSongsLoaded()
        else if (activeTab === 2)
            libraryController.ensureArtistsLoaded()
        else if (activeTab === 3)
            libraryController.ensurePlaylistsLoaded()
    }

    onAlbumDisplayModeChanged: albumModeAnim.restart()

    readonly property var sortOptions: [
        { key: "newest", label: "最新入库" },
        { key: "frequent", label: "最多播放" },
        { key: "recent", label: "最近播放" },
        { key: "alphabeticalByName", label: "按专辑名" },
        { key: "alphabeticalByArtist", label: "按艺术家" },
        { key: "random", label: "随机排列" }
    ]

    readonly property var activeAlbumModel: favoritesMode
        ? libraryController.starredAlbums
        : libraryController.libraryAlbums
    readonly property var activeSongModel: favoritesMode
        ? libraryController.starredSongs
        : libraryController.allSongs
    readonly property var activeArtistModel: favoritesMode
        ? libraryController.starredArtists
        : libraryController.artists

    Column {
        anchors.fill: parent
        anchors.margins: 28
        anchors.bottomMargin: 0
        spacing: 18

        // Header + Segmented Tabs
        Row {
            width: parent.width
            spacing: 16

            Column {
                anchors.verticalCenter: parent.verticalCenter
                spacing: 3

                Text {
                    text: root.favoritesMode ? "我喜欢的音乐" : "唱片架"
                    color: Theme.textPrimary
                    font.pixelSize: 26
                    font.weight: Font.Bold
                }

                Text {
                    text: root.favoritesMode
                        ? "已收藏的单曲、专辑与艺术家"
                        : (libraryController.activeGenre.length > 0
                            ? ("当前筛选曲风: " + libraryController.activeGenre)
                            : "Navidrome 完整曲库浏览")
                    textFormat: Text.PlainText
                    color: Theme.textSecondary
                    font.pixelSize: 13
                }
            }

            Item { width: 12; height: 1 }

            // Smooth sliding segmented tabs
            SegmentedTabs {
                anchors.verticalCenter: parent.verticalCenter
                tabHeight: 38
                horizontalPadding: 16
                fontSize: 13
                currentIndex: root.effectiveTab
                items: root.favoritesMode
                    ? [
                        { label: "红心专辑" },
                        { label: "红心歌曲" },
                        { label: "红心艺术家" }
                    ]
                    : [
                        { label: "专辑" },
                        { label: "歌曲" },
                        { label: "艺术家" },
                        { label: "歌单" }
                    ]
                onActivated: function(idx) {
                    if (root.favoritesMode)
                        root.activeTab = idx
                    else
                        root.tabSelected(idx)
                }
            }

            // Clear genre filter badge
            Rectangle {
                visible: !root.favoritesMode && root.activeTab === 0 && libraryController.activeGenre.length > 0
                anchors.verticalCenter: parent.verticalCenter
                height: 32
                width: genreClearRow.implicitWidth + 18
                radius: 16
                color: Theme.accentBg
                border.width: 1
                border.color: Theme.accentBorder

                Row {
                    id: genreClearRow
                    anchors.centerIn: parent
                    spacing: 6
                    Text { text: libraryController.activeGenre; textFormat: Text.PlainText; color: Theme.accent; font.pixelSize: 12; font.weight: Font.DemiBold }
                    Icon { name: "x"; size: 12; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: libraryController.filterAlbumsByGenre("")
                }
            }

            Item {
                width: Math.max(10, parent.width - x - rightControls.width - 16)
                height: 1
            }

            // Right Controls (Sort / Shelf-vs-Grid toggle / Play All)
            Row {
                id: rightControls
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8

                // Play all button for Songs tab
                Rectangle {
                    visible: root.activeTab === 1 && root.activeSongModel.count > 0
                    height: 34
                    width: 108
                    radius: 17
                    color: playSongsHover.containsMouse ? Theme.accentSoft : Theme.accent

                    Row {
                        anchors.centerIn: parent
                        spacing: 6
                        Icon { name: "play"; size: 13; color: "#FFFFFF"; anchors.verticalCenter: parent.verticalCenter }
                        Text { text: "播放全部"; color: "#FFFFFF"; font.pixelSize: 12; font.weight: Font.DemiBold }
                    }

                    MouseArea {
                        id: playSongsHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: playerController.playFromModel(root.activeSongModel, 0)
                    }
                }

                // 3D Vinyl Shelf vs Cover Grid sliding toggle
                SegmentedTabs {
                    visible: root.activeTab === 0
                    tabHeight: 34
                    horizontalPadding: 10
                    currentIndex: root.albumDisplayMode
                    items: [
                        { label: "", icon: "columns" },
                        { label: "", icon: "grid" }
                    ]
                    onActivated: function(idx) {
                        if (root.favoritesMode)
                            root.albumDisplayMode = idx
                        else
                            root.displayModeSelected(idx)
                    }
                }
            }
        }

        // Album sort bar (only for Library Albums)
        Flow {
            visible: !root.favoritesMode && root.activeTab === 0
            width: parent.width
            spacing: 8

            Repeater {
                model: root.sortOptions

                delegate: Rectangle {
                    id: sortPill
                    required property var modelData
                    readonly property bool active: libraryController.albumSortMode === modelData.key
                        && libraryController.activeGenre.length === 0
                    height: 28
                    width: sortTxt.implicitWidth + 20
                    radius: 14
                    color: active ? Theme.accentBg : (sortHover.containsMouse ? Theme.bgCardHover : Theme.bgElevated)
                    border.width: 1
                    border.color: active ? Theme.accentBorder : Theme.borderSubtle
                    scale: sortHover.pressed ? 0.95 : 1.0

                    Behavior on color { ColorAnimation { duration: 120 } }
                    Behavior on scale { NumberAnimation { duration: 90 } }

                    Text {
                        id: sortTxt
                        anchors.centerIn: parent
                        text: modelData.label
                        color: active ? Theme.accent : Theme.textSecondary
                        font.pixelSize: 12
                        font.weight: active ? Font.DemiBold : Font.Normal
                    }

                    MouseArea {
                        id: sortHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: libraryController.setAlbumSortMode(modelData.key)
                    }
                }
            }
        }

        // Smooth directional animated content area across all tabs
        ParallelAnimation {
            id: tabStageAnim
            NumberAnimation { target: tabStage; property: "opacity"; from: 0.0; to: 1.0; duration: 190; easing.type: Easing.OutCubic }
            NumberAnimation { target: tabStage; property: "x"; from: root.tabSlideDir * 24; to: 0; duration: 240; easing.type: Easing.OutQuint }
        }

        ParallelAnimation {
            id: albumModeAnim
            NumberAnimation { target: albumModeHost; property: "opacity"; from: 0.0; to: 1.0; duration: 180; easing.type: Easing.OutCubic }
            NumberAnimation { target: albumModeHost; property: "y"; from: 10; to: 0; duration: 220; easing.type: Easing.OutQuint }
        }

        Item {
            id: tabStage
            width: parent.width
            height: parent.height - y

            Item {
                id: albumModeHost
                visible: root.effectiveTab === 0
                width: parent.width
                height: parent.height

                // TAB 0A: 160Hz Virtualized 3D Angled Vinyl Record Shelf (lazy-mounted)
                Loader {
                    id: spineTab
                    active: root.effectiveTab === 0 && root.albumDisplayMode === 0
                    visible: active
                    anchors.fill: parent
                    sourceComponent: ListView {
                        id: shelfRowsList
                        anchors.fill: parent
                        clip: true
                        topMargin: 28
                        bottomMargin: 32
                        spacing: 26
                        boundsBehavior: Flickable.StopAtBounds
                        maximumFlickVelocity: 7000
                        flickDeceleration: 2400
                        cacheBuffer: 260

                        readonly property int sleeveSize: 174
                        readonly property int slotStride: 78
                        readonly property int colsPerRow: Math.max(4, Math.floor((width - 140) / slotStride))
                        readonly property int shelfRowCount: root.activeAlbumModel.count > 0
                            ? Math.ceil(root.activeAlbumModel.count / colsPerRow)
                            : 0

                        model: shelfRowCount

                        FastWheelScroll { target: shelfRowsList }
                        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 6 }

                        delegate: Item {
                            id: shelfRowItem
                            required property int index

                            property int hoveredCol: -1
                            Connections {
                                target: root
                                function onResetEpochChanged() {
                                    shelfRowItem.hoveredCol = -1
                                    shelfRowItem.anyPlayHovered = false
                                }
                            }
                            readonly property int rowStart: index * shelfRowsList.colsPerRow
                            readonly property int rowItemsCount: Math.max(0, Math.min(shelfRowsList.colsPerRow, root.activeAlbumModel.count - rowStart))
                            readonly property int hoveredIndex: (hoveredCol >= 0 && hoveredCol < rowItemsCount)
                                ? (rowStart + hoveredCol)
                                : -1
                            readonly property string hoveredCaption: (hoveredIndex >= 0 && root.modelEpoch >= 0)
                                ? root.activeAlbumModel.captionAt(hoveredIndex)
                                : ""

                            width: shelfRowsList.width
                            height: 244
                            z: hoveredCol >= 0 ? 50 : 0

                            Timer {
                                id: popCloseTimer
                                interval: 45
                                repeat: false
                                onTriggered: {
                                    if (!rowMouse.containsMouse && !shelfRowItem.anyPlayHovered)
                                        shelfRowItem.hoveredCol = -1
                                }
                            }

                            property bool anyPlayHovered: false

                            // Matte gallery shelf plank + top 1px light catch edge
                            Rectangle {
                                id: shelfPlank
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                anchors.bottomMargin: 34
                                height: 12
                                radius: 6
                                color: Theme.isDark ? "#272A34" : "#E5E7F0"
                                border.width: 1
                                border.color: Theme.borderSubtle
                                antialiasing: true

                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.leftMargin: 6
                                    anchors.rightMargin: 6
                                    height: 1
                                    color: Qt.rgba(1, 1, 1, Theme.isDark ? 0.14 : 0.65)
                                }
                            }

                            // Hover album caption beneath the plank
                            Text {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                anchors.bottomMargin: 8
                                anchors.leftMargin: 32
                                anchors.rightMargin: 32
                                text: shelfRowItem.hoveredCaption
                                textFormat: Text.PlainText
                                color: Theme.textPrimary
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                                opacity: shelfRowItem.hoveredCaption.length > 0 ? 1.0 : 0.0
                                Behavior on opacity { NumberAnimation { duration: 150 } }
                            }

                            // Row hover tracker across fixed sleeve slots
                            MouseArea {
                                id: rowMouse
                                anchors.fill: parent
                                anchors.leftMargin: 24
                                anchors.rightMargin: 24
                                hoverEnabled: true
                                cursorShape: shelfRowItem.hoveredCol >= 0 ? Qt.PointingHandCursor : Qt.ArrowCursor

                                function colForX(mx) {
                                    const rowX = mx + 24
                                    const cur = shelfRowItem.hoveredCol
                                    if (cur >= 0 && cur < shelfRowItem.rowItemsCount) {
                                        const hBase = 32 + cur * shelfRowsList.slotStride
                                        const hShift = Math.min(0, shelfRowItem.width - 252 - hBase)
                                        const hLeft = hBase + hShift
                                        const hRight = hLeft + shelfRowsList.sleeveSize
                                        if (rowX >= hLeft && rowX < hRight)
                                            return cur
                                        if (rowX >= hRight && cur + 1 < shelfRowItem.rowItemsCount) {
                                            const nextLeft = 32 + (cur + 1) * shelfRowsList.slotStride + 86
                                            if (rowX < nextLeft + shelfRowsList.slotStride)
                                                return cur + 1
                                        }
                                    }
                                    const rel = mx - 8
                                    if (rel < 0) return -1
                                    const c = Math.floor(rel / shelfRowsList.slotStride)
                                    if (c >= 0 && c < shelfRowItem.rowItemsCount)
                                        return c
                                    if (c >= shelfRowItem.rowItemsCount && rel < (shelfRowItem.rowItemsCount - 1) * shelfRowsList.slotStride + shelfRowsList.sleeveSize)
                                        return shelfRowItem.rowItemsCount - 1
                                    return -1
                                }

                                onEntered: {
                                    popCloseTimer.stop()
                                    const c = colForX(mouseX)
                                    if (c >= 0) shelfRowItem.hoveredCol = c
                                }
                                onPositionChanged: function(mouse) {
                                    popCloseTimer.stop()
                                    const c = colForX(mouse.x)
                                    if (c >= 0)
                                        shelfRowItem.hoveredCol = c
                                    else if (!shelfRowItem.anyPlayHovered)
                                        shelfRowItem.hoveredCol = -1
                                }
                                onExited: popCloseTimer.restart()
                                onClicked: {
                                    if (shelfRowItem.hoveredIndex >= 0) {
                                        const aid = root.activeAlbumModel.albumIdAt(shelfRowItem.hoveredIndex)
                                        if (aid.length > 0)
                                            root.openAlbumRequested(aid)
                                    }
                                }
                            }

                            // 3D angled vinyl sleeves (pure GPU Rotation + Translate + Scale: zero reflow!)
                            Item {
                                anchors.fill: parent

                                Repeater {
                                    model: shelfRowItem.rowItemsCount

                                    delegate: Item {
                                        id: vinylSleeve
                                        required property int index

                                        readonly property int albumIdx: shelfRowItem.rowStart + index
                                        readonly property string coverArtId: root.modelEpoch >= 0
                                            ? root.activeAlbumModel.coverArtIdAt(albumIdx)
                                            : ""
                                        readonly property color spineColor: root.modelEpoch >= 0
                                            ? root.activeAlbumModel.spineColorAt(albumIdx)
                                            : Theme.accent
                                        readonly property bool isHovered: shelfRowItem.hoveredCol === index
                                        readonly property real baseX: 32 + index * shelfRowsList.slotStride
                                        readonly property real clampedHoverShift: Math.min(
                                            0,
                                            shelfRowItem.width - 252 - baseX
                                        )
                                        readonly property real partOffsetX: {
                                            if (shelfRowItem.hoveredCol < 0) return 0
                                            if (index < shelfRowItem.hoveredCol) return -22
                                            if (index > shelfRowItem.hoveredCol) return 86
                                            return clampedHoverShift
                                        }

                                        x: baseX
                                        y: 24
                                        width: shelfRowsList.sleeveSize
                                        height: shelfRowsList.sleeveSize
                                        z: isHovered ? 100 : (10 + index)
                                        scale: isHovered ? 1.06 : 1.0

                                        Behavior on scale {
                                            NumberAnimation { duration: 240; easing.type: Easing.OutQuint }
                                        }

                                        transform: [
                                            Rotation {
                                                origin.x: 16
                                                origin.y: shelfRowsList.sleeveSize / 2
                                                axis { x: 0; y: 1; z: 0 }
                                                angle: vinylSleeve.isHovered ? 0 : 52

                                                Behavior on angle {
                                                    NumberAnimation { duration: 280; easing.type: Easing.OutQuint }
                                                }
                                            },
                                            Translate {
                                                x: vinylSleeve.partOffsetX
                                                y: vinylSleeve.isHovered ? -20 : 0

                                                Behavior on x {
                                                    NumberAnimation { duration: 260; easing.type: Easing.OutQuint }
                                                }
                                                Behavior on y {
                                                    NumberAnimation { duration: 250; easing.type: Easing.OutQuint }
                                                }
                                            }
                                        ]

                                        // Sliding spinning vinyl LP disc emerging on hover
                                        Rectangle {
                                            id: vinylDisc
                                            z: -1
                                            anchors.verticalCenter: parent.verticalCenter
                                            x: vinylSleeve.isHovered ? 56 : 8
                                            width: 156
                                            height: 156
                                            radius: 78
                                            color: "#15171D"
                                            border.width: 2
                                            border.color: "#2C303D"
                                            opacity: vinylSleeve.isHovered ? 1.0 : 0.0
                                            antialiasing: true

                                            Behavior on x { NumberAnimation { duration: 300; easing.type: Easing.OutQuint } }
                                            Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutQuad } }

                                            RotationAnimation on rotation {
                                                from: 0
                                                to: 360
                                                duration: 6000
                                                loops: Animation.Infinite
                                                running: vinylSleeve.isHovered
                                                    && root.visible
                                                    && !!Window.window
                                                    && Window.window.visible
                                                    && Window.window.visibility !== Window.Minimized
                                            }

                                            // Vinyl grooves
                                            Rectangle {
                                                anchors.centerIn: parent
                                                width: 126
                                                height: 126
                                                radius: 63
                                                color: "transparent"
                                                border.width: 1
                                                border.color: Qt.rgba(1, 1, 1, 0.07)
                                            }
                                            Rectangle {
                                                anchors.centerIn: parent
                                                width: 96
                                                height: 96
                                                radius: 48
                                                color: "transparent"
                                                border.width: 1
                                                border.color: Qt.rgba(1, 1, 1, 0.07)
                                            }

                                            // Center label matching album palette
                                            Rectangle {
                                                anchors.centerIn: parent
                                                width: 52
                                                height: 52
                                                radius: 26
                                                color: vinylSleeve.spineColor.a > 0 ? vinylSleeve.spineColor : Theme.accent

                                                Rectangle {
                                                    anchors.centerIn: parent
                                                    width: 10
                                                    height: 10
                                                    radius: 5
                                                    color: Theme.bgBase
                                                }
                                            }
                                        }

                                        // Album sleeve artwork
                                        RoundedImage {
                                            anchors.fill: parent
                                            radius: 10
                                            source: vinylSleeve.coverArtId.length > 0
                                                ? ("image://cover/" + encodeURIComponent(vinylSleeve.coverArtId) + "?size=320")
                                                : ""
                                            sourceSizeWidth: 320
                                            fallbackIcon: "disc"
                                            fallbackIconSize: 38
                                            bgColor: Theme.bgCard
                                            borderWidth: vinylSleeve.isHovered ? 1.5 : 1
                                            borderColor: vinylSleeve.isHovered ? Theme.accentBorder : Qt.rgba(1, 1, 1, 0.16)
                                        }

                                        // Left 3D spine binding tint when angled
                                        Rectangle {
                                            anchors.left: parent.left
                                            anchors.top: parent.top
                                            anchors.bottom: parent.bottom
                                            width: 8
                                            radius: 4
                                            color: vinylSleeve.spineColor.a > 0 ? vinylSleeve.spineColor : Theme.accent
                                            opacity: vinylSleeve.isHovered ? 0.0 : 0.88
                                            Behavior on opacity { NumberAnimation { duration: 150 } }
                                        }

                                        // Translucent Play circle positioned inside hovered column strip
                                        Rectangle {
                                            anchors.left: parent.left
                                            anchors.bottom: parent.bottom
                                            anchors.leftMargin: 12
                                            anchors.bottomMargin: 12
                                            width: 40
                                            height: 40
                                            radius: 20
                                            color: sleevePlayMouse.containsMouse ? "#FFFFFF" : Qt.rgba(1, 1, 1, 0.90)
                                            opacity: vinylSleeve.isHovered ? 1.0 : 0.0
                                            scale: sleevePlayMouse.pressed ? 0.90 : (sleevePlayMouse.containsMouse ? 1.08 : (vinylSleeve.isHovered ? 1.0 : 0.78))

                                            Behavior on opacity { NumberAnimation { duration: 160 } }
                                            Behavior on scale { NumberAnimation { duration: 160; easing.type: Easing.OutBack } }

                                            Icon {
                                                anchors.centerIn: parent
                                                anchors.horizontalCenterOffset: 1
                                                name: "play"
                                                size: 16
                                                color: Theme.accent
                                            }

                                            MouseArea {
                                                id: sleevePlayMouse
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                enabled: vinylSleeve.isHovered
                                                cursorShape: Qt.PointingHandCursor
                                                onEntered: {
                                                    shelfRowItem.anyPlayHovered = true
                                                    popCloseTimer.stop()
                                                }
                                                onExited: {
                                                    shelfRowItem.anyPlayHovered = false
                                                    popCloseTimer.restart()
                                                }
                                                Component.onDestruction: {
                                                    if (containsMouse)
                                                        shelfRowItem.anyPlayHovered = false
                                                }
                                                onClicked: function(mouse) {
                                                    mouse.accepted = true
                                                    const aid = root.activeAlbumModel.albumIdAt(vinylSleeve.albumIdx)
                                                    if (aid.length > 0)
                                                        playerController.playAlbum(aid)
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        footer: Item {
                            readonly property bool isEmpty: root.activeAlbumModel.count === 0
                            readonly property bool activeLoading: root.favoritesMode ? libraryController.starredLoading : libraryController.loadingMoreAlbums
                            readonly property string activeError: root.favoritesMode ? libraryController.starredError : libraryController.albumsError
                            readonly property bool showButton: root.favoritesMode
                                ? (isEmpty && activeError.length > 0)
                                : (activeError.length > 0 || (!isEmpty && libraryController.hasMoreAlbums))
                            width: shelfRowsList.width
                            height: showButton ? 68 : (isEmpty ? 84 : 16)

                            Rectangle {
                                visible: parent.showButton
                                anchors.centerIn: parent
                                width: 196
                                height: 38
                                radius: 19
                                color: moreSpineHover.containsMouse ? Theme.accentSoft : Theme.accentBg
                                border.width: 1
                                border.color: parent.activeError.length > 0 ? Theme.dangerColor : Theme.accentBorder

                                Text {
                                    anchors.centerIn: parent
                                    text: parent.parent.activeLoading
                                        ? "正在加载..."
                                        : (parent.parent.activeError.length > 0
                                            ? (root.favoritesMode ? "收藏加载失败，点击重试" : "加载失败，点击重试")
                                            : "加载更多唱片")
                                    color: parent.parent.activeError.length > 0 ? Theme.dangerColor : Theme.accent
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                }

                                MouseArea {
                                    id: moreSpineHover
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    enabled: !parent.parent.activeLoading
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        if (root.favoritesMode)
                                            libraryController.ensureStarredLoaded()
                                        else
                                            libraryController.loadMoreAlbums()
                                    }
                                }
                            }

                            Text {
                                visible: parent.isEmpty && !parent.showButton
                                anchors.centerIn: parent
                                text: parent.activeLoading
                                    ? (root.favoritesMode ? "正在加载收藏..." : "正在加载专辑...")
                                    : (root.favoritesMode
                                        ? "暂无收藏的专辑"
                                        : (libraryController.activeGenre.length > 0 ? "该曲风下暂无专辑" : "曲库暂无专辑"))
                                color: Theme.textSecondary
                                font.pixelSize: 13
                            }
                        }
                    }
                }

                // TAB 0B: Album Cover Grid (lazy-mounted)
                Loader {
                    active: root.effectiveTab === 0 && root.albumDisplayMode === 1
                    visible: active
                    anchors.fill: parent
                    sourceComponent: GridView {
                id: albumGrid
                anchors.fill: parent
                clip: true
                topMargin: 8
                leftMargin: 6
                rightMargin: 6
                bottomMargin: 20
                boundsBehavior: Flickable.StopAtBounds
                maximumFlickVelocity: 6500
                flickDeceleration: 2400
                cacheBuffer: 320
                readonly property int columns: Math.max(2, Math.floor((width - 12 + 18) / 194))
                cellWidth: Math.max(1, Math.floor((width - 12) / columns))
                cellHeight: cellWidth + 60
                model: root.activeAlbumModel

                FastWheelScroll { target: albumGrid }
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 6 }

                delegate: Item {
                    id: gridItem
                    required property string albumId
                    required property string name
                    required property string artist
                    required property string coverArtId
                    required property int year
                    required property bool starred

                    width: albumGrid.cellWidth
                    height: albumGrid.cellHeight

                    AlbumCard {
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: 8
                        cardWidth: Math.max(140, albumGrid.cellWidth - 18)
                        albumId: gridItem.albumId
                        title: gridItem.name
                        subtitle: gridItem.artist
                        coverArtId: gridItem.coverArtId
                        year: gridItem.year
                        starred: gridItem.starred

                        onClicked: root.openAlbumRequested(gridItem.albumId)
                        onPlayClicked: playerController.playAlbum(gridItem.albumId)
                        onStarClicked: libraryController.toggleStarAlbum(gridItem.albumId)
                    }
                }

                footer: Item {
                    readonly property bool isEmpty: albumGrid.count === 0
                    readonly property bool activeLoading: root.favoritesMode ? libraryController.starredLoading : libraryController.loadingMoreAlbums
                    readonly property string activeError: root.favoritesMode ? libraryController.starredError : libraryController.albumsError
                    readonly property bool showButton: root.favoritesMode
                        ? (isEmpty && activeError.length > 0)
                        : (activeError.length > 0 || (!isEmpty && libraryController.hasMoreAlbums))
                    width: albumGrid.width
                    height: showButton ? 68 : (isEmpty ? 84 : 20)

                    Rectangle {
                        visible: parent.showButton
                        anchors.centerIn: parent
                        width: 196
                        height: 38
                        radius: 19
                        color: moreGridHover.containsMouse ? Theme.accentSoft : Theme.accentBg
                        border.width: 1
                        border.color: parent.activeError.length > 0 ? Theme.dangerColor : Theme.accentBorder

                        Text {
                            anchors.centerIn: parent
                            text: parent.parent.activeLoading
                                ? "正在加载..."
                                : (parent.parent.activeError.length > 0
                                    ? (root.favoritesMode ? "收藏加载失败，点击重试" : "加载失败，点击重试")
                                    : "加载更多专辑")
                            color: parent.parent.activeError.length > 0 ? Theme.dangerColor : Theme.accent
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }

                        MouseArea {
                            id: moreGridHover
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: !parent.parent.activeLoading
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (root.favoritesMode)
                                    libraryController.ensureStarredLoaded()
                                else
                                    libraryController.loadMoreAlbums()
                            }
                        }
                    }

                    Text {
                        visible: parent.isEmpty && !parent.showButton
                        anchors.centerIn: parent
                        text: parent.activeLoading
                            ? (root.favoritesMode ? "正在加载收藏..." : "正在加载专辑...")
                            : (root.favoritesMode
                                ? "暂无收藏的专辑"
                                : (libraryController.activeGenre.length > 0 ? "该曲风下暂无专辑" : "曲库暂无专辑"))
                        color: Theme.textSecondary
                        font.pixelSize: 13
                    }
                }
            }
        }
            }

        // TAB 1: Songs List (lazy-mounted; raw server order is not grouped by date)
        Loader {
            active: root.effectiveTab === 1
            visible: active
            anchors.fill: parent
            sourceComponent: ListView {
                id: songTimelineList
                anchors.fill: parent
                clip: true
                spacing: 4
                boundsBehavior: Flickable.StopAtBounds
                maximumFlickVelocity: 6500
                flickDeceleration: 2400
                cacheBuffer: 320
                model: root.activeSongModel

                FastWheelScroll { target: songTimelineList }
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 6 }

                onContentYChanged: {
                    if (root.visible && root.effectiveTab === 1 && !root.favoritesMode
                        && libraryController.hasMoreSongs && !libraryController.loadingMoreSongs
                        && libraryController.songsError.length === 0
                        && contentHeight > 0 && (contentY + height >= contentHeight - 360)) {
                        libraryController.loadMoreSongs()
                    }
                }

                footer: Item {
                    readonly property bool isEmpty: songTimelineList.count === 0
                    readonly property bool activeLoading: root.favoritesMode ? libraryController.starredLoading : libraryController.loadingMoreSongs
                    readonly property string activeError: root.favoritesMode ? libraryController.starredError : libraryController.songsError
                    readonly property bool showButton: root.favoritesMode
                        ? (isEmpty && activeError.length > 0)
                        : (activeError.length > 0 || (!isEmpty && libraryController.hasMoreSongs))
                    width: songTimelineList.width
                    height: showButton ? 68 : (isEmpty ? 84 : 20)

                    Rectangle {
                        visible: parent.showButton
                        anchors.centerIn: parent
                        width: 196
                        height: 38
                        radius: 19
                        color: moreSongsHover.containsMouse ? Theme.accentSoft : Theme.accentBg
                        border.width: 1
                        border.color: parent.activeError.length > 0 ? Theme.dangerColor : Theme.accentBorder

                        Text {
                            anchors.centerIn: parent
                            text: parent.parent.activeLoading
                                ? "正在加载..."
                                : (parent.parent.activeError.length > 0
                                    ? (root.favoritesMode ? "收藏加载失败，点击重试" : "加载失败，点击重试")
                                    : "加载更多歌曲")
                            color: parent.parent.activeError.length > 0 ? Theme.dangerColor : Theme.accent
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }

                        MouseArea {
                            id: moreSongsHover
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: !parent.parent.activeLoading
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (root.favoritesMode)
                                    libraryController.ensureStarredLoaded()
                                else
                                    libraryController.loadMoreSongs()
                            }
                        }
                    }

                    Text {
                        visible: parent.isEmpty && !parent.showButton
                        anchors.centerIn: parent
                        text: parent.activeLoading
                            ? (root.favoritesMode ? "正在加载收藏..." : "正在加载歌曲...")
                            : (root.favoritesMode ? "暂无收藏的歌曲" : "曲库暂无歌曲")
                        color: Theme.textSecondary
                        font.pixelSize: 13
                    }
                }

                delegate: Item {
                    id: tlItem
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

                    width: songTimelineList.width - 8
                    height: 56

                    TrackRow {
                        anchors.fill: parent
                        rowIndex: tlItem.index
                        trackId: tlItem.trackId
                        title: tlItem.title
                        artist: tlItem.artist
                        artistId: tlItem.artistId
                        album: tlItem.album
                        albumId: tlItem.albumId
                        coverArtId: tlItem.coverArtId
                        durationText: tlItem.durationText
                        audioBadge: tlItem.audioBadge
                        starred: tlItem.starred

                        onPlayRequested: playerController.playFromModel(root.activeSongModel, tlItem.index)
                        onStarRequested: libraryController.toggleStarSong(tlItem.trackId)
                        onAlbumClicked: root.openAlbumRequested(tlItem.albumId)
                        onArtistClicked: if (tlItem.artistId) root.openArtistRequested(tlItem.artistId)
                    }
                }
            }
        }

        // TAB 2: Virtualized Circular Artist Grid (lazy-mounted)
        Loader {
            active: root.effectiveTab === 2
            visible: active
            anchors.fill: parent
            sourceComponent: GridView {
                id: artistGrid
                anchors.fill: parent
                clip: true
                topMargin: 8
                bottomMargin: 24
                boundsBehavior: Flickable.StopAtBounds
                maximumFlickVelocity: 6500
                flickDeceleration: 2400
                cacheBuffer: 280
                readonly property int columns: Math.max(3, Math.floor((width + 16) / 154))
                cellWidth: Math.floor(width / columns)
                cellHeight: 176
                model: root.activeArtistModel

                FastWheelScroll { target: artistGrid }
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 6 }

                delegate: Item {
                    id: artistCell
                    required property string artistId
                    required property string name
                    required property string coverArtId
                    required property int albumCount
                    required property string initial
                    required property int bubbleSize

                    readonly property int diameter: Math.max(92, Math.min(118, bubbleSize))
                    width: artistGrid.cellWidth
                    height: artistGrid.cellHeight

                    Column {
                        anchors.centerIn: parent
                        spacing: 8

                        RoundedImage {
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: artistCell.diameter
                            height: artistCell.diameter
                            radius: artistCell.diameter / 2
                            source: artistCell.coverArtId.length > 0
                                ? ("image://cover/" + encodeURIComponent(artistCell.coverArtId) + "?size=320")
                                : ""
                            sourceSizeWidth: 320
                            fallbackText: artistCell.initial
                            bgColor: Theme.bgCard
                            borderWidth: artistHover.containsMouse ? 2 : 1
                            borderColor: artistHover.containsMouse ? Theme.accent : Theme.borderSubtle
                            scale: artistHover.pressed ? 0.95 : (artistHover.containsMouse ? 1.06 : 1.0)

                            Behavior on scale { NumberAnimation { duration: 170; easing.type: Easing.OutCubic } }
                        }

                        Text {
                            width: Math.max(110, artistGrid.cellWidth - 16)
                            text: artistCell.name
                            textFormat: Text.PlainText
                            color: Theme.textPrimary
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                        }

                        Text {
                            width: Math.max(110, artistGrid.cellWidth - 16)
                            text: artistCell.albumCount > 0 ? (artistCell.albumCount + " 张专辑") : "艺术家"
                            color: Theme.textMuted
                            font.pixelSize: 11
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                        }
                    }

                    MouseArea {
                        id: artistHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.openArtistRequested(artistCell.artistId)
                    }
                }

                footer: Item {
                    readonly property bool activeLoading: root.favoritesMode ? libraryController.starredLoading : libraryController.artistsLoading
                    readonly property string activeError: root.favoritesMode ? libraryController.starredError : libraryController.artistsError
                    width: artistGrid.width
                    height: artistGrid.count === 0 ? 84 : 16

                    Rectangle {
                        visible: artistGrid.count === 0 && parent.activeError.length > 0
                        anchors.centerIn: parent
                        width: 196
                        height: 38
                        radius: 19
                        color: retryArtistsHover.containsMouse ? Theme.accentSoft : Theme.accentBg
                        border.width: 1
                        border.color: Theme.dangerColor

                        Text {
                            anchors.centerIn: parent
                            text: root.favoritesMode ? "收藏加载失败，点击重试" : "艺术家加载失败，点击重试"
                            color: Theme.dangerColor
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }

                        MouseArea {
                            id: retryArtistsHover
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: !parent.parent.activeLoading
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (root.favoritesMode)
                                    libraryController.ensureStarredLoaded()
                                else
                                    libraryController.ensureArtistsLoaded()
                            }
                        }
                    }

                    Text {
                        visible: artistGrid.count === 0 && parent.activeError.length === 0
                        anchors.centerIn: parent
                        text: parent.activeLoading
                            ? (root.favoritesMode ? "正在加载收藏..." : "正在加载艺术家...")
                            : (root.favoritesMode ? "暂无收藏的艺术家" : "曲库暂无艺术家")
                        color: Theme.textSecondary
                        font.pixelSize: 13
                    }
                }
            }
        }

        // TAB 3: Playlists Grid (Library mode, lazy-mounted)
        Loader {
            active: !root.favoritesMode && root.effectiveTab === 3
            visible: active
            anchors.fill: parent
            sourceComponent: GridView {
                id: playlistGrid
                anchors.fill: parent
                clip: true
                topMargin: 8
                leftMargin: 6
                rightMargin: 6
                bottomMargin: 20
                boundsBehavior: Flickable.StopAtBounds
                maximumFlickVelocity: 6500
                flickDeceleration: 2400
                cacheBuffer: 280
                readonly property int columns: Math.max(2, Math.floor((width - 12 + 18) / 194))
                cellWidth: Math.max(1, Math.floor((width - 12) / columns))
                cellHeight: cellWidth + 60
                model: libraryController.playlists

                FastWheelScroll { target: playlistGrid }
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 6 }

                delegate: Item {
                    id: plGridItem
                    required property string playlistId
                    required property string name
                    required property string coverArtId
                    required property int songCount

                    width: playlistGrid.cellWidth
                    height: playlistGrid.cellHeight

                    AlbumCard {
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: 8
                        cardWidth: Math.max(140, playlistGrid.cellWidth - 18)
                        albumId: plGridItem.playlistId
                        title: plGridItem.name
                        subtitle: plGridItem.songCount + " 首曲目"
                        coverArtId: plGridItem.coverArtId
                        showStarButton: false

                        onClicked: root.openPlaylistRequested(plGridItem.playlistId)
                        onPlayClicked: playerController.playPlaylist(plGridItem.playlistId)
                    }
                }

                footer: Item {
                    width: playlistGrid.width
                    height: playlistGrid.count === 0 ? 84 : 16

                    Rectangle {
                        visible: playlistGrid.count === 0 && libraryController.playlistsError.length > 0
                        anchors.centerIn: parent
                        width: 196
                        height: 38
                        radius: 19
                        color: retryPlaylistsHover.containsMouse ? Theme.accentSoft : Theme.accentBg
                        border.width: 1
                        border.color: Theme.dangerColor

                        Text {
                            anchors.centerIn: parent
                            text: "歌单加载失败，点击重试"
                            color: Theme.dangerColor
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }

                        MouseArea {
                            id: retryPlaylistsHover
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: !libraryController.playlistsLoading
                            cursorShape: Qt.PointingHandCursor
                            onClicked: libraryController.ensurePlaylistsLoaded()
                        }
                    }

                    Text {
                        visible: playlistGrid.count === 0 && libraryController.playlistsError.length === 0
                        anchors.centerIn: parent
                        text: libraryController.playlistsLoading ? "正在加载歌单..." : "暂无 Navidrome 歌单"
                        color: Theme.textSecondary
                        font.pixelSize: 13
                    }
                }
            }
        }
        }
    }
}
