import QtQuick
import YesPlayMusic

Rectangle {
    id: root

    property string iconName: ""
    property int iconSize: 16
    property color iconColor: Theme.textPrimary
    property real iconXOffset: 0
    property real iconRotation: 0
    property color bgColor: "transparent"
    property color hoverColor: root.bgColor
    property real hoverScale: 1.0
    property real pressedScale: 1.0
    property int scaleDuration: 90
    property bool animateColor: false
    property real disabledOpacity: 0.42

    signal clicked()

    width: 32
    height: 32
    radius: 10
    color: (root.enabled && btnMouse.containsMouse) ? root.hoverColor : root.bgColor
    opacity: root.enabled ? 1.0 : root.disabledOpacity
    scale: root.enabled
        ? (btnMouse.pressed ? root.pressedScale : (btnMouse.containsMouse ? root.hoverScale : 1.0))
        : 1.0

    Behavior on color {
        enabled: root.animateColor
        ColorAnimation { duration: 120 }
    }
    Behavior on scale {
        enabled: root.pressedScale !== 1.0 || root.hoverScale !== 1.0
        NumberAnimation { duration: root.scaleDuration; easing.type: Easing.OutCubic }
    }

    Icon {
        anchors.centerIn: parent
        anchors.horizontalCenterOffset: root.iconXOffset
        name: root.iconName
        size: root.iconSize
        color: root.iconColor
        rotation: root.iconRotation
    }

    MouseArea {
        id: btnMouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: root.clicked()
    }
}
