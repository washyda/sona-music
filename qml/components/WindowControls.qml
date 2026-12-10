import QtQuick
import QtQuick.Window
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
    readonly property real dotSize: 14
    readonly property real dotSpacing: 8
    readonly property real dpr: Window.window ? Window.window.devicePixelRatio : 1.0

    implicitWidth: dotSize * 3 + dotSpacing * 2 + 6
    implicitHeight: dotSize + 8
    width: implicitWidth
    height: implicitHeight

    HoverHandler {
        id: hoverHandler
    }

    component TrafficLight: Item {
        id: dotBtn
        property string kind: "close"
        property color baseColor: "#FF5F57"
        property color pressedColor: "#E0443E"
        property color glyphColor: "#4D0000"
        property bool showGlyph: root.groupHovered
        property bool colorful: root.windowActive || root.groupHovered
        property bool isMaximized: root.maximized
        property bool isDark: Theme.isDark
        property real dpr: root.dpr

        signal triggered()

        width: root.dotSize
        height: root.dotSize
        scale: btnMouse.pressed ? 0.88 : 1.0
        Behavior on scale { NumberAnimation { duration: 80; easing.type: Easing.OutQuad } }

        onShowGlyphChanged: dotCanvas.requestPaint()
        onColorfulChanged: dotCanvas.requestPaint()
        onIsMaximizedChanged: dotCanvas.requestPaint()
        onIsDarkChanged: dotCanvas.requestPaint()
        onDprChanged: dotCanvas.requestPaint()

        // 2x supersampled canvas preserving Qt's built-in HiDPI transform (avoid ctx.reset())
        Canvas {
            id: dotCanvas
            readonly property int factor: 2
            anchors.centerIn: parent
            width: Math.round(dotBtn.width * factor)
            height: Math.round(dotBtn.height * factor)
            scale: 1.0 / factor
            smooth: true
            antialiasing: true
            renderTarget: Canvas.Image

            Component.onCompleted: requestPaint()

            onPaint: {
                const ctx = getContext("2d")
                ctx.save()
                ctx.clearRect(0, 0, width, height)
                ctx.scale(width / 12.0, height / 12.0)

                const fill = dotBtn.colorful
                    ? (btnMouse.pressed ? dotBtn.pressedColor : dotBtn.baseColor)
                    : (dotBtn.isDark ? "rgba(255, 255, 255, 0.22)" : "rgba(0, 0, 0, 0.16)")
                const stroke = dotBtn.colorful
                    ? "rgba(0, 0, 0, 0.14)"
                    : (dotBtn.isDark ? "rgba(255, 255, 255, 0.10)" : "rgba(0, 0, 0, 0.08)")

                ctx.beginPath()
                ctx.arc(6, 6, 5.55, 0, Math.PI * 2)
                ctx.fillStyle = fill
                ctx.fill()
                ctx.lineWidth = 0.6
                ctx.strokeStyle = stroke
                ctx.stroke()

                if (!dotBtn.showGlyph) {
                    ctx.restore()
                    return
                }

                ctx.fillStyle = dotBtn.glyphColor
                ctx.strokeStyle = dotBtn.glyphColor
                ctx.lineCap = "round"
                ctx.lineWidth = 1.25

                if (dotBtn.kind === "close") {
                    ctx.beginPath()
                    ctx.moveTo(3.65, 3.65)
                    ctx.lineTo(8.35, 8.35)
                    ctx.moveTo(8.35, 3.65)
                    ctx.lineTo(3.65, 8.35)
                    ctx.stroke()
                } else if (dotBtn.kind === "minimize") {
                    ctx.beginPath()
                    ctx.moveTo(3.15, 6.0)
                    ctx.lineTo(8.85, 6.0)
                    ctx.stroke()
                } else if (!dotBtn.isMaximized) {
                    ctx.beginPath()
                    ctx.moveTo(3.35, 5.45)
                    ctx.lineTo(3.35, 8.65)
                    ctx.lineTo(6.55, 8.65)
                    ctx.closePath()
                    ctx.fill()

                    ctx.beginPath()
                    ctx.moveTo(8.65, 6.55)
                    ctx.lineTo(8.65, 3.35)
                    ctx.lineTo(5.45, 3.35)
                    ctx.closePath()
                    ctx.fill()
                } else {
                    ctx.beginPath()
                    ctx.moveTo(5.65, 9.0)
                    ctx.lineTo(5.65, 6.35)
                    ctx.lineTo(3.0, 6.35)
                    ctx.closePath()
                    ctx.fill()

                    ctx.beginPath()
                    ctx.moveTo(6.35, 3.0)
                    ctx.lineTo(6.35, 5.65)
                    ctx.lineTo(9.0, 5.65)
                    ctx.closePath()
                    ctx.fill()
                }
                ctx.restore()
            }
        }

        MouseArea {
            id: btnMouse
            anchors.fill: parent
            anchors.margins: -3
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onPressedChanged: dotCanvas.requestPaint()
            onClicked: dotBtn.triggered()
        }
    }

    Row {
        anchors.centerIn: parent
        spacing: root.dotSpacing

        TrafficLight {
            kind: "close"
            baseColor: "#FF5F57"
            pressedColor: "#E0443E"
            glyphColor: "#4D0000"
            onTriggered: root.closeClicked()
        }

        TrafficLight {
            kind: "minimize"
            baseColor: "#FEBC2E"
            pressedColor: "#DEA123"
            glyphColor: "#5C3C00"
            onTriggered: root.minimizeClicked()
        }

        TrafficLight {
            kind: "maximize"
            baseColor: "#28C840"
            pressedColor: "#1AAB29"
            glyphColor: "#004D00"
            onTriggered: root.maximizeClicked()
        }
    }
}
