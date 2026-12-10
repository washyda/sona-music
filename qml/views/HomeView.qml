import QtQuick
import QtQuick.Controls
import YesPlayMusic

Flickable {
    id: root

    signal openAlbumRequested(string albumId)
    signal openArtistRequested(string artistId)
    signal openFavoritesRequested()
    signal openRecordShelfRequested()
    signal openCoverflowRequested()

    contentWidth: width
    contentHeight: mainCol.implicitHeight + 48
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    maximumFlickVelocity: 6500
    flickDeceleration: 2400

    FastWheelScroll { target: root }

    ScrollBar.vertical: ScrollBar {
        policy: ScrollBar.AsNeeded
        width: 6
    }

    Column {
        id: mainCol
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 28
        spacing: 30

        // Hero Greeting & YesPlayMusic signature daily cards
        Column {
            width: parent.width
            spacing: 14

            Row {
                width: parent.width

                Column {
                    spacing: 4
                    width: parent.width - refreshBtn.width

                    Text {
                        text: {
                            const h = new Date().getHours()
                            if (h < 11) return "早安，音乐已就绪"
                            if (h < 18) return "午后漫游"
                            return "夜色听歌时刻"
                        }
                        color: Theme.textPrimary
                        font.pixelSize: 28
                        font.weight: Font.Bold
                    }

                    Text {
                        text: "来自你的 " + (libraryController.serverType.length > 0 ? libraryController.serverType : "Navidrome") + " 私人曲库"
                        textFormat: Text.PlainText
                        color: Theme.textSecondary
                        font.pixelSize: 13
                    }
                }

                Rectangle {
                    id: refreshBtn
                    anchors.verticalCenter: parent.verticalCenter
                    height: 36
                    width: refreshRow.implicitWidth + 24
                    radius: 18
                    color: refreshHover.containsMouse ? Theme.bgCardHover : Theme.bgElevated
                    border.width: 1
                    border.color: Theme.borderSubtle

                    Row {
                        id: refreshRow
                        anchors.centerIn: parent
                        spacing: 7

                        Icon {
                            anchors.verticalCenter: parent.verticalCenter
                            name: "sparkles"
                            size: 14
                            color: Theme.accent
                        }

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "刷新推荐"
                            color: Theme.textPrimary
                            font.pixelSize: 13
                            font.weight: Font.Medium
                        }
                    }

                    MouseArea {
                        id: refreshHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: libraryController.refreshHome()
                    }
                }
            }

            // 3 YesPlayMusic Bento Hero Cards (Private FM / Favorites / Shelf & Coverflow)
            Row {
                width: parent.width
                spacing: 16

                readonly property real cardW: Math.max(200, (width - 32) / 3)

                // Card 1: Private FM (Random Songs Radio)
                Rectangle {
                    width: parent.cardW
                    height: 148
                    radius: Theme.radiusLg
                    antialiasing: true
                    scale: fmHover.pressed ? 0.98 : (fmHover.containsMouse ? 1.018 : 1.0)
                    Behavior on scale { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: Theme.accent }
                        GradientStop { position: 1.0; color: Qt.darker(Theme.accent, 1.35) }
                    }

                    // Inset floating rounded jacket art
                    RoundedImage {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.rightMargin: 18
                        width: 112
                        height: 112
                        radius: 14
                        rotation: fmHover.containsMouse ? 4 : 7
                        imageOpacity: 0.42
                        bgColor: Qt.rgba(1, 1, 1, 0.10)
                        fallbackIcon: ""
                        id: fmBgCover
                        property int modelEpoch: 0
                        Connections {
                            target: libraryController.randomSongs
                            function onModelReset() { fmBgCover.modelEpoch += 1 }
                            function onDataChanged() { fmBgCover.modelEpoch += 1 }
                        }
                        source: {
                            if (fmBgCover.modelEpoch >= 0 && libraryController.randomSongs.count > 0) {
                                const t = libraryController.randomSongs.get(0)
                                if (t && t.coverArtId)
                                    return "image://cover/" + encodeURIComponent(t.coverArtId) + "?size=320"
                            }
                            return ""
                        }
                        sourceSizeWidth: 320
                        Behavior on rotation { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
                    }

                    Column {
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.right: parent.right
                        anchors.margins: 20
                        spacing: 6

                        Row {
                            spacing: 6
                            Icon { name: "radio"; size: 15; color: "#FFFFFF"; anchors.verticalCenter: parent.verticalCenter }
                            Text { text: "PRIVATE FM"; color: Qt.rgba(1, 1, 1, 0.8); font.pixelSize: 11; font.weight: Font.Bold; font.letterSpacing: 1.1 }
                        }

                        Text {
                            text: "私人漫游电台"
                            color: "#FFFFFF"
                            font.pixelSize: 21
                            font.weight: Font.Bold
                        }

                        Text {
                            width: parent.width - 52
                            text: libraryController.randomSongs.count > 0
                                ? ("即刻连播 " + libraryController.randomSongs.count + " 首曲库随机精选")
                                : "从 Navidrome 获取随机好歌"
                            color: Qt.rgba(1, 1, 1, 0.85)
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                    }

                    Rectangle {
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.margins: 16
                        width: 40
                        height: 40
                        radius: 20
                        color: Qt.rgba(1, 1, 1, fmHover.containsMouse ? 0.34 : 0.22)

                        Icon {
                            anchors.centerIn: parent
                            anchors.horizontalCenterOffset: 1
                            name: "play"
                            size: 16
                            color: "#FFFFFF"
                        }
                    }

                    MouseArea {
                        id: fmHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (libraryController.randomSongs.count > 0)
                                playerController.playShuffledFromModel(libraryController.randomSongs)
                            else
                                libraryController.refreshRandomSongs()
                        }
                    }
                }

                // Card 2: Liked Music
                Rectangle {
                    width: parent.cardW
                    height: 148
                    radius: Theme.radiusLg
                    antialiasing: true
                    color: Theme.bgCard
                    border.width: 1
                    border.color: favCardHover.containsMouse ? Theme.accentBorder : Theme.borderSubtle
                    scale: favCardHover.pressed ? 0.98 : (favCardHover.containsMouse ? 1.018 : 1.0)
                    Behavior on scale { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                    Behavior on border.color { ColorAnimation { duration: 140 } }

                    Column {
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.right: parent.right
                        anchors.margins: 20
                        spacing: 6

                        Row {
                            spacing: 6
                            Icon { name: "heart-filled"; size: 15; color: Theme.heartColor; anchors.verticalCenter: parent.verticalCenter }
                            Text { text: "FAVORITES"; color: Theme.textMuted; font.pixelSize: 11; font.weight: Font.Bold; font.letterSpacing: 1.1 }
                        }

                        Text {
                            text: "我喜欢的音乐"
                            color: Theme.textPrimary
                            font.pixelSize: 21
                            font.weight: Font.Bold
                        }

                        Text {
                            text: libraryController.starredSongs.count > 0
                                ? (libraryController.starredSongs.count + " 首红心单曲 · " + libraryController.starredAlbums.count + " 张专辑")
                                : "查看你在 Navidrome 收藏的作品"
                            color: Theme.textSecondary
                            font.pixelSize: 12
                        }
                    }

                    Row {
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.margins: 16
                        spacing: 8

                        Rectangle {
                            width: 40
                            height: 40
                            radius: 20
                            color: favPlayHover.containsMouse ? Theme.accentSoft : Theme.accent

                            Icon {
                                anchors.centerIn: parent
                                anchors.horizontalCenterOffset: 1
                                name: "play"
                                size: 16
                                color: "#FFFFFF"
                            }

                            MouseArea {
                                id: favPlayHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: function(mouse) {
                                    mouse.accepted = true
                                    if (libraryController.starredSongs.count > 0)
                                        playerController.playFromModel(libraryController.starredSongs, 0)
                                    else
                                        root.openFavoritesRequested()
                                }
                            }
                        }
                    }

                    MouseArea {
                        id: favCardHover
                        anchors.fill: parent
                        z: -1
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.openFavoritesRequested()
                    }
                }

                // Card 3: Coverflow / Shelf quick launch
                Rectangle {
                    width: parent.cardW
                    height: 148
                    radius: Theme.radiusLg
                    antialiasing: true
                    color: Theme.bgCard
                    border.width: 1
                    border.color: shelfCardHover.containsMouse ? Theme.accentBorder : Theme.borderSubtle
                    scale: shelfCardHover.pressed ? 0.98 : (shelfCardHover.containsMouse ? 1.018 : 1.0)
                    Behavior on scale { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                    Behavior on border.color { ColorAnimation { duration: 140 } }

                    Column {
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.right: parent.right
                        anchors.margins: 20
                        spacing: 6

                        Row {
                            spacing: 6
                            Icon { name: "disc"; size: 15; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
                            Text { text: "3D COVERFLOW"; color: Theme.textMuted; font.pixelSize: 11; font.weight: Font.Bold; font.letterSpacing: 1.1 }
                        }

                        Text {
                            text: "沉浸唱片墙"
                            color: Theme.textPrimary
                            font.pixelSize: 21
                            font.weight: Font.Bold
                        }

                        Text {
                            text: "书脊唱片架浏览 · 3D Coverflow 翻阅"
                            color: Theme.textSecondary
                            font.pixelSize: 12
                        }
                    }

                    Row {
                        anchors.left: parent.left
                        anchors.bottom: parent.bottom
                        anchors.margins: 18
                        spacing: 8

                        Rectangle {
                            height: 30
                            width: 82
                            radius: 15
                            color: shelfBtnHover.containsMouse ? Theme.accent : Theme.bgElevated

                            Text {
                                anchors.centerIn: parent
                                text: "进入唱片架"
                                color: shelfBtnHover.containsMouse ? "#FFFFFF" : Theme.textPrimary
                                font.pixelSize: 12
                                font.weight: Font.Medium
                            }

                            MouseArea {
                                id: shelfBtnHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: function(mouse) {
                                    mouse.accepted = true
                                    root.openRecordShelfRequested()
                                }
                            }
                        }
                    }

                    MouseArea {
                        id: shelfCardHover
                        anchors.fill: parent
                        z: -1
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.openCoverflowRequested()
                    }
                }
            }
        }

        // Section 1: Frequent Albums
        Column {
            width: parent.width
            spacing: 14
            visible: libraryController.frequentAlbums.count > 0

            Text {
                text: "高频重温专辑"
                color: Theme.textPrimary
                font.pixelSize: 20
                font.weight: Font.Bold
            }

            ListView {
                width: parent.width
                height: 252
                orientation: ListView.Horizontal
                spacing: 18
                leftMargin: 8
                rightMargin: 8
                cacheBuffer: 400
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: libraryController.frequentAlbums

                delegate: Item {
                    id: freqItem
                    required property string albumId
                    required property string name
                    required property string artist
                    required property string coverArtId
                    required property int year
                    required property bool starred

                    width: 174
                    height: 248

                    AlbumCard {
                        y: 10
                        cardWidth: 174
                        albumId: freqItem.albumId
                        title: freqItem.name
                        subtitle: freqItem.artist
                        coverArtId: freqItem.coverArtId
                        year: freqItem.year
                        starred: freqItem.starred

                        onClicked: root.openAlbumRequested(freqItem.albumId)
                        onPlayClicked: playerController.playAlbum(freqItem.albumId)
                        onStarClicked: libraryController.toggleStarAlbum(freqItem.albumId)
                    }
                }
            }
        }

        // Section 2: Newest Albums
        Column {
            width: parent.width
            spacing: 14
            visible: libraryController.newestAlbums.count > 0

            Text {
                text: "最新入库"
                color: Theme.textPrimary
                font.pixelSize: 20
                font.weight: Font.Bold
            }

            ListView {
                width: parent.width
                height: 252
                orientation: ListView.Horizontal
                spacing: 18
                leftMargin: 8
                rightMargin: 8
                cacheBuffer: 400
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: libraryController.newestAlbums

                delegate: Item {
                    id: newItem
                    required property string albumId
                    required property string name
                    required property string artist
                    required property string coverArtId
                    required property int year
                    required property bool starred

                    width: 174
                    height: 248

                    AlbumCard {
                        y: 10
                        cardWidth: 174
                        albumId: newItem.albumId
                        title: newItem.name
                        subtitle: newItem.artist
                        coverArtId: newItem.coverArtId
                        year: newItem.year
                        starred: newItem.starred

                        onClicked: root.openAlbumRequested(newItem.albumId)
                        onPlayClicked: playerController.playAlbum(newItem.albumId)
                        onStarClicked: libraryController.toggleStarAlbum(newItem.albumId)
                    }
                }
            }
        }

        // Section 3: Random Discovery Albums
        Column {
            width: parent.width
            spacing: 14
            visible: libraryController.randomAlbums.count > 0

            Text {
                text: "随机宝藏专辑"
                color: Theme.textPrimary
                font.pixelSize: 20
                font.weight: Font.Bold
            }

            ListView {
                width: parent.width
                height: 252
                orientation: ListView.Horizontal
                spacing: 18
                leftMargin: 8
                rightMargin: 8
                cacheBuffer: 400
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: libraryController.randomAlbums

                delegate: Item {
                    id: randAlbItem
                    required property string albumId
                    required property string name
                    required property string artist
                    required property string coverArtId
                    required property int year
                    required property bool starred

                    width: 174
                    height: 248

                    AlbumCard {
                        y: 10
                        cardWidth: 174
                        albumId: randAlbItem.albumId
                        title: randAlbItem.name
                        subtitle: randAlbItem.artist
                        coverArtId: randAlbItem.coverArtId
                        year: randAlbItem.year
                        starred: randAlbItem.starred

                        onClicked: root.openAlbumRequested(randAlbItem.albumId)
                        onPlayClicked: playerController.playAlbum(randAlbItem.albumId)
                        onStarClicked: libraryController.toggleStarAlbum(randAlbItem.albumId)
                    }
                }
            }
        }

        // Section 4: Random Songs Quick Picks
        Column {
            width: parent.width
            spacing: 12
            visible: libraryController.randomSongs.count > 0

            Row {
                width: parent.width

                Text {
                    text: "随机单曲推荐"
                    color: Theme.textPrimary
                    font.pixelSize: 20
                    font.weight: Font.Bold
                    width: parent.width - shuffleAllBtn.width
                }

                Rectangle {
                    id: shuffleAllBtn
                    height: 32
                    width: 106
                    radius: 16
                    color: shufHover.containsMouse ? Theme.accentSoft : Theme.accentBg

                    Row {
                        anchors.centerIn: parent
                        spacing: 6
                        Icon { name: "shuffle"; size: 13; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
                        Text { text: "全部随机"; color: Theme.accent; font.pixelSize: 12; font.weight: Font.DemiBold }
                    }

                    MouseArea {
                        id: shufHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: playerController.playShuffledFromModel(libraryController.randomSongs)
                    }
                }
            }

            Column {
                width: parent.width
                spacing: 4

                Repeater {
                    model: libraryController.randomSongs

                    delegate: Item {
                        id: randSongItem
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

                        width: parent.width
                        height: randSongItem.index < 12 ? 56 : 0
                        visible: randSongItem.index < 12

                        Loader {
                            anchors.fill: parent
                            active: randSongItem.index < 12
                            sourceComponent: TrackRow {
                                rowIndex: randSongItem.index
                                trackId: randSongItem.trackId
                                title: randSongItem.title
                                artist: randSongItem.artist
                                artistId: randSongItem.artistId
                                album: randSongItem.album
                                albumId: randSongItem.albumId
                                coverArtId: randSongItem.coverArtId
                                durationText: randSongItem.durationText
                                audioBadge: randSongItem.audioBadge
                                starred: randSongItem.starred

                                onPlayRequested: playerController.playFromModel(libraryController.randomSongs, randSongItem.index)
                                onStarRequested: libraryController.toggleStarSong(randSongItem.trackId)
                                onAlbumClicked: if (randSongItem.albumId) root.openAlbumRequested(randSongItem.albumId)
                                onArtistClicked: if (randSongItem.artistId) root.openArtistRequested(randSongItem.artistId)
                            }
                        }
                    }
                }
            }
        }
    }
}
