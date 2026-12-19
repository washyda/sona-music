import QtQuick
import YesPlayMusic

Item {
    id: root

    property alias text: input.text
    property string placeholderText: ""
    property string leadingIcon: ""
    property bool passwordField: false
    property bool passwordVisible: false
    property bool clearable: true
    property int fontSize: 14
    property int radius: Theme.radiusMd
    property Item nextFocusItem: null
    property Item prevFocusItem: null

    readonly property bool focused: input.activeFocus
    readonly property bool hovered: boxHover.containsMouse

    signal accepted()
    signal cleared()
    signal textEdited(string newText)

    function focusInput() {
        input.forceActiveFocus()
        input.cursorPosition = input.text.length
    }

    function selectAllAndFocus() {
        input.forceActiveFocus()
        input.selectAll()
    }

    function clearAndBlur() {
        input.text = ""
        input.focus = false
    }

    function blur() {
        input.focus = false
    }

    implicitHeight: 42
    height: implicitHeight

    // Soft outer focus halo
    Rectangle {
        anchors.fill: box
        anchors.margins: -3
        radius: root.radius + 3
        color: "transparent"
        border.width: 3
        border.color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, root.focused ? 0.22 : 0.0)
        antialiasing: true

        Behavior on border.color {
            ColorAnimation { duration: 160 }
        }
    }

    Rectangle {
        id: box
        anchors.fill: parent
        radius: root.radius
        color: root.focused
            ? Theme.bgCard
            : (root.hovered ? Theme.bgCardHover : Theme.bgInput)
        border.width: root.focused ? 1.5 : 1
        border.color: root.focused
            ? Theme.accent
            : (root.hovered ? Theme.borderStrong : Theme.borderSubtle)
        antialiasing: true

        Behavior on color { ColorAnimation { duration: 140 } }
        Behavior on border.color { ColorAnimation { duration: 140 } }

        // Clicking anywhere inside the box focuses TextInput immediately
        MouseArea {
            id: boxHover
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.IBeamCursor
            onPressed: function(mouse) {
                input.forceActiveFocus()
                mouse.accepted = false
            }
            onClicked: input.forceActiveFocus()
        }

        Row {
            anchors.fill: parent
            anchors.leftMargin: root.leadingIcon.length > 0 ? 12 : 14
            anchors.rightMargin: 10
            spacing: 8

            Icon {
                visible: root.leadingIcon.length > 0
                anchors.verticalCenter: parent.verticalCenter
                name: root.leadingIcon
                size: 16
                color: root.focused ? Theme.accent : Theme.textMuted
            }

            Item {
                id: inputContainer
                height: parent.height
                width: Math.max(40, parent.width
                    - (root.leadingIcon.length > 0 ? 24 : 0)
                    - (eyeBtn.visible ? eyeBtn.width + 8 : 0)
                    - (clearBtn.visible ? clearBtn.width + 8 : 0))

                TextInput {
                    id: input
                    anchors.fill: parent
                    verticalAlignment: TextInput.AlignVCenter
                    color: Theme.textPrimary
                    selectionColor: Theme.accentBg
                    selectedTextColor: Theme.textPrimary
                    font.pixelSize: root.fontSize
                    echoMode: (root.passwordField && !root.passwordVisible)
                        ? TextInput.Password
                        : TextInput.Normal
                    inputMethodHints: root.passwordField
                        ? (Qt.ImhHiddenText | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText | Qt.ImhSensitiveData)
                        : Qt.ImhNone
                    selectByMouse: true
                    mouseSelectionMode: TextInput.SelectCharacters
                    activeFocusOnTab: true
                    clip: true

                    cursorDelegate: Rectangle {
                        id: caretRect
                        width: 2
                        radius: 1
                        color: Theme.accent
                        visible: input.activeFocus
                        SequentialAnimation on opacity {
                            running: caretRect.visible && input.activeFocus && root.Window.active
                            loops: Animation.Infinite
                            PropertyAnimation { to: 1.0; duration: 60 }
                            PauseAnimation { duration: 480 }
                            PropertyAnimation { to: 0.15; duration: 180 }
                            PauseAnimation { duration: 320 }
                        }
                    }

                    Text {
                        readonly property bool hasContent: input.text.length > 0 || input.preeditText.length > 0 || input.inputMethodComposing
                        anchors.fill: parent
                        verticalAlignment: Text.AlignVCenter
                        text: root.placeholderText
                        color: Theme.textMuted
                        font.pixelSize: Math.max(12, root.fontSize - 1)
                        opacity: (!hasContent && !input.activeFocus) ? 0.95 : ((!hasContent && input.activeFocus) ? 0.45 : 0.0)
                        visible: opacity > 0.01
                        elide: Text.ElideRight

                        Behavior on opacity { NumberAnimation { duration: 130 } }
                    }

                    onTextEdited: root.textEdited(input.text)
                    onAccepted: root.accepted()

                    Keys.onEscapePressed: function(event) {
                        input.focus = false
                        event.accepted = true
                    }

                    Keys.onTabPressed: function(event) {
                        if (root.nextFocusItem && typeof root.nextFocusItem.focusInput === "function") {
                            root.nextFocusItem.focusInput()
                            event.accepted = true
                        } else {
                            event.accepted = false
                        }
                    }

                    Keys.onBacktabPressed: function(event) {
                        if (root.prevFocusItem && typeof root.prevFocusItem.focusInput === "function") {
                            root.prevFocusItem.focusInput()
                            event.accepted = true
                        } else {
                            event.accepted = false
                        }
                    }
                }
            }

            // Password visibility pill
            Rectangle {
                id: eyeBtn
                visible: root.passwordField && (input.text.length > 0 || input.inputMethodComposing)
                anchors.verticalCenter: parent.verticalCenter
                height: 24
                width: eyeTxt.implicitWidth + 14
                radius: 12
                color: eyeHover.containsMouse ? Theme.bgElevated : "transparent"

                Text {
                    id: eyeTxt
                    anchors.centerIn: parent
                    text: root.passwordVisible ? "隐藏" : "显示"
                    color: eyeHover.containsMouse ? Theme.textPrimary : Theme.textMuted
                    font.pixelSize: 11
                    font.weight: Font.Medium
                }

                MouseArea {
                    id: eyeHover
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: function(mouse) {
                        mouse.accepted = true
                        root.passwordVisible = !root.passwordVisible
                        input.forceActiveFocus()
                    }
                }
            }

            // Clear button
            Rectangle {
                id: clearBtn
                visible: root.clearable && (input.text.length > 0 || input.inputMethodComposing)
                anchors.verticalCenter: parent.verticalCenter
                width: 22
                height: 22
                radius: 11
                color: clrHover.containsMouse ? Theme.bgElevated : "transparent"
                scale: clrHover.pressed ? 0.90 : 1.0

                Behavior on scale { NumberAnimation { duration: 80 } }

                Icon {
                    anchors.centerIn: parent
                    name: "x"
                    size: 13
                    color: clrHover.containsMouse ? Theme.textPrimary : Theme.textMuted
                }

                MouseArea {
                    id: clrHover
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: function(mouse) {
                        mouse.accepted = true
                        input.text = ""
                        input.forceActiveFocus()
                        root.cleared()
                    }
                }
            }
        }
    }
}
