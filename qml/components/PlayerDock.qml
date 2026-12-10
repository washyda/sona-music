import QtQuick
import YesPlayMusic

Rectangle {
    id: root

    signal openNowPlaying()
    signal openQueue()
    signal openAlbumRequested(string albumId)
    signal openArtistRequested(string artistId)

    height: Theme.dockHeight
    color: Theme.bgDock

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 1
        color: Theme.borderSubtle
    }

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

    Connections {
        target: playerController
        function onTrackChanged() {
            seekDrag.dragTrackId = ""
        }
    }

    Item {
        id: seekStrip
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.topMargin: -4
        height: 10
        z: 5

        readonly property bool draggingSameTrack: seekDrag.pressed
            && seekDrag.dragTrackId.length > 0
            && seekDrag.dragTrackId === playerController.currentTrackId
        readonly property real displayFraction: draggingSameTrack
            ? Math.max(0, Math.min(1, seekDrag.mouseX / Math.max(1, width)))
            : playerController.progress

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            height: seekDrag.containsMouse || seekDrag.pressed ? 4 : 2.5
            color: Theme.borderSubtle

            Behavior on height { NumberAnimation { duration: 110 } }

            Rectangle {
                height: parent.height
                width: parent.width * seekStrip.displayFraction
                color: Theme.accent
            }
        }

        Rectangle {
            visible: playerController.hasTrack && (seekDrag.containsMouse || seekDrag.pressed)
            x: Math.max(0, Math.min(parent.width - width, parent.width * seekStrip.displayFraction - width / 2))
            anchors.verticalCenter: parent.verticalCenter
            width: 12
            height: 12
            radius: 6
            color: Theme.accent
            border.width: 2
            border.color: "#FFFFFF"
        }

        MouseArea {
            id: seekDrag
            property string dragTrackId: ""
            readonly property real dragFraction: Math.max(0, Math.min(1, mouseX / Math.max(1, width)))
            anchors.fill: parent
            hoverEnabled: true
            enabled: playerController.hasTrack
            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
            onPressed: dragTrackId = playerController.currentTrackId
            onReleased: function(mouse) {
                if (dragTrackId.length > 0 && dragTrackId === playerController.currentTrackId) {
                    const frac = Math.max(0, Math.min(1, mouse.x / Math.max(1, width)))
                    playerController.seekFraction(frac)
                }
                dragTrackId = ""
            }
            onCanceled: dragTrackId = ""
        }
    }

    Row {
        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: 18
        spacing: 12
        width: Math.min(340, parent.width * 0.34)

        Item {
            width: 50
            height: 50
            anchors.verticalCenter: parent.verticalCenter
            scale: coverHover.pressed ? 0.94 : (coverHover.containsMouse && playerController.hasTrack ? 1.04 : 1.0)
            Behavior on scale { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

            RoundedImage {
                anchors.fill: parent
                radius: 10
                source: playerController.currentCoverId.length > 0
                    ? ("image://cover/" + encodeURIComponent(playerController.currentCoverId) + "?size=128")
                    : ""
                sourceSizeWidth: 128
                fallbackIcon: "disc"
                fallbackIconSize: 20
                borderWidth: 1
                borderColor: Theme.borderSubtle
            }

            Rectangle {
                anchors.fill: parent
                radius: 10
                color: Qt.rgba(0, 0, 0, 0.45)
                opacity: coverHover.containsMouse && playerController.hasTrack ? 1.0 : 0.0
                Behavior on opacity { NumberAnimation { duration: 140 } }

                Icon {
                    anchors.centerIn: parent
                    name: "chevron-down"
                    rotation: 180
                    size: 18
                    color: "#FFFFFF"
                }
            }

            MouseArea {
                id: coverHover
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: playerController.hasTrack ? Qt.PointingHandCursor : Qt.ArrowCursor
                onClicked: if (playerController.hasTrack) root.openNowPlaying()
            }
        }

        Column {
            anchors.verticalCenter: parent.verticalCenter
            width: Math.max(90, parent.width - 104)
            spacing: 2

            Row {
                width: parent.width
                spacing: 6

                Text {
                    width: Math.max(0, Math.min(implicitWidth, parent.width - (audioChip.visible ? audioChip.width + 6 : 0)))
                    text: playerController.hasTrack ? playerController.currentTitle : "尚未播放"
                    textFormat: Text.PlainText
                    color: Theme.textPrimary
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    anchors.verticalCenter: parent.verticalCenter

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: playerController.hasTrack ? Qt.PointingHandCursor : Qt.ArrowCursor
                        onClicked: if (playerController.hasTrack) root.openNowPlaying()
                    }
                }

                Rectangle {
                    id: audioChip
                    visible: playerController.currentAudioBadge.length > 0
                    anchors.verticalCenter: parent.verticalCenter
                    height: 16
                    width: audioText.implicitWidth + 8
                    radius: 4
                    color: Theme.accentBg

                    Text {
                        id: audioText
                        anchors.centerIn: parent
                        text: playerController.currentAudioBadge
                        textFormat: Text.PlainText
                        color: Theme.accent
                        font.pixelSize: 9
                        font.weight: Font.Bold
                    }
                }
            }

            Row {
                width: parent.width
                spacing: 4

                Text {
                    width: Math.min(implicitWidth, playerController.hasTrack ? parent.width * 0.55 : parent.width)
                    text: playerController.hasTrack ? playerController.currentArtist : "从 Navidrome 曲库选择歌曲开始聆听"
                    textFormat: Text.PlainText
                    color: artDockMouse.containsMouse && playerController.currentArtistId.length > 0 ? Theme.textPrimary : Theme.textSecondary
                    font.pixelSize: 12
                    font.underline: artDockMouse.containsMouse && playerController.currentArtistId.length > 0
                    elide: Text.ElideRight

                    MouseArea {
                        id: artDockMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: playerController.currentArtistId.length > 0
                        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                        onClicked: root.openArtistRequested(playerController.currentArtistId)
                    }
                }

                Text {
                    visible: playerController.hasTrack && playerController.currentAlbum.length > 0
                    text: "·"
                    color: Theme.textMuted
                    font.pixelSize: 12
                }

                Text {
                    visible: playerController.hasTrack && playerController.currentAlbum.length > 0
                    width: Math.max(30, parent.width - x)
                    text: playerController.currentAlbum
                    textFormat: Text.PlainText
                    color: albDockMouse.containsMouse && playerController.currentAlbumId.length > 0 ? Theme.textPrimary : Theme.textSecondary
                    font.pixelSize: 12
                    font.underline: albDockMouse.containsMouse && playerController.currentAlbumId.length > 0
                    elide: Text.ElideRight

                    MouseArea {
                        id: albDockMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: playerController.currentAlbumId.length > 0
                        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                        onClicked: root.openAlbumRequested(playerController.currentAlbumId)
                    }
                }
            }

            Text {
                visible: playerController.errorText.length > 0
                width: parent.width
                text: playerController.errorText
                textFormat: Text.PlainText
                color: Theme.dangerColor
                font.pixelSize: 11
                elide: Text.ElideRight
            }
        }

        Item {
            width: 30
            height: 30
            anchors.verticalCenter: parent.verticalCenter
            visible: playerController.hasTrack
            scale: heartHover.pressed ? 0.85 : (heartHover.containsMouse ? 1.12 : 1.0)
            Behavior on scale { NumberAnimation { duration: 120 } }

            Icon {
                anchors.centerIn: parent
                name: playerController.currentStarred ? "heart-filled" : "heart"
                size: 16
                color: playerController.currentStarred ? Theme.heartColor : Theme.textSecondary
            }

            MouseArea {
                id: heartHover
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: libraryController.toggleStarSong(playerController.currentTrackId)
            }
        }
    }

    Row {
        anchors.centerIn: parent
        spacing: 14

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 32
            height: 32
            radius: 10
            color: shuffleHover.containsMouse ? Theme.bgCardHover : "transparent"
            scale: shuffleHover.pressed ? 0.90 : 1.0
            Behavior on scale { NumberAnimation { duration: 90 } }

            Icon {
                anchors.centerIn: parent
                name: "shuffle"
                size: 15
                color: playerController.shuffle ? Theme.accent : Theme.textSecondary
            }

            MouseArea {
                id: shuffleHover
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: playerController.toggleShuffle()
            }
        }

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 36
            height: 36
            radius: 18
            color: prevHover.containsMouse ? Theme.bgCardHover : "transparent"
            scale: prevHover.pressed ? 0.90 : 1.0
            Behavior on scale { NumberAnimation { duration: 90 } }

            Icon {
                anchors.centerIn: parent
                name: "skip-back"
                size: 18
                color: Theme.textPrimary
            }

            MouseArea {
                id: prevHover
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: playerController.previous()
            }
        }

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 42
            height: 42
            radius: 21
            color: playHover.containsMouse ? Theme.accentSoft : Theme.accent
            scale: playHover.pressed ? 0.92 : (playHover.containsMouse ? 1.06 : 1.0)

            Behavior on scale { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
            Behavior on color { ColorAnimation { duration: 120 } }

            Icon {
                anchors.centerIn: parent
                anchors.horizontalCenterOffset: playerController.playing ? 0 : 1
                name: playerController.playing ? "pause" : "play"
                size: 18
                color: "#FFFFFF"
            }

            MouseArea {
                id: playHover
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: playerController.togglePlayPause()
            }
        }

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 36
            height: 36
            radius: 18
            color: nextHover.containsMouse ? Theme.bgCardHover : "transparent"
            scale: nextHover.pressed ? 0.90 : 1.0
            Behavior on scale { NumberAnimation { duration: 90 } }

            Icon {
                anchors.centerIn: parent
                name: "skip-forward"
                size: 18
                color: Theme.textPrimary
            }

            MouseArea {
                id: nextHover
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: playerController.next()
            }
        }

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 32
            height: 32
            radius: 10
            color: repeatHover.containsMouse ? Theme.bgCardHover : "transparent"
            scale: repeatHover.pressed ? 0.90 : 1.0
            Behavior on scale { NumberAnimation { duration: 90 } }

            Icon {
                anchors.centerIn: parent
                name: playerController.repeatMode === 2 ? "repeat-1" : "repeat"
                size: 15
                color: playerController.repeatMode === 0 ? Theme.textSecondary : Theme.accent
            }

            MouseArea {
                id: repeatHover
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: playerController.cycleRepeat()
            }
        }
    }

    Row {
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.rightMargin: 18
        spacing: 10

        Text {
            anchors.verticalCenter: parent.verticalCenter
            visible: playerController.hasTrack
            text: (seekStrip.draggingSameTrack
                ? root.formatPreviewMs(seekDrag.dragFraction * playerController.durationMs)
                : playerController.positionText) + " / " + playerController.durationText
            color: Theme.textMuted
            font.pixelSize: 12
            font.family: "monospace"
        }

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 32
            height: 32
            radius: 9
            color: queueHover.containsMouse ? Theme.bgCardHover : "transparent"

            Icon {
                anchors.centerIn: parent
                name: "list-music"
                size: 16
                color: Theme.textSecondary
            }

            MouseArea {
                id: queueHover
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.openQueue()
            }
        }

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 30
            height: 30
            radius: 9
            color: muteHover.containsMouse ? Theme.bgCardHover : "transparent"

            Icon {
                anchors.centerIn: parent
                name: (playerController.muted || playerController.volume <= 0.01) ? "volume-x" : "volume-2"
                size: 16
                color: Theme.textSecondary
            }

            MouseArea {
                id: muteHover
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: playerController.toggleMute()
            }
        }

        Item {
            anchors.verticalCenter: parent.verticalCenter
            width: 78
            height: 22

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                height: 4
                radius: 2
                color: Theme.borderStrong

                Rectangle {
                    height: parent.height
                    radius: 2
                    width: parent.width * (playerController.muted ? 0 : playerController.volume)
                    color: Theme.accent
                }
            }

            Rectangle {
                x: Math.max(0, Math.min(parent.width - width, parent.width * (playerController.muted ? 0 : playerController.volume) - width / 2))
                anchors.verticalCenter: parent.verticalCenter
                width: 11
                height: 11
                radius: 6
                color: "#FFFFFF"
                border.width: 1.5
                border.color: Theme.accent
                visible: volMouse.containsMouse || volMouse.pressed
            }

            MouseArea {
                id: volMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onPressed: function(mouse) {
                    playerController.setVolume(Math.max(0, Math.min(1, mouse.x / Math.max(1, width))))
                }
                onPositionChanged: function(mouse) {
                    if (pressed)
                        playerController.setVolume(Math.max(0, Math.min(1, mouse.x / Math.max(1, width))))
                }
            }
        }

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 32
            height: 32
            radius: 9
            color: expandHover.containsMouse ? Theme.bgCardHover : "transparent"

            Icon {
                anchors.centerIn: parent
                name: "chevron-down"
                rotation: 180
                size: 16
                color: Theme.textSecondary
            }

            MouseArea {
                id: expandHover
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.openNowPlaying()
            }
        }
    }
}
