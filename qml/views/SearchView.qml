import QtQuick
import QtQuick.Controls
import YesPlayMusic

Flickable {
    id: root

    signal openAlbumRequested(string albumId)
    signal openArtistRequested(string artistId)

    contentWidth: width
    contentHeight: searchCol.implicitHeight + 48
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    maximumFlickVelocity: 6500
    flickDeceleration: 2400

    FastWheelScroll { target: root }

    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 6 }

    Column {
        id: searchCol
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 28
        spacing: 28

        // Header
        Column {
            width: parent.width
            spacing: 4

            Text {
                width: parent.width
                elide: Text.ElideRight
                text: libraryController.searchQuery.trim().length > 0
                    ? ("搜索 “" + libraryController.searchQuery.trim() + "”")
                    : "全局曲库搜索"
                textFormat: Text.PlainText
                color: Theme.textPrimary
                font.pixelSize: 26
                font.weight: Font.Bold
            }

            Text {
                width: parent.width
                elide: Text.ElideRight
                text: (libraryController.searching || libraryController.searchPending)
                    ? "正在检索曲库..."
                    : (libraryController.searchError.length > 0
                        ? libraryController.searchError
                        : ("找到 " + libraryController.searchArtists.count + " 位艺术家 · "
                            + libraryController.searchAlbums.count + " 张专辑 · "
                            + libraryController.searchSongs.count + " 首单曲"))
                textFormat: Text.PlainText
                color: libraryController.searchError.length > 0 ? Theme.dangerColor : Theme.textSecondary
                font.pixelSize: 13
            }
        }

        // Empty State
        Rectangle {
            visible: !libraryController.searching
                && !libraryController.searchPending
                && libraryController.searchError.length === 0
                && libraryController.searchQuery.trim().length > 0
                && libraryController.searchArtists.count === 0
                && libraryController.searchAlbums.count === 0
                && libraryController.searchSongs.count === 0
            width: parent.width
            height: 160
            radius: Theme.radiusLg
            color: Theme.bgElevated
            border.width: 1
            border.color: Theme.borderSubtle

            Column {
                anchors.centerIn: parent
                spacing: 8

                Icon {
                    anchors.horizontalCenter: parent.horizontalCenter
                    name: "search"
                    size: 28
                    color: Theme.textMuted
                }

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "没有找到匹配的歌曲、专辑或艺术家"
                    color: Theme.textSecondary
                    font.pixelSize: 14
                }
            }
        }

        // Artists Row
        Column {
            width: parent.width
            spacing: 12
            visible: libraryController.searchArtists.count > 0

            Text {
                text: "艺术家"
                color: Theme.textPrimary
                font.pixelSize: 19
                font.weight: Font.Bold
            }

            Flow {
                width: parent.width
                spacing: 14

                Repeater {
                    model: libraryController.searchArtists

                    delegate: Rectangle {
                        id: artCard
                        required property string artistId
                        required property string name
                        required property string coverArtId
                        required property int albumCount
                        required property string initial

                        width: 210
                        height: 68
                        radius: Theme.radiusMd
                        color: artHover.containsMouse ? Theme.bgCardHover : Theme.bgCard
                        border.width: 1
                        border.color: artHover.containsMouse ? Theme.accentBorder : Theme.borderSubtle

                        Row {
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 12

                            RoundedImage {
                                width: 46
                                height: 46
                                radius: 23
                                source: artCard.coverArtId.length > 0
                                    ? ("image://cover/" + encodeURIComponent(artCard.coverArtId) + "?size=128")
                                    : ""
                                sourceSizeWidth: 128
                                fallbackText: artCard.initial
                                borderWidth: 1
                                borderColor: Theme.borderSubtle
                            }

                            Column {
                                anchors.verticalCenter: parent.verticalCenter
                                width: parent.width - 62
                                spacing: 2

                                Text {
                                    width: parent.width
                                    text: artCard.name
                                    textFormat: Text.PlainText
                                    color: Theme.textPrimary
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                }

                                Text {
                                    text: artCard.albumCount > 0
                                        ? (artCard.albumCount + " 张专辑")
                                        : "艺术家"
                                    color: Theme.textMuted
                                    font.pixelSize: 12
                                }
                            }
                        }

                        MouseArea {
                            id: artHover
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.openArtistRequested(artCard.artistId)
                        }
                    }
                }
            }
        }

        // Albums Section
        Column {
            width: parent.width
            spacing: 14
            visible: libraryController.searchAlbums.count > 0

            Text {
                text: "专辑"
                color: Theme.textPrimary
                font.pixelSize: 19
                font.weight: Font.Bold
            }

            Flow {
                width: parent.width
                spacing: 18

                Repeater {
                    model: libraryController.searchAlbums

                    delegate: Item {
                        required property string albumId
                        required property string name
                        required property string artist
                        required property string coverArtId
                        required property int year
                        required property bool starred

                        width: 174
                        height: 230

                        AlbumCard {
                            cardWidth: 174
                            albumId: parent.albumId
                            title: parent.name
                            subtitle: parent.artist
                            coverArtId: parent.coverArtId
                            year: parent.year
                            starred: parent.starred

                            onClicked: root.openAlbumRequested(parent.albumId)
                            onPlayClicked: playerController.playAlbum(parent.albumId)
                            onStarClicked: libraryController.toggleStarAlbum(parent.albumId)
                        }
                    }
                }
            }
        }

        // Songs Section
        Column {
            width: parent.width
            spacing: 4
            visible: libraryController.searchSongs.count > 0

            Text {
                text: "单曲"
                color: Theme.textPrimary
                font.pixelSize: 19
                font.weight: Font.Bold
                bottomPadding: 8
            }

            Repeater {
                model: libraryController.searchSongs

                delegate: Item {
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
                    height: 56

                    TrackRow {
                        anchors.fill: parent
                        rowIndex: parent.index
                        trackId: parent.trackId
                        title: parent.title
                        artist: parent.artist
                        artistId: parent.artistId
                        album: parent.album
                        albumId: parent.albumId
                        coverArtId: parent.coverArtId
                        durationText: parent.durationText
                        audioBadge: parent.audioBadge
                        starred: parent.starred

                        onPlayRequested: playerController.playFromModel(libraryController.searchSongs, parent.index)
                        onStarRequested: libraryController.toggleStarSong(parent.trackId)
                        onAlbumClicked: root.openAlbumRequested(parent.albumId)
                        onArtistClicked: root.openArtistRequested(parent.artistId)
                    }
                }
            }
        }
    }
}
