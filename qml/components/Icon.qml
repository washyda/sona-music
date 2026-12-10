import QtQuick

Item {
    id: root

    property string name: "music"
    property int size: 18
    property color color: "#FFFFFF"
    property real iconOpacity: 1.0

    readonly property string hexColor: {
        const r = Math.max(0, Math.min(255, Math.round(root.color.r * 255))).toString(16).padStart(2, "0")
        const g = Math.max(0, Math.min(255, Math.round(root.color.g * 255))).toString(16).padStart(2, "0")
        const b = Math.max(0, Math.min(255, Math.round(root.color.b * 255))).toString(16).padStart(2, "0")
        return r + g + b
    }

    implicitWidth: size
    implicitHeight: size
    width: size
    height: size

    Image {
        anchors.fill: parent
        source: root.name.length > 0
            ? ("image://icon/" + encodeURIComponent(root.name) + "?color=" + root.hexColor + "&size=" + (root.size * 2))
            : ""
        sourceSize.width: root.size * 2
        sourceSize.height: root.size * 2
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        smooth: true
        cache: true
        opacity: root.iconOpacity * root.color.a
    }
}
