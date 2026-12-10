import QtQuick
import YesPlayMusic

Item {
    id: root

    property string albumId: ""
    property string title: ""
    property string subtitle: ""
    property string coverArtId: ""
    property int year: 0
    property int songCount: 0
    property bool starred: false
    property int cardWidth: 176
    property bool showSubtitle: true
    property bool showStarButton: true

    signal clicked()
    signal playClicked()
    signal starClicked()

    implicitWidth: cardWidth
    implicitHeight: cardWidth + (showSubtitle ? 56 : 34)
    width: implicitWidth
    height: implicitHeight

    readonly property bool hovered: cardMouse.containsMouse || playBtnMouse.containsMouse || starBtnMouse.containsMouse

    // Stationary hover/click hit area outside the translated Column prevents bottom-edge jitter.
    MouseArea {
        id: cardMouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }

    Column {
        anchors.fill: parent
        spacing: 8
        scale: root.hovered ? 1.015 : 1.0

        transform: Translate {
            y: root.hovered ? -4 : 0
            Behavior on y { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
        }

        Behavior on scale { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }

        Item {
            id: coverBox
            width: root.width
            height: root.width

            RoundedImage {
                anchors.fill: parent
                radius: Theme.radiusMd
                source: root.coverArtId.length > 0
                    ? ("image://cover/" + encodeURIComponent(root.coverArtId) + "?size=320")
                    : ""
                sourceSizeWidth: 320
                fallbackIcon: "disc"
                fallbackIconSize: 38
                bgColor: Theme.bgCard
                borderWidth: 1
                borderColor: root.hovered ? Theme.accentBorder : Theme.borderSubtle
            }

            // Rounded hover scrim aligned cleanly with card radius
            Rectangle {
                anchors.fill: parent
                radius: Theme.radiusMd
                color: "#000000"
                opacity: root.hovered ? 0.24 : 0.0
                antialiasing: true
                Behavior on opacity { NumberAnimation { duration: 160 } }
            }

            // Year pill (top-left)
            Rectangle {
                visible: root.year > 0
                opacity: root.hovered ? 1.0 : 0.0
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.margins: 8
                height: 20
                width: yearLabel.implicitWidth + 12
                radius: 10
                color: Qt.rgba(0, 0, 0, 0.58)
                Behavior on opacity { NumberAnimation { duration: 150 } }

                Text {
                    id: yearLabel
                    anchors.centerIn: parent
                    text: root.year.toString()
                    color: "#FFFFFF"
                    font.pixelSize: 10
                    font.weight: Font.DemiBold
                }
            }

            // Star button (top-right)
            Rectangle {
                visible: root.showStarButton
                opacity: (root.starred || root.hovered) ? 1.0 : 0.0
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: 8
                width: 28
                height: 28
                radius: 14
                color: Qt.rgba(0, 0, 0, 0.55)
                scale: starBtnMouse.pressed ? 0.88 : (starBtnMouse.containsMouse ? 1.08 : 1.0)

                Behavior on opacity { NumberAnimation { duration: 150 } }
                Behavior on scale { NumberAnimation { duration: 110 } }

                Icon {
                    anchors.centerIn: parent
                    name: root.starred ? "heart-filled" : "heart"
                    size: 14
                    color: root.starred ? Theme.heartColor : "#FFFFFF"
                }

                MouseArea {
                    id: starBtnMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: root.showStarButton && (root.starred || root.hovered)
                    cursorShape: Qt.PointingHandCursor
                    onClicked: function(mouse) {
                        mouse.accepted = true
                        root.starClicked()
                    }
                }
            }

            // Springy YesPlayMusic play circle sliding up on hover
            Rectangle {
                id: playCircle
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.rightMargin: 10
                anchors.bottomMargin: root.hovered ? 10 : 2
                width: 40
                height: 40
                radius: 20
                color: Qt.rgba(1, 1, 1, 0.94)
                opacity: root.hovered ? 1.0 : 0.0
                scale: playBtnMouse.pressed ? 0.90 : (playBtnMouse.containsMouse ? 1.08 : (root.hovered ? 1.0 : 0.82))

                Behavior on anchors.bottomMargin { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                Behavior on opacity { NumberAnimation { duration: 160 } }
                Behavior on scale { NumberAnimation { duration: 170; easing.type: Easing.OutBack } }

                Icon {
                    anchors.centerIn: parent
                    anchors.horizontalCenterOffset: 1
                    name: "play"
                    size: 17
                    color: Theme.accent
                }

                MouseArea {
                    id: playBtnMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: root.hovered
                    cursorShape: Qt.PointingHandCursor
                    onClicked: function(mouse) {
                        mouse.accepted = true
                        root.playClicked()
                    }
                }
            }

        }

        Column {
            width: parent.width
            spacing: 2

            Text {
                width: parent.width
                text: root.title
                textFormat: Text.PlainText
                color: root.hovered ? Theme.accent : Theme.textPrimary
                font.pixelSize: 13
                font.weight: Font.DemiBold
                elide: Text.ElideRight

                Behavior on color { ColorAnimation { duration: 140 } }
            }

            Text {
                visible: root.showSubtitle
                width: parent.width
                text: root.subtitle
                textFormat: Text.PlainText
                color: Theme.textSecondary
                font.pixelSize: 12
                elide: Text.ElideRight
            }
        }
    }
}
