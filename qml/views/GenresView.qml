import QtQuick
import QtQuick.Controls
import YesPlayMusic

Item {
    id: root

    signal genreSelected(string genreName)

    Column {
        anchors.fill: parent
        anchors.margins: 28
        anchors.bottomMargin: 0
        spacing: 14

        Column {
            width: parent.width
            spacing: 4

            Text {
                text: "音乐曲风"
                color: Theme.textPrimary
                font.pixelSize: 26
                font.weight: Font.Bold
            }

            Row {
                width: parent.width
                spacing: 12

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.max(0, Math.min(implicitWidth, parent.width - (retryGenreBtn.visible ? retryGenreBtn.width + 12 : 0)))
                    elide: Text.ElideRight
                    text: libraryController.genres.count > 0
                        ? ("共收录 " + libraryController.genres.count + " 种风格标签 · 点击按曲风浏览唱片")
                        : (libraryController.genresLoading
                            ? "正在同步曲风标签..."
                            : (libraryController.genresError.length > 0
                                ? libraryController.genresError
                                : "曲库暂无曲风标签"))
                    textFormat: Text.PlainText
                    color: libraryController.genresError.length > 0 ? Theme.dangerColor : Theme.textSecondary
                    font.pixelSize: 13
                }

                Rectangle {
                    id: retryGenreBtn
                    visible: !libraryController.genresLoading && libraryController.genresError.length > 0
                    height: 26
                    width: 60
                    radius: 13
                    color: retryGenreMouse.containsMouse ? Theme.bgCardHover : Theme.bgElevated
                    border.width: 1
                    border.color: Theme.borderSubtle

                    Text {
                        anchors.centerIn: parent
                        text: "重试"
                        color: Theme.textPrimary
                        font.pixelSize: 12
                    }

                    MouseArea {
                        id: retryGenreMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: libraryController.ensureGenresLoaded()
                    }
                }
            }
        }

        GridView {
            id: genreGrid
            width: parent.width
            height: parent.height - y
            clip: true
            topMargin: 8
            leftMargin: 6
            rightMargin: 6
            bottomMargin: 20
            boundsBehavior: Flickable.StopAtBounds
            maximumFlickVelocity: 6500
            flickDeceleration: 2400
            cacheBuffer: 260

            readonly property int columns: Math.max(2, Math.floor((width - 12) / 220))
            cellWidth: Math.max(1, Math.floor((width - 12) / columns))
            cellHeight: 112
            model: libraryController.genres

            FastWheelScroll { target: genreGrid }
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 6 }

            delegate: Item {
                id: genreCell
                required property string name
                required property int songCount
                required property int albumCount
                required property color accentColor

                readonly property bool hovered: genreHover.containsMouse

                width: genreGrid.cellWidth
                height: genreGrid.cellHeight
                z: hovered ? 2 : 0

                Rectangle {
                    anchors.fill: parent
                    anchors.margins: 7
                    radius: Theme.radiusLg
                    antialiasing: true
                    border.width: genreCell.hovered ? 1.5 : 0
                    border.color: Qt.rgba(1, 1, 1, 0.35)
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: genreCell.accentColor }
                        GradientStop { position: 1.0; color: Qt.darker(genreCell.accentColor, 1.38) }
                    }
                    scale: genreHover.pressed ? 0.975 : (genreCell.hovered ? 1.018 : 1.0)

                    transform: Translate {
                        y: genreCell.hovered ? -3 : 0
                        Behavior on y { NumberAnimation { duration: 170; easing.type: Easing.OutCubic } }
                    }

                    Behavior on scale { NumberAnimation { duration: 170; easing.type: Easing.OutCubic } }

                    // Inset geometric badge well inside rounded card bounds
                    Rectangle {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.rightMargin: 16
                        width: 54
                        height: 54
                        radius: 27
                        color: Qt.rgba(1, 1, 1, 0.14)

                        Icon {
                            anchors.centerIn: parent
                            name: "tags"
                            size: 22
                            color: "#FFFFFF"
                            iconOpacity: 0.78
                        }
                    }

                    Column {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.margins: 18
                        spacing: 6

                        Text {
                            width: parent.width - 68
                            text: genreCell.name
                            textFormat: Text.PlainText
                            color: "#FFFFFF"
                            font.pixelSize: 18
                            font.weight: Font.Bold
                            elide: Text.ElideRight
                        }

                        Text {
                            text: (genreCell.albumCount > 0 ? (genreCell.albumCount + " 张专辑 · ") : "") + genreCell.songCount + " 首曲目"
                            color: Qt.rgba(1, 1, 1, 0.88)
                            font.pixelSize: 12
                            font.weight: Font.Medium
                        }
                    }

                    MouseArea {
                        id: genreHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            libraryController.filterAlbumsByGenre(genreCell.name)
                            root.genreSelected(genreCell.name)
                        }
                    }
                }
            }
        }
    }
}
