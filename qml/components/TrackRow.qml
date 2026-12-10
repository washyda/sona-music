import QtQuick
import YesPlayMusic

Rectangle {
    id: root

    property int rowIndex: 0
    property string trackId: ""
    property string title: ""
    property string artist: ""
    property string artistId: ""
    property string album: ""
    property string albumId: ""
    property string coverArtId: ""
    property string durationText: "0:00"
    property string audioBadge: ""
    property int trackNumber: 0
    property bool starred: false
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
    Rectangle {
        id: activeBg
        anchors.fill: parent
        radius: root.radius
        color: Theme.accentBg
        border.width: 1
        border.color: Theme.accentBorder
        antialiasing: true
        opacity: 0.0
        scale: 0.965
        visible: opacity > 0.005
        state: root.isCurrentTrack ? "active" : "inactive"

        Rectangle {
            id: trackFlash
            anchors.fill: parent
            radius: parent.radius
            color: Theme.accent
            opacity: 0.0
            visible: opacity > 0.005
            antialiasing: true
        }

        Rectangle {
            id: trackBar
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            width: 3
            height: 8
            radius: 2
            color: Theme.accent
        }

        ParallelAnimation {
            id: clickPulse
            NumberAnimation {
                target: activeBg
                property: "scale"
                from: 0.98
                to: 1.0
                duration: 280
                easing.type: Easing.OutBack
                easing.overshoot: 1.65
            }
            SequentialAnimation {
                NumberAnimation {
                    target: trackFlash
                    property: "opacity"
                    to: 0.18
                    duration: 80
                    easing.type: Easing.OutQuad
                }
                NumberAnimation {
                    target: trackFlash
                    property: "opacity"
                    to: 0.0
                    duration: 230
                    easing.type: Easing.OutCubic
                }
            }
        }

        states: [
            State {
                name: "active"
                PropertyChanges { target: activeBg; opacity: 1.0; scale: 1.0 }
                PropertyChanges { target: trackBar; height: 24 }
            },
            State {
                name: "inactive"
                PropertyChanges { target: activeBg; opacity: 0.0; scale: 0.965 }
                PropertyChanges { target: trackBar; height: 8 }
            }
        ]

        transitions: [
            Transition {
                from: "inactive"
                to: "active"
                ParallelAnimation {
                    NumberAnimation {
                        target: activeBg
                        property: "opacity"
                        duration: 170
                        easing.type: Easing.OutCubic
                    }
                    NumberAnimation {
                        target: activeBg
                        property: "scale"
                        from: 0.965
                        to: 1.0
                        duration: 330
                        easing.type: Easing.OutBack
                        easing.overshoot: 1.7
                    }
                    NumberAnimation {
                        target: trackBar
                        property: "height"
                        from: 8
                        to: 24
                        duration: 320
                        easing.type: Easing.OutBack
                        easing.overshoot: 1.8
                    }
                    SequentialAnimation {
                        NumberAnimation {
                            target: trackFlash
                            property: "opacity"
                            to: 0.20
                            duration: 85
                            easing.type: Easing.OutQuad
                        }
                        NumberAnimation {
                            target: trackFlash
                            property: "opacity"
                            to: 0.0
                            duration: 245
                            easing.type: Easing.OutCubic
                        }
                    }
                }
            },
            Transition {
                from: "active"
                to: "inactive"
                ParallelAnimation {
                    NumberAnimation {
                        target: activeBg
                        property: "opacity"
                        duration: 155
                        easing.type: Easing.OutQuad
                    }
                    NumberAnimation {
                        target: activeBg
                        property: "scale"
                        duration: 170
                        easing.type: Easing.OutCubic
                    }
                    NumberAnimation {
                        target: trackBar
                        property: "height"
                        duration: 150
                        easing.type: Easing.OutQuad
                    }
                    NumberAnimation {
                        target: trackFlash
                        property: "opacity"
                        to: 0.0
                        duration: 80
                    }
                }
            }
        ]
    }

    MouseArea {
        id: rowHover
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: {
            if (root.isCurrentTrack && typeof playerController !== "undefined") {
                clickPulse.restart()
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
                text: root.trackNumber > 0 ? root.trackNumber.toString() : (root.rowIndex + 1).toString()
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
            source: (root.showCover && root.coverArtId.length > 0)
                ? ("image://cover/" + encodeURIComponent(root.coverArtId) + "?size=128")
                : ""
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
