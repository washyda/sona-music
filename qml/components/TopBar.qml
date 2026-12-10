import QtQuick
import QtQuick.Window
import YesPlayMusic

Rectangle {
    id: root

    property bool canGoBack: false
    property bool canGoForward: false
    property string pageTitle: ""
    readonly property bool searchFocused: searchInput.focused

    signal backRequested()
    signal forwardRequested()
    signal searchSubmitted(string query)
    signal searchCleared()
    signal openSettingsRequested()

    function focusSearch() {
        searchInput.selectAllAndFocus()
    }

    function clearSearchInput() {
        searchDebounce.stop()
        searchInput.text = ""
    }

    function setSearchInputText(value) {
        searchDebounce.stop()
        searchInput.text = value || ""
    }

    function blurSearch() {
        searchDebounce.stop()
        searchInput.blur()
    }

    height: Theme.topBarHeight
    color: Theme.bgBase

    // Drag empty top bar area to move frameless window; double-click to maximize/restore
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton
        property real pressX: 0
        property real pressY: 0
        property bool moveStarted: false

        onPressed: function(mouse) {
            pressX = mouse.x
            pressY = mouse.y
            moveStarted = false
        }
        onPositionChanged: function(mouse) {
            if (!pressed || moveStarted || !Window.window)
                return
            if (Math.abs(mouse.x - pressX) >= 3 || Math.abs(mouse.y - pressY) >= 3) {
                moveStarted = true
                Window.window.startSystemMove()
            }
        }
        onReleased: moveStarted = false
        onCanceled: moveStarted = false
        onDoubleClicked: {
            const w = Window.window
            if (!w)
                return
            if (w.visibility === Window.Maximized || w.visibility === Window.FullScreen)
                w.showNormal()
            else
                w.showMaximized()
        }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: Theme.borderSubtle
    }

    Timer {
        id: searchDebounce
        interval: 230
        repeat: false
        onTriggered: {
            const q = searchInput.text.trim()
            if (q.length > 0)
                root.searchSubmitted(q)
            else
                root.searchCleared()
        }
    }

    Row {
        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: 24
        spacing: 12

        Row {
            anchors.verticalCenter: parent.verticalCenter
            spacing: 6

            Rectangle {
                width: 32
                height: 32
                radius: 10
                color: backHover.containsMouse && root.canGoBack ? Theme.bgCardHover : Theme.bgElevated
                opacity: root.canGoBack ? 1.0 : 0.42
                scale: backHover.pressed && root.canGoBack ? 0.92 : 1.0

                Behavior on color { ColorAnimation { duration: 120 } }
                Behavior on scale { NumberAnimation { duration: 90 } }

                Icon {
                    anchors.centerIn: parent
                    name: "chevron-left"
                    size: 16
                    color: Theme.textPrimary
                }

                MouseArea {
                    id: backHover
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: root.canGoBack
                    cursorShape: root.canGoBack ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: root.backRequested()
                }
            }

            Rectangle {
                width: 32
                height: 32
                radius: 10
                color: fwdHover.containsMouse && root.canGoForward ? Theme.bgCardHover : Theme.bgElevated
                opacity: root.canGoForward ? 1.0 : 0.42
                scale: fwdHover.pressed && root.canGoForward ? 0.92 : 1.0

                Behavior on color { ColorAnimation { duration: 120 } }
                Behavior on scale { NumberAnimation { duration: 90 } }

                Icon {
                    anchors.centerIn: parent
                    name: "chevron-right"
                    size: 16
                    color: Theme.textPrimary
                }

                MouseArea {
                    id: fwdHover
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: root.canGoForward
                    cursorShape: root.canGoForward ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: root.forwardRequested()
                }
            }
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            width: Math.max(0, rightCluster.x - 24 - 12 - 70 - 12)
            text: root.pageTitle
            textFormat: Text.PlainText
            elide: Text.ElideRight
            color: Theme.textPrimary
            font.pixelSize: 15
            font.weight: Font.DemiBold
            visible: text.length > 0 && width > 12
        }
    }

    Row {
        id: rightCluster
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.rightMargin: 24
        spacing: 12

        AppTextField {
            id: searchInput
            anchors.verticalCenter: parent.verticalCenter
            width: searchInput.focused || searchInput.text.length > 0 ? 316 : 276
            height: 36
            radius: 11
            fontSize: 13
            leadingIcon: "search"
            placeholderText: "搜索歌曲、专辑、艺术家 (Ctrl+F)"

            Behavior on width { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }

            onTextEdited: searchDebounce.restart()
            onAccepted: {
                searchDebounce.stop()
                const q = text.trim()
                if (q.length > 0)
                    root.searchSubmitted(q)
            }
            onCleared: {
                searchDebounce.stop()
                root.searchCleared()
            }
        }

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            height: 34
            width: chipRow.implicitWidth + 22
            radius: 11
            color: chipMouse.containsMouse ? Theme.bgCardHover : Theme.bgElevated
            border.width: 1
            border.color: Theme.borderSubtle
            scale: chipMouse.pressed ? 0.96 : 1.0

            Behavior on color { ColorAnimation { duration: 120 } }
            Behavior on scale { NumberAnimation { duration: 90 } }

            Row {
                id: chipRow
                anchors.centerIn: parent
                spacing: 7

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 7
                    height: 7
                    radius: 4
                    color: libraryController.connected ? Theme.successColor : Theme.warningColor
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: libraryController.serverType.length > 0
                        ? libraryController.serverType
                        : "Navidrome"
                    textFormat: Text.PlainText
                    color: Theme.textSecondary
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }
            }

            MouseArea {
                id: chipMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.openSettingsRequested()
            }
        }
    }
}
