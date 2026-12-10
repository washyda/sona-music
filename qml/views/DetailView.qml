import QtQuick
import QtQuick.Controls
import YesPlayMusic

ListView {
    id: root

    signal openAlbumRequested(string albumId)
    signal openArtistRequested(string artistId)

    property bool bioExpanded: false
    property string lastDetailKey: ""

    Connections {
        target: libraryController
        function onDetailChanged() {
            const key = libraryController.detailKind + ":" + libraryController.detailId
            if (key !== root.lastDetailKey) {
                root.lastDetailKey = key
                root.bioExpanded = false
                root.positionViewAtBeginning()
            }
        }
    }

    clip: true
    spacing: 4
    leftMargin: 28
    rightMargin: 28
    topMargin: 28
    bottomMargin: 32
    boundsBehavior: Flickable.StopAtBounds
    maximumFlickVelocity: 6500
    flickDeceleration: 2400
    cacheBuffer: 320
    model: libraryController.detailTracks

    FastWheelScroll { target: root }
    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 6 }

    header: Column {
        width: root.width - 56
        spacing: 20
        bottomPadding: 14

        // Hero Header
        Row {
            width: parent.width
            spacing: 26

            RoundedImage {
                width: 210
                height: 210
                radius: libraryController.detailKind === "artist" ? 105 : Theme.radiusLg
                source: libraryController.detailCoverId.length > 0
                    ? ("image://cover/" + encodeURIComponent(libraryController.detailCoverId) + "?size=512")
                    : ""
                sourceSizeWidth: 512
                cacheImage: false
                fallbackIcon: libraryController.detailKind === "artist" ? "mic" : "disc"
                fallbackIconSize: 56
                bgColor: Theme.bgCard
                borderWidth: 1
                borderColor: Theme.borderSubtle
            }

            Column {
                width: Math.max(240, parent.width - 236)
                anchors.verticalCenter: parent.verticalCenter
                spacing: 10

                Rectangle {
                    height: 22
                    width: kindText.implicitWidth + 16
                    radius: 11
                    color: Theme.accentBg

                    Text {
                        id: kindText
                        anchors.centerIn: parent
                        text: {
                            if (libraryController.detailKind === "album") return "ALBUM"
                            if (libraryController.detailKind === "artist") return "ARTIST"
                            return "PLAYLIST"
                        }
                        color: Theme.accent
                        font.pixelSize: 10
                        font.weight: Font.Bold
                        font.letterSpacing: 1.0
                    }
                }

                Text {
                    width: parent.width
                    text: libraryController.detailTitle.length > 0 ? libraryController.detailTitle : "加载中..."
                    textFormat: Text.PlainText
                    color: Theme.textPrimary
                    font.pixelSize: 30
                    font.weight: Font.Bold
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }

                Text {
                    width: parent.width
                    visible: libraryController.detailSubtitle.length > 0
                    text: libraryController.detailSubtitle
                    textFormat: Text.PlainText
                    color: Theme.textSecondary
                    font.pixelSize: 14
                    font.weight: Font.Medium
                    elide: Text.ElideRight
                }

                Text {
                    id: bioText
                    width: parent.width
                    visible: libraryController.detailBio.length > 0
                    text: libraryController.detailBio
                    textFormat: Text.PlainText
                    color: Theme.textMuted
                    font.pixelSize: 13
                    wrapMode: Text.Wrap
                    maximumLineCount: root.bioExpanded ? 20 : 3
                    elide: Text.ElideRight

                    MouseArea {
                        anchors.fill: parent
                        enabled: bioText.truncated || root.bioExpanded
                        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                        onClicked: root.bioExpanded = !root.bioExpanded
                    }
                }

                Item { width: 1; height: 4 }

                Row {
                    readonly property bool hasTopTracks: libraryController.detailTracks.count > 0
                    readonly property bool canPlayFallbackAlbum: !hasTopTracks
                        && libraryController.detailKind === "artist"
                        && libraryController.detailAlbums.count > 0
                    readonly property bool canPlay: !libraryController.detailLoading && (hasTopTracks || canPlayFallbackAlbum)
                    readonly property bool canStar: !libraryController.detailLoading && libraryController.detailError.length === 0 && libraryController.detailId.length > 0
                    spacing: 12

                    Rectangle {
                        height: 40
                        width: 122
                        radius: 20
                        opacity: parent.canPlay ? 1.0 : 0.45
                        color: (parent.canPlay && playAllHover.containsMouse) ? Theme.accentSoft : Theme.accent
                        scale: (parent.canPlay && playAllHover.pressed) ? 0.94 : 1.0
                        Behavior on scale { NumberAnimation { duration: 90 } }

                        Row {
                            anchors.centerIn: parent
                            spacing: 7
                            Icon { name: "play"; size: 15; color: "#FFFFFF"; anchors.verticalCenter: parent.verticalCenter }
                            Text { text: "播放全部"; color: "#FFFFFF"; font.pixelSize: 13; font.weight: Font.DemiBold }
                        }

                        MouseArea {
                            id: playAllHover
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: parent.parent.canPlay
                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: {
                                if (parent.parent.hasTopTracks)
                                    playerController.playFromModel(libraryController.detailTracks, 0)
                                else if (parent.parent.canPlayFallbackAlbum)
                                    playerController.playAlbum(libraryController.detailAlbums.albumIdAt(0))
                            }
                        }
                    }

                    Rectangle {
                        height: 40
                        width: 112
                        radius: 20
                        opacity: parent.canPlay ? 1.0 : 0.45
                        color: (parent.canPlay && shufHover.containsMouse) ? Theme.bgCardHover : Theme.bgElevated
                        border.width: 1
                        border.color: Theme.borderSubtle
                        scale: (parent.canPlay && shufHover.pressed) ? 0.94 : 1.0
                        Behavior on scale { NumberAnimation { duration: 90 } }

                        Row {
                            anchors.centerIn: parent
                            spacing: 6
                            Icon { name: "shuffle"; size: 14; color: Theme.textPrimary; anchors.verticalCenter: parent.verticalCenter }
                            Text { text: "随机"; color: Theme.textPrimary; font.pixelSize: 13; font.weight: Font.Medium }
                        }

                        MouseArea {
                            id: shufHover
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: parent.parent.canPlay
                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: {
                                if (parent.parent.hasTopTracks) {
                                    playerController.playShuffledFromModel(libraryController.detailTracks)
                                } else if (parent.parent.canPlayFallbackAlbum) {
                                    const pick = Math.floor(Math.random() * libraryController.detailAlbums.count)
                                    playerController.playAlbum(libraryController.detailAlbums.albumIdAt(pick))
                                }
                            }
                        }
                    }

                    Rectangle {
                        visible: libraryController.detailKind === "album" || libraryController.detailKind === "artist"
                        width: 40
                        height: 40
                        radius: 20
                        opacity: parent.canStar ? 1.0 : 0.45
                        color: (parent.canStar && starHover.containsMouse) ? Theme.bgCardHover : Theme.bgElevated
                        border.width: 1
                        border.color: Theme.borderSubtle
                        scale: (parent.canStar && starHover.pressed) ? 0.90 : 1.0
                        Behavior on scale { NumberAnimation { duration: 90 } }

                        Icon {
                            anchors.centerIn: parent
                            name: libraryController.detailStarred ? "heart-filled" : "heart"
                            size: 17
                            color: libraryController.detailStarred ? Theme.heartColor : Theme.textSecondary
                        }

                        MouseArea {
                            id: starHover
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: parent.parent.canStar
                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: {
                                if (libraryController.detailKind === "album")
                                    libraryController.toggleStarAlbum(libraryController.detailId)
                                else if (libraryController.detailKind === "artist")
                                    libraryController.toggleStarArtist(libraryController.detailId)
                            }
                        }
                    }
                }
            }
        }

        Row {
            visible: !libraryController.detailLoading && libraryController.detailError.length > 0
            width: parent.width
            spacing: 12

            Text {
                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(0, Math.min(implicitWidth, parent.width - retryDetailBtn.width - 12))
                text: libraryController.detailError
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                maximumLineCount: 3
                elide: Text.ElideRight
                color: Theme.dangerColor
                font.pixelSize: 13
            }

            Rectangle {
                id: retryDetailBtn
                anchors.verticalCenter: parent.verticalCenter
                height: 30
                width: 72
                radius: 15
                color: retryDetailMouse.containsMouse ? Theme.bgCardHover : Theme.bgElevated
                border.width: 1
                border.color: Theme.borderSubtle

                Text {
                    anchors.centerIn: parent
                    text: "重试"
                    color: Theme.textPrimary
                    font.pixelSize: 12
                }

                MouseArea {
                    id: retryDetailMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: libraryController.retryDetail()
                }
            }
        }

        Text {
            visible: libraryController.detailLoading
            text: "正在从 Navidrome 加载曲目..."
            color: Theme.textMuted
            font.pixelSize: 13
        }

        Text {
            visible: libraryController.detailKind === "artist" && libraryController.detailTracks.count > 0
            text: "热门单曲"
            color: Theme.textPrimary
            font.pixelSize: 19
            font.weight: Font.Bold
        }
    }

    delegate: Item {
        id: detailTrackItem
        required property int index
        required property string trackId
        required property string title
        required property string artist
        required property string artistId
        required property string album
        required property string albumId
        required property string coverArtId
        required property string durationText
        required property int trackNumber
        required property string audioBadge
        required property bool starred

        width: root.width - 56
        height: 56

        TrackRow {
            anchors.fill: parent
            rowIndex: detailTrackItem.index
            trackId: detailTrackItem.trackId
            title: detailTrackItem.title
            artist: detailTrackItem.artist
            artistId: detailTrackItem.artistId
            album: detailTrackItem.album
            albumId: detailTrackItem.albumId
            coverArtId: detailTrackItem.coverArtId
            durationText: detailTrackItem.durationText
            trackNumber: libraryController.detailKind === "album" ? detailTrackItem.trackNumber : (detailTrackItem.index + 1)
            audioBadge: detailTrackItem.audioBadge
            starred: detailTrackItem.starred
            showCover: libraryController.detailKind !== "album"
            showAlbum: libraryController.detailKind !== "album"

            onPlayRequested: playerController.playFromModel(libraryController.detailTracks, detailTrackItem.index)
            onStarRequested: libraryController.toggleStarSong(detailTrackItem.trackId)
            onAlbumClicked: root.openAlbumRequested(detailTrackItem.albumId)
            onArtistClicked: root.openArtistRequested(detailTrackItem.artistId)
        }
    }

    footer: Column {
        width: root.width - 56
        spacing: 14
        topPadding: visible ? 24 : 0
        visible: libraryController.detailKind === "artist" && libraryController.detailAlbums.count > 0
        height: visible ? implicitHeight : 0

        Text {
            text: "全部专辑"
            color: Theme.textPrimary
            font.pixelSize: 19
            font.weight: Font.Bold
        }

        GridView {
            id: artistAlbumGrid
            readonly property int columns: Math.max(1, Math.floor((width - 8 + 18) / 192))
            readonly property int rowCount: Math.ceil(libraryController.detailAlbums.count / columns)
            readonly property int fullHeight: rowCount * cellHeight + topMargin
            readonly property int maxViewportHeight: Math.max(496, root.height - 160)
            width: parent.width
            height: Math.min(fullHeight, maxViewportHeight)
            topMargin: 8
            leftMargin: 4
            rightMargin: 4
            cellWidth: Math.max(1, Math.floor((width - 8) / columns))
            cellHeight: 248
            boundsBehavior: Flickable.StopAtBounds
            interactive: fullHeight > maxViewportHeight
            clip: true
            model: libraryController.detailAlbums

            FastWheelScroll { target: artistAlbumGrid; enabled: artistAlbumGrid.interactive }
            ScrollBar.vertical: ScrollBar { policy: artistAlbumGrid.interactive ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff; width: 6 }

            delegate: Item {
                id: dAlbItem
                required property string albumId
                required property string name
                required property string artist
                required property string coverArtId
                required property int year
                required property bool starred

                width: artistAlbumGrid.cellWidth
                height: artistAlbumGrid.cellHeight

                AlbumCard {
                    anchors.horizontalCenter: parent.horizontalCenter
                    cardWidth: 174
                    albumId: dAlbItem.albumId
                    title: dAlbItem.name
                    subtitle: dAlbItem.year > 0 ? dAlbItem.year.toString() : dAlbItem.artist
                    coverArtId: dAlbItem.coverArtId
                    year: dAlbItem.year
                    starred: dAlbItem.starred

                    onClicked: root.openAlbumRequested(dAlbItem.albumId)
                    onPlayClicked: playerController.playAlbum(dAlbItem.albumId)
                    onStarClicked: libraryController.toggleStarAlbum(dAlbItem.albumId)
                }
            }
        }
    }
}
