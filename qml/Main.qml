import QtQuick
import QtQuick.Controls
import QtQuick.Window
import YesPlayMusic

ApplicationWindow {
    id: win

    visible: true
    flags: Qt.Window | Qt.FramelessWindowHint | Qt.WindowMinMaxButtonsHint | Qt.WindowCloseButtonHint
    width: 1280
    height: 820
    minimumWidth: 960
    minimumHeight: 640
    title: playerController.hasTrack
        ? (playerController.currentTitle + " - " + playerController.currentArtist + " · Sona 音乐")
        : "Sona 音乐"
    color: Theme.bgBase

    readonly property bool isWindowed: win.visibility === Window.Windowed

    function toggleMaximize() {
        if (win.visibility === Window.Maximized || win.visibility === Window.FullScreen)
            win.showNormal()
        else
            win.showMaximized()
    }

    onClosing: function(close) {
        if (trayController.available && !trayController.quitting) {
            close.accepted = false
            win.hide()
        }
    }

    function restoreWindow() {
        if (win.visibility === Window.Minimized)
            win.showNormal()
        else
            win.show()
        win.raise()
        win.requestActivate()
    }

    Connections {
        target: trayController
        function onToggleWindowRequested() {
            if (win.visible && win.visibility !== Window.Minimized)
                win.hide()
            else
                win.restoreWindow()
        }
        function onShowWindowRequested() {
            win.restoreWindow()
        }
    }

    Connections {
        target: libraryController
        function onConnectionChanged() {
            if (!libraryController.connected && !libraryController.connecting) {
                win.navIndex = 0
                win.navHistory = [{ route: "home", kind: "", id: "", genre: "", tab: 0 }]
                win.setNowPlayingOpen(false)
                win.nowPlayingInitialTab = 0
                win.recordShelfTab = 0
                win.recordShelfDisplayMode = 0
                topBar.clearSearchInput()
            }
        }
        function onAlbumBrowseChanged() {
            if (win.currentRoute === "recordshelf" && win.navIndex >= 0 && win.navIndex < win.navHistory.length) {
                const cur = win.navHistory[win.navIndex]
                if (cur && (cur.genre || "") !== libraryController.activeGenre) {
                    let copy = win.navHistory.slice()
                    copy[win.navIndex] = {
                        route: cur.route,
                        kind: cur.kind,
                        id: cur.id,
                        genre: libraryController.activeGenre,
                        tab: win.recordShelfTab
                    }
                    win.navHistory = copy
                }
            }
        }
    }

    // Navigation history stack of { route: string, kind: string, id: string, genre: string, tab: int }
    readonly property int maxNavHistory: 64
    property var navHistory: [{ route: "home", kind: "", id: "", genre: "", tab: 0 }]
    property int navIndex: 0
    property bool nowPlayingOpen: false
    property int nowPlayingInitialTab: 0 // 0=Lyrics, 1=Queue, 2=Similar
    property int transitionDir: 0 // +1 forward/drill, -1 back, 0 sidebar switch
    property int recordShelfTab: 0
    property int recordShelfDisplayMode: 0

    onVisibleChanged: {
        if (!visible)
            hideTrimTimer.restart()
        else
            hideTrimTimer.stop()
    }

    Timer {
        id: hideTrimTimer
        interval: 600
        repeat: false
        onTriggered: {
            if (!win.visible)
                coverCache.trimMemory()
        }
    }

    function setNowPlayingOpen(open) {
        nowPlayingHost.dragging = false
        if (open) {
            nowPlayingHost.closing = false
            nowPlayingHost.dragOffset = 0
        } else if (nowPlayingHost.isShown && nowPlayingHost.height > 0 && nowPlayingHost.y < nowPlayingHost.height - 0.5) {
            nowPlayingHost.closing = true
        } else {
            nowPlayingHost.closing = false
        }
        win.nowPlayingOpen = open
    }

    readonly property var currentNavEntry: (navIndex >= 0 && navIndex < navHistory.length)
        ? navHistory[navIndex]
        : { route: "home", kind: "", id: "" }
    readonly property string currentRoute: currentNavEntry.route
    readonly property string currentDetailKind: currentNavEntry.kind
    readonly property string currentDetailId: currentNavEntry.id

    function pageTitleForRoute(route) {
        switch (route) {
        case "home": return "探索发现"
        case "recordshelf": return "唱片架"
        case "coverflow": return "Coverflow"
        case "genres": return "音乐曲风"
        case "favorites": return "我喜欢的音乐"
        case "search": return "搜索结果"
        case "settings": return "偏好设置"
        case "detail": return libraryController.detailTitle
        default: return ""
        }
    }

    function ensureRouteDataLoaded(route) {
        if (!libraryController.connected)
            return
        if (route === "recordshelf") {
            if (win.recordShelfTab === 0)
                libraryController.ensureLibraryAlbumsLoaded()
            else if (win.recordShelfTab === 1)
                libraryController.ensureAllSongsLoaded()
            else if (win.recordShelfTab === 2)
                libraryController.ensureArtistsLoaded()
            else if (win.recordShelfTab === 3)
                libraryController.ensurePlaylistsLoaded()
        } else if (route === "coverflow") {
            libraryController.ensureLibraryAlbumsLoaded()
            libraryController.ensurePlaylistsLoaded()
        } else if (route === "genres") {
            libraryController.ensureGenresLoaded()
        } else if (route === "favorites") {
            libraryController.ensureStarredLoaded()
        } else if (route === "settings") {
            coverCache.refresh()
        }
    }

    function pushRoute(route, id, kind, replaceTop, shelfGenre) {
        const cleanId = id || ""
        const cleanKind = kind || ""
        const targetGenre = (route === "recordshelf")
            ? (shelfGenre !== undefined ? String(shelfGenre).trim() : libraryController.activeGenre)
            : ""
        const targetTab = (route === "recordshelf") ? win.recordShelfTab : 0
        const cur = navHistory[navIndex]
        if (cur
            && cur.route === route
            && cur.kind === cleanKind
            && cur.id === cleanId
            && (cur.genre || "") === targetGenre
            && (cur.tab || 0) === targetTab) {
            setNowPlayingOpen(false)
            return false
        }
        let nextHist = navHistory.slice(0, replaceTop ? navIndex : navIndex + 1)
        nextHist.push({ route: route, kind: cleanKind, id: cleanId, genre: targetGenre, tab: targetTab })
        if (nextHist.length > maxNavHistory)
            nextHist = nextHist.slice(nextHist.length - maxNavHistory)
        navHistory = nextHist
        navIndex = nextHist.length - 1
        setNowPlayingOpen(false)
        if (route !== "search")
            topBar.blurSearch()
        transitionDir = replaceTop ? 0 : ((route === "detail" || route === "search") ? 1 : 0)
        if (!replaceTop)
            pageTransition.restart()
        if (route === "recordshelf" && libraryController.activeGenre !== targetGenre)
            libraryController.filterAlbumsByGenre(targetGenre)
        ensureRouteDataLoaded(route)
        return true
    }

    function leaveSearchRoute() {
        for (let i = navIndex - 1; i >= 0; --i) {
            if (navHistory[i].route !== "search") {
                navIndex = i
                transitionDir = -1
                pageTransition.restart()
                replayCurrentDetailIfNeeded()
                return
            }
        }
        pushRoute("home", "", "", true)
    }

    function goBack() {
        if (navIndex > 0) {
            navIndex -= 1
            topBar.blurSearch()
            transitionDir = -1
            pageTransition.restart()
            replayCurrentDetailIfNeeded()
        }
    }

    function goForward() {
        if (navIndex < navHistory.length - 1) {
            navIndex += 1
            topBar.blurSearch()
            transitionDir = 1
            pageTransition.restart()
            replayCurrentDetailIfNeeded()
        }
    }

    function replayCurrentDetailIfNeeded() {
        const cur = navHistory[navIndex]
        if (!cur)
            return
        if (cur.route === "recordshelf") {
            const desiredGenre = cur.genre || ""
            if (libraryController.activeGenre !== desiredGenre)
                libraryController.filterAlbumsByGenre(desiredGenre)
            win.recordShelfTab = cur.tab !== undefined ? cur.tab : 0
        }
        ensureRouteDataLoaded(cur.route)
        if (cur.route === "detail" && cur.id.length > 0) {
            if (cur.kind === "album") libraryController.openAlbum(cur.id)
            else if (cur.kind === "artist") libraryController.openArtist(cur.id)
            else if (cur.kind === "playlist") libraryController.openPlaylist(cur.id)
        } else if (cur.route === "search") {
            topBar.setSearchInputText(cur.id)
            libraryController.setSearchQuery(cur.id)
        }
    }

    function openAlbum(albumId) {
        if (!albumId)
            return
        if (pushRoute("detail", albumId, "album", false))
            libraryController.openAlbum(albumId)
    }

    function openArtist(artistId) {
        if (!artistId)
            return
        if (pushRoute("detail", artistId, "artist", false))
            libraryController.openArtist(artistId)
    }

    function openPlaylist(playlistId) {
        if (!playlistId)
            return
        if (pushRoute("detail", playlistId, "playlist", false))
            libraryController.openPlaylist(playlistId)
    }

    function openNowPlaying(tabIndex) {
        topBar.blurSearch()
        nowPlayingInitialTab = tabIndex !== undefined ? tabIndex : 0
        setNowPlayingOpen(true)
    }

    Component.onCompleted: {
        libraryController.tryAutoConnect()
    }

    // Global keyboard shortcuts
    Shortcut {
        sequences: [StandardKey.Find]
        enabled: libraryController.connected
        onActivated: {
            setNowPlayingOpen(false)
            topBar.focusSearch()
        }
    }

    Shortcut {
        sequence: "Escape"
        enabled: win.nowPlayingOpen
        onActivated: setNowPlayingOpen(false)
    }

    Shortcut {
        sequences: [StandardKey.Quit]
        onActivated: trayController.requestQuit()
    }

    Shortcut {
        sequence: "Space"
        enabled: libraryController.connected && !topBar.searchFocused
            && (!win.activeFocusItem || !(win.activeFocusItem instanceof TextInput))
        onActivated: playerController.togglePlayPause()
    }

    Shortcut {
        sequences: ["Toggle Media Play/Pause", "Media Play", "Media Pause"]
        enabled: libraryController.connected
        onActivated: playerController.togglePlayPause()
    }

    Shortcut {
        sequence: "Media Next"
        enabled: libraryController.connected
        onActivated: playerController.next()
    }

    Shortcut {
        sequence: "Media Previous"
        enabled: libraryController.connected
        onActivated: playerController.previous()
    }

    // Unauthenticated login screen (lazy-mounted so credentials/buffers drop immediately upon login)
    Loader {
        anchors.fill: parent
        active: !libraryController.connected
        visible: active
        sourceComponent: LoginView {}
    }

    // Main authenticated shell
    Item {
        id: appShell
        anchors.fill: parent
        visible: libraryController.connected
        clip: true

        Item {
            id: appShellBody
            readonly property bool obscuredByNowPlaying: win.nowPlayingOpen
                && !nowPlayingHost.dragging
                && !npSlideOpenAnim.running
                && !npSlideCloseAnim.running
                && nowPlayingHost.y <= 0.5
            readonly property real dragReveal: nowPlayingHost.dragging
                ? Math.min(1.0, nowPlayingHost.dragOffset / Math.max(1.0, nowPlayingHost.height * 0.45))
                : 0.0
            anchors.fill: parent
            visible: !obscuredByNowPlaying
            enabled: !win.nowPlayingOpen
            scale: win.nowPlayingOpen ? (0.975 + 0.025 * dragReveal) : 1.0
            opacity: win.nowPlayingOpen ? (0.45 + 0.55 * dragReveal) : 1.0

            Behavior on scale {
                enabled: !nowPlayingHost.dragging
                NumberAnimation { duration: 320; easing.type: Easing.OutCubic }
            }
            Behavior on opacity {
                enabled: !nowPlayingHost.dragging
                NumberAnimation { duration: 280; easing.type: Easing.OutQuad }
            }

            Sidebar {
                id: sidebar
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: playerDock.top
                currentRoute: win.currentRoute
                activePlaylistId: libraryController.detailKind === "playlist" ? libraryController.detailId : ""

                onNavigateRequested: function(route) {
                    win.pushRoute(route, "")
                }
                onPlaylistRequested: function(playlistId) {
                    win.openPlaylist(playlistId)
                }
            }

            TopBar {
                id: topBar
                anchors.left: sidebar.right
                anchors.right: parent.right
                anchors.top: parent.top
                canGoBack: win.navIndex > 0
                canGoForward: win.navIndex < win.navHistory.length - 1
                pageTitle: win.pageTitleForRoute(win.currentRoute)

                onBackRequested: win.goBack()
                onForwardRequested: win.goForward()
                onOpenSettingsRequested: win.pushRoute("settings", "")
                onSearchSubmitted: function(query) {
                    if (!libraryController.connected)
                        return
                    libraryController.setSearchQuery(query)
                    win.pushRoute("search", query, "", win.currentRoute === "search")
                }
                onSearchCleared: {
                    libraryController.setSearchQuery("")
                    if (win.currentRoute === "search")
                        win.leaveSearchRoute()
                }
            }

            // Page content stack with smooth entrance animation
            Item {
                id: pageHost
                anchors.left: sidebar.right
                anchors.right: parent.right
                anchors.top: topBar.bottom
                anchors.bottom: playerDock.top
                clip: true

                ParallelAnimation {
                    id: pageTransition
                    NumberAnimation {
                        target: pageStage
                        property: "opacity"
                        from: 0.0
                        to: 1.0
                        duration: 210
                        easing.type: Easing.OutCubic
                    }
                    NumberAnimation {
                        target: pageStage
                        property: "x"
                        from: win.transitionDir * 24
                        to: 0
                        duration: 240
                        easing.type: Easing.OutQuint
                    }
                    NumberAnimation {
                        target: pageStage
                        property: "y"
                        from: win.transitionDir === 0 ? 12 : 0
                        to: 0
                        duration: 240
                        easing.type: Easing.OutQuint
                    }
                }

                Item {
                    id: pageStage
                    width: pageHost.width
                    height: pageHost.height

                    Loader {
                        anchors.fill: parent
                        active: libraryController.connected && win.currentRoute === "home"
                        visible: active
                        sourceComponent: HomeView {
                            onOpenAlbumRequested: function(albumId) { win.openAlbum(albumId) }
                            onOpenArtistRequested: function(artistId) { win.openArtist(artistId) }
                            onOpenFavoritesRequested: win.pushRoute("favorites", "")
                            onOpenRecordShelfRequested: win.pushRoute("recordshelf", "")
                            onOpenCoverflowRequested: win.pushRoute("coverflow", "")
                        }
                    }

                    Loader {
                        anchors.fill: parent
                        active: libraryController.connected && win.currentRoute === "recordshelf"
                        visible: active
                        sourceComponent: RecordShelfView {
                            favoritesMode: false
                            activeTab: win.recordShelfTab
                            albumDisplayMode: win.recordShelfDisplayMode
                            onTabSelected: function(idx) {
                                win.recordShelfTab = idx
                                if (win.navIndex >= 0 && win.navIndex < win.navHistory.length) {
                                    const cur = win.navHistory[win.navIndex]
                                    if (cur && cur.route === "recordshelf" && cur.tab !== idx) {
                                        let copy = win.navHistory.slice()
                                        copy[win.navIndex] = {
                                            route: cur.route,
                                            kind: cur.kind,
                                            id: cur.id,
                                            genre: cur.genre || "",
                                            tab: idx
                                        }
                                        win.navHistory = copy
                                    }
                                }
                            }
                            onDisplayModeSelected: function(mode) { win.recordShelfDisplayMode = mode }
                            onOpenAlbumRequested: function(albumId) { win.openAlbum(albumId) }
                            onOpenArtistRequested: function(artistId) { win.openArtist(artistId) }
                            onOpenPlaylistRequested: function(playlistId) { win.openPlaylist(playlistId) }
                        }
                    }

                    Loader {
                        anchors.fill: parent
                        active: libraryController.connected && win.currentRoute === "favorites"
                        visible: active
                        sourceComponent: RecordShelfView {
                            favoritesMode: true
                            onOpenAlbumRequested: function(albumId) { win.openAlbum(albumId) }
                            onOpenArtistRequested: function(artistId) { win.openArtist(artistId) }
                            onOpenPlaylistRequested: function(playlistId) { win.openPlaylist(playlistId) }
                        }
                    }

                    Loader {
                        anchors.fill: parent
                        active: libraryController.connected && win.currentRoute === "coverflow"
                        visible: active
                        sourceComponent: CoverflowView {
                            isActiveView: win.currentRoute === "coverflow" && !win.nowPlayingOpen
                            onOpenAlbumRequested: function(albumId) { win.openAlbum(albumId) }
                            onOpenPlaylistRequested: function(playlistId) { win.openPlaylist(playlistId) }
                        }
                    }

                    Loader {
                        anchors.fill: parent
                        active: libraryController.connected && win.currentRoute === "genres"
                        visible: active
                        sourceComponent: GenresView {
                            onGenreSelected: function(genreName) {
                                win.recordShelfTab = 0
                                win.recordShelfDisplayMode = 0
                                win.pushRoute("recordshelf", "", "", false, genreName)
                            }
                        }
                    }

                    Loader {
                        anchors.fill: parent
                        active: libraryController.connected && win.currentRoute === "detail"
                        visible: active
                        sourceComponent: DetailView {
                            onOpenAlbumRequested: function(albumId) { win.openAlbum(albumId) }
                            onOpenArtistRequested: function(artistId) { win.openArtist(artistId) }
                        }
                    }

                    Loader {
                        anchors.fill: parent
                        active: libraryController.connected && win.currentRoute === "search"
                        visible: active
                        sourceComponent: SearchView {
                            onOpenAlbumRequested: function(albumId) { win.openAlbum(albumId) }
                            onOpenArtistRequested: function(artistId) { win.openArtist(artistId) }
                        }
                    }

                    Loader {
                        anchors.fill: parent
                        active: libraryController.connected && win.currentRoute === "settings"
                        visible: active
                        sourceComponent: SettingsView {}
                    }
                }
            }

            PlayerDock {
                id: playerDock
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom

                onOpenNowPlaying: win.openNowPlaying(0)
                onOpenQueue: win.openNowPlaying(1)
                onOpenAlbumRequested: function(albumId) {
                    win.setNowPlayingOpen(false)
                    win.openAlbum(albumId)
                }
                onOpenArtistRequested: function(artistId) {
                    win.setNowPlayingOpen(false)
                    win.openArtist(artistId)
                }
            }
        }

        // Slide-up/down Now Playing unified overlay (kept mounted until slide-out finishes)
        Item {
            id: nowPlayingHost
            property real dragOffset: 0
            property bool dragging: false
            property bool closing: false
            readonly property bool isShown: win.nowPlayingOpen || dragging || closing

            width: parent.width
            height: parent.height
            state: win.nowPlayingOpen ? "open" : "closed"
            visible: isShown

            Behavior on dragOffset {
                enabled: !nowPlayingHost.dragging && win.nowPlayingOpen
                NumberAnimation { duration: 240; easing.type: Easing.OutCubic }
            }

            states: [
                State {
                    name: "closed"
                    PropertyChanges {
                        target: nowPlayingHost
                        y: nowPlayingHost.parent ? nowPlayingHost.parent.height : 0
                    }
                },
                State {
                    name: "open"
                    PropertyChanges {
                        target: nowPlayingHost
                        y: nowPlayingHost.dragOffset
                    }
                }
            ]

            transitions: [
                Transition {
                    from: "closed"
                    to: "open"
                    NumberAnimation {
                        id: npSlideOpenAnim
                        target: nowPlayingHost
                        property: "y"
                        duration: 380
                        easing.type: Easing.OutQuint
                    }
                },
                Transition {
                    from: "open"
                    to: "closed"
                    SequentialAnimation {
                        id: npSlideCloseAnim
                        NumberAnimation {
                            target: nowPlayingHost
                            property: "y"
                            duration: 340
                            easing.type: nowPlayingHost.dragOffset > 0 ? Easing.OutCubic : Easing.InOutCubic
                        }
                        ScriptAction {
                            script: {
                                nowPlayingHost.dragOffset = 0
                                nowPlayingHost.closing = false
                            }
                        }
                    }
                }
            ]

            Loader {
                id: nowPlayingLoader
                anchors.fill: parent
                active: libraryController.connected && nowPlayingHost.isShown
                sourceComponent: NowPlayingView {
                    isOpen: win.nowPlayingOpen
                    activeTab: win.nowPlayingInitialTab
                    onTabSelected: function(idx) { win.nowPlayingInitialTab = idx }
                    onCloseRequested: win.setNowPlayingOpen(false)
                    onPullOffsetChanged: function(offsetY) {
                        nowPlayingHost.dragging = true
                        nowPlayingHost.dragOffset = Math.max(0, offsetY)
                    }
                    onPullFinished: function(dismiss) {
                        nowPlayingHost.dragging = false
                        if (dismiss)
                            win.setNowPlayingOpen(false)
                        else
                            nowPlayingHost.dragOffset = 0
                    }
                    onOpenAlbumRequested: function(albumId) {
                        win.setNowPlayingOpen(false)
                        win.openAlbum(albumId)
                    }
                    onOpenArtistRequested: function(artistId) {
                        win.setNowPlayingOpen(false)
                        win.openArtist(artistId)
                    }
                }
            }
        }
    }

    // Persistent top-left Cutefish/macOS-style traffic light controls across all views
    WindowControls {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.leftMargin: 15
        anchors.topMargin: 17
        z: 50
        windowActive: win.active
        maximized: win.visibility === Window.Maximized || win.visibility === Window.FullScreen
        onCloseClicked: win.close()
        onMinimizeClicked: win.showMinimized()
        onMaximizeClicked: win.toggleMaximize()
    }

    // Subtle hairline outline when frameless window is unmaximized
    Rectangle {
        anchors.fill: parent
        color: "transparent"
        border.width: win.isWindowed ? 1 : 0
        border.color: Theme.borderSubtle
        z: 55
    }

    // Native compositor edge/corner resize grips for frameless windowed mode
    Item {
        anchors.fill: parent
        visible: win.isWindowed
        z: 60
        readonly property int grip: 6

        MouseArea {
            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
            anchors.leftMargin: parent.grip; anchors.rightMargin: parent.grip; height: parent.grip
            cursorShape: Qt.SizeVerCursor
            onPressed: win.startSystemResize(Qt.TopEdge)
        }
        MouseArea {
            anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
            anchors.leftMargin: parent.grip; anchors.rightMargin: parent.grip; height: parent.grip
            cursorShape: Qt.SizeVerCursor
            onPressed: win.startSystemResize(Qt.BottomEdge)
        }
        MouseArea {
            anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.left: parent.left
            anchors.topMargin: parent.grip; anchors.bottomMargin: parent.grip; width: parent.grip
            cursorShape: Qt.SizeHorCursor
            onPressed: win.startSystemResize(Qt.LeftEdge)
        }
        MouseArea {
            anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.right: parent.right
            anchors.topMargin: parent.grip; anchors.bottomMargin: parent.grip; width: parent.grip
            cursorShape: Qt.SizeHorCursor
            onPressed: win.startSystemResize(Qt.RightEdge)
        }
        MouseArea {
            anchors.left: parent.left; anchors.top: parent.top; width: parent.grip * 2; height: parent.grip * 2
            cursorShape: Qt.SizeFDiagCursor
            onPressed: win.startSystemResize(Qt.TopEdge | Qt.LeftEdge)
        }
        MouseArea {
            anchors.right: parent.right; anchors.top: parent.top; width: parent.grip * 2; height: parent.grip * 2
            cursorShape: Qt.SizeBDiagCursor
            onPressed: win.startSystemResize(Qt.TopEdge | Qt.RightEdge)
        }
        MouseArea {
            anchors.left: parent.left; anchors.bottom: parent.bottom; width: parent.grip * 2; height: parent.grip * 2
            cursorShape: Qt.SizeBDiagCursor
            onPressed: win.startSystemResize(Qt.BottomEdge | Qt.LeftEdge)
        }
        MouseArea {
            anchors.right: parent.right; anchors.bottom: parent.bottom; width: parent.grip * 2; height: parent.grip * 2
            cursorShape: Qt.SizeFDiagCursor
            onPressed: win.startSystemResize(Qt.BottomEdge | Qt.RightEdge)
        }
    }
}
