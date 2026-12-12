import QtQuick
import YesPlayMusic

Rectangle {
    id: root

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
    required property int trackNumber
    required property bool starred
    property bool useTrackNumber: false
    property bool showCover: true
    property bool showAlbum: true
    property bool isCurrentTrack: (typeof playerController !== "undefined" && playerController)
        ? (playerController.currentTrackId === root.trackId && root.trackId.length > 0)
        : false

    signal playRequested()
    signal starRequested()
    signal albumClicked()
    signal artistClicked()

    readonly property bool anyHover: rowHover.containsMouse || starMouse.containsMouse || albumMouse.containsMouse || artistMouse.containsMouse

    height: 56
    radius: Theme.radiusMd
    color: "transparent"
    scale: rowHover.pressed ? 0.985 : 1.0
    Behavior on scale { NumberAnimation { duration: 85; easing.type: Easing.OutQuad } }

    Rectangle {
        anchors.fill: parent
        radius: root.radius
        color: (!root.isCurrentTrack && root.anyHover) ? Theme.bgCardHover : "transparent"
        antialiasing: true
        Behavior on color { ColorAnimation { duration: 110 } }
    }

    // In-place bounce light-up highlight matching SegmentedTabs and Sidebar
    BounceHighlight {
        id: activeBg
        active: root.isCurrentTrack
        radius: root.radius
        border.width: 1
        border.color: Theme.accentBorder
        barHeight: 24
        inactiveBarHeight: 8
        inactiveScale: 0.965
        pulseFromScale: 0.98
        flashOpacity: 0.19
        scaleOvershoot: 1.7
    }

    MouseArea {
        id: rowHover
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: {
            if (root.isCurrentTrack && typeof playerController !== "undefined") {
                activeBg.pulse()
                playerController.togglePlayPause()
            } else {
                root.playRequested()
            }
        }
    }

    Row {
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 14
        spacing: 12

        Item {
            width: 28
            height: parent.height

            Text {
                anchors.centerIn: parent
                visible: !root.anyHover && !root.isCurrentTrack
                text: (root.useTrackNumber && root.trackNumber > 0) ? root.trackNumber.toString() : (root.index + 1).toString()
                color: Theme.textMuted
                font.pixelSize: 12
                font.weight: Font.Medium
            }

            Icon {
                anchors.centerIn: parent
                visible: root.anyHover || root.isCurrentTrack
                name: (root.isCurrentTrack && playerController.playing) ? "pause" : "play"
                size: 14
                color: root.isCurrentTrack ? Theme.accent : Theme.textPrimary
            }
        }

        RoundedImage {
            visible: root.showCover
            anchors.verticalCenter: parent.verticalCenter
            width: 40
            height: 40
            radius: 8
            source: root.showCover ? Theme.coverUrl(root.coverArtId, 128) : ""
            sourceSizeWidth: 128
            fallbackIcon: "music"
            fallbackIconSize: 16
        }

        Column {
            anchors.verticalCenter: parent.verticalCenter
            width: Math.max(140, parent.width - (root.showCover ? 52 : 0) - (root.showAlbum ? 210 : 0) - 180)
            spacing: 2

            Row {
                width: parent.width
                spacing: 6

                Text {
                    width: Math.max(0, Math.min(implicitWidth, parent.width - (badgeBox.visible ? badgeBox.width + 8 : 0)))
                    text: root.title
                    textFormat: Text.PlainText
                    color: root.isCurrentTrack ? Theme.accent : Theme.textPrimary
                    font.pixelSize: 14
                    font.weight: root.isCurrentTrack ? Font.DemiBold : Font.Medium
                    elide: Text.ElideRight
                    anchors.verticalCenter: parent.verticalCenter

                    Behavior on color { ColorAnimation { duration: 130 } }
                }

                Rectangle {
                    id: badgeBox
                    visible: root.audioBadge.length > 0
                    anchors.verticalCenter: parent.verticalCenter
                    height: 16
                    width: badgeText.implicitWidth + 10
                    radius: 4
                    color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.14)

                    Text {
                        id: badgeText
                        anchors.centerIn: parent
                        text: root.audioBadge
                        textFormat: Text.PlainText
                        color: Theme.accent
                        font.pixelSize: 9
                        font.weight: Font.Bold
                    }
                }
            }

            Item {
                readonly property bool artistClickable: root.artistId.length > 0 && root.artist.length > 0
                width: Math.min(artistText.implicitWidth, parent.width)
                height: artistText.implicitHeight

                Text {
                    id: artistText
                    width: parent.width
                    text: root.artist
                    textFormat: Text.PlainText
                    color: (parent.artistClickable && artistMouse.containsMouse) ? Theme.textPrimary : Theme.textSecondary
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    font.underline: parent.artistClickable && artistMouse.containsMouse
                }

                MouseArea {
                    id: artistMouse
                    anchors.fill: parent
                    enabled: parent.artistClickable
                    hoverEnabled: parent.artistClickable
                    cursorShape: parent.artistClickable ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: function(mouse) {
                        mouse.accepted = true
                        root.artistClicked()
                    }
                }
            }
        }

        Item {
            readonly property bool albumClickable: root.albumId.length > 0 && root.album.length > 0
            visible: root.showAlbum
            width: 190
            height: parent.height

            Text {
                id: albumText
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width
                text: root.album
                textFormat: Text.PlainText
                color: (parent.albumClickable && albumMouse.containsMouse) ? Theme.textPrimary : Theme.textSecondary
                font.pixelSize: 12
                elide: Text.ElideRight
                font.underline: parent.albumClickable && albumMouse.containsMouse
            }

            MouseArea {
                id: albumMouse
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(albumText.implicitWidth, parent.width)
                height: albumText.implicitHeight + 6
                enabled: parent.albumClickable
                hoverEnabled: parent.albumClickable
                cursorShape: parent.albumClickable ? Qt.PointingHandCursor : Qt.ArrowCursor
                onClicked: function(mouse) {
                    mouse.accepted = true
                    root.albumClicked()
                }
            }
        }

        Item {
            width: 32
            height: parent.height

            Icon {
                anchors.centerIn: parent
                visible: root.starred || root.anyHover
                name: root.starred ? "heart-filled" : "heart"
                size: 16
                color: root.starred ? Theme.heartColor : Theme.textSecondary
            }

            MouseArea {
                id: starMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: function(mouse) {
                    mouse.accepted = true
                    root.starRequested()
                }
            }
        }

        Text {
            width: 48
            anchors.verticalCenter: parent.verticalCenter
            horizontalAlignment: Text.AlignRight
            text: root.durationText
            color: Theme.textMuted
            font.pixelSize: 12
            font.family: "monospace"
        }
    }
}
