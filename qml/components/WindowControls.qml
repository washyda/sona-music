import QtQuick
import QtQuick.Window
import QtQuick.Shapes
import YesPlayMusic

Item {
    id: root

    property bool windowActive: Window.window ? Window.window.active : true
    property bool maximized: Window.window
        ? (Window.window.visibility === Window.Maximized || Window.window.visibility === Window.FullScreen)
        : false

    signal closeClicked()
    signal minimizeClicked()
    signal maximizeClicked()

    readonly property bool groupHovered: hoverHandler.hovered
    readonly property real buttonSize: 22
    readonly property real buttonSpacing: 1
    readonly property real dotDiameter: 16

    implicitWidth: buttonSize * 3 + buttonSpacing * 2
    implicitHeight: buttonSize
    width: implicitWidth
    height: implicitHeight

    HoverHandler {
        id: hoverHandler
    }

    component TrafficLight: Item {
        id: dotBtn
        property string kind: "close"
        property color baseColor: "#EE5A6A"
        property color pressedColor: "#BE4854"
        property bool showGlyph: root.groupHovered || btnMouse.pressed
        property bool colorful: root.windowActive || root.groupHovered || btnMouse.pressed
        property bool isMaximized: root.maximized

        signal triggered()

        width: root.buttonSize
        height: root.buttonSize

        Rectangle {
            anchors.centerIn: parent
            width: root.dotDiameter
            height: width
            radius: width / 2
            antialiasing: true
            color: dotBtn.colorful
                ? (btnMouse.pressed ? dotBtn.pressedColor : dotBtn.baseColor)
                : (Theme.isDark ? Qt.rgba(1, 1, 1, 0.30) : Qt.rgba(0.196, 0.196, 0.22, 0.20))
            border.pixelAligned: false
            border.width: 0.5
            border.color: Qt.rgba(0, 0, 0, 0.12)

            // Keep the glyph in the scene graph without a separate Canvas paint buffer.
            Shape {
                // The paths below use a 14 × 14 coordinate system.
                anchors.centerIn: parent
                width: 14
                height: width
                scale: parent.width / width
                visible: dotBtn.showGlyph
                ShapePath {
                    strokeColor: Qt.rgba(0, 0, 0, 0.60)
                    strokeWidth: dotBtn.kind === "maximize" && dotBtn.isMaximized ? 1.2 : 1.12
                    capStyle: ShapePath.RoundCap
                    joinStyle: ShapePath.RoundJoin
                    fillColor: "transparent"
                    PathSvg {
                        path: {
                            if (dotBtn.kind === "close")
                                return "M3.967 3.967L10.033 10.033M10.033 3.967L3.967 10.033"
                            if (dotBtn.kind === "minimize")
                                return "M3.267 6.4H10.733"
                            return dotBtn.isMaximized
                                ? "M8.45 3.05V5.55H10.95M5.55 10.95V8.45H3.05"
                                : "M7.5 3.6H10.4V6.5M6.5 10.4H3.6V7.5"
                        }
                    }
                }
            }
        }

        MouseArea {
            id: btnMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: dotBtn.triggered()
        }
    }

    Row {
        anchors.centerIn: parent
        spacing: root.buttonSpacing

        TrafficLight {
            kind: "close"
            baseColor: "#EE5A6A"
            pressedColor: "#BE4854"
            onTriggered: root.closeClicked()
        }

        TrafficLight {
            kind: "minimize"
            baseColor: "#F4B63F"
            pressedColor: "#C39132"
            onTriggered: root.minimizeClicked()
        }

        TrafficLight {
            kind: "maximize"
            baseColor: "#3CC68A"
            pressedColor: "#309E6E"
            onTriggered: root.maximizeClicked()
        }
    }
}
