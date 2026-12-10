import QtQuick
import YesPlayMusic

Item {
    id: root

    property string source: ""
    property real radius: 12
    property int sourceSizeWidth: 0
    property bool cacheImage: true
    property string fallbackIcon: "disc"
    property string fallbackText: ""
    property int fallbackIconSize: 28
    property color bgColor: Theme.bgElevated
    property real borderWidth: 0
    property color borderColor: Theme.borderSubtle
    property real imageOpacity: 1.0

    readonly property int status: img.status

    // Rounded background placeholder shown until image finishes decoding
    Rectangle {
        anchors.fill: parent
        radius: Math.min(root.radius, Math.min(width, height) / 2)
        color: root.bgColor
        visible: img.status !== Image.Ready || roundedShader.opacity < root.imageOpacity - 0.01
        antialiasing: true

        Icon {
            anchors.centerIn: parent
            visible: root.fallbackText.length === 0 && root.fallbackIcon.length > 0
            name: root.fallbackIcon
            size: root.fallbackIconSize
            color: Theme.textMuted
        }

        Text {
            anchors.centerIn: parent
            visible: root.fallbackText.length > 0
            text: root.fallbackText
            textFormat: Text.PlainText
            color: Theme.accent
            font.pixelSize: Math.max(14, Math.round(Math.min(root.width, root.height) * 0.30))
            font.weight: Font.Bold
        }
    }

    Image {
        id: img
        anchors.fill: parent
        source: root.source
        sourceSize: root.sourceSizeWidth > 0 ? Qt.size(root.sourceSizeWidth, root.sourceSizeWidth) : undefined
        asynchronous: true
        cache: root.cacheImage
        smooth: true
        visible: false
    }

    // Single-pass analytical SDF rounded rect shader: zero offscreen FBO allocation
    ShaderEffect {
        id: roundedShader
        anchors.fill: parent
        visible: img.status === Image.Ready || opacity > 0.01
        opacity: img.status === Image.Ready ? root.imageOpacity : 0.0

        property variant source: img
        property size itemSize: Qt.size(width, height)
        property size texSize: Qt.size(img.implicitWidth, img.implicitHeight)
        property real cornerRadius: Math.min(root.radius, Math.min(width, height) / 2)

        fragmentShader: "qrc:/qt/qml/YesPlayMusic/shaders/rounded_image.frag.qsb"

        Behavior on opacity {
            NumberAnimation { duration: 150; easing.type: Easing.OutQuad }
        }
    }

    // Crisp border overlay aligned cleanly with the SDF curve
    Rectangle {
        anchors.fill: parent
        visible: root.borderWidth > 0
        color: "transparent"
        radius: Math.min(root.radius, Math.min(width, height) / 2)
        border.width: root.borderWidth
        border.color: root.borderColor
        antialiasing: true

        Behavior on border.color {
            ColorAnimation { duration: 140 }
        }
    }
}
