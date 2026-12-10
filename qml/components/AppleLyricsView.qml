import QtQuick
import QtQuick.Controls
import QtQuick.Window
import YesPlayMusic

Item {
    id: root

    property bool isOpen: false
    property bool isTabActive: true

    readonly property bool isWindowActive: !Window.window
        || (Window.window.visible && Window.window.visibility !== Window.Minimized)
    readonly property bool needsSmoothClock: isWindowActive
        && isOpen
        && isTabActive
        && (lyricsController.hasWordTiming || lyricsController.interludeActive || lyricsController.introActive)

    property real monoMs: 0
    property real anchorPosMs: 0
    property real anchorMonoMs: 0
    property real smoothPosMs: 0

    function resyncClock() {
        if (!needsSmoothClock)
            return
        anchorPosMs = playerController.positionMs
        anchorMonoMs = monoMs
        smoothPosMs = anchorPosMs
    }

    function onPresentationEntered() {
        resyncClock()
        lyricsWheel.stopScroll()
        resumeFollowTimer.stop()
        lyricsList.userScrolling = false
        lyricsList.hoverCount = 0
        lyricsList.needsInitialSnap = true
        lyricsList.scheduleTransition("open")
    }

    onNeedsSmoothClockChanged: {
        if (needsSmoothClock)
            resyncClock()
    }

    // Material FastOutSlowIn cubic-bezier(0.4, 0.0, 0.2, 1.0)
    function fastOutSlowIn(x) {
        const clamped = Math.max(0.0, Math.min(1.0, x))
        let t = clamped
        for (let i = 0; i < 6; ++i) {
            const mt = 1.0 - t
            const bx = 3.0 * mt * mt * t * 0.4 + 3.0 * mt * t * t * 0.2 + t * t * t
            const dx = 3.0 * mt * mt * 0.4 + 6.0 * mt * t * (0.2 - 0.4) + 3.0 * t * t * (1.0 - 0.2)
            const err = bx - clamped
            if (Math.abs(err) < 1e-5 || Math.abs(dx) < 1e-6)
                break
            t = Math.max(0.0, Math.min(1.0, t - err / dx))
        }
        const mt = 1.0 - t
        return 3.0 * mt * t * t * 1.0 + t * t * t
    }

    Component.onCompleted: {
        anchorPosMs = playerController.positionMs
        anchorMonoMs = monoMs
        smoothPosMs = anchorPosMs
    }

    onIsOpenChanged: {
        if (isOpen)
            onPresentationEntered()
        else
            lyricsList.transActive = false
    }

    onIsTabActiveChanged: {
        if (isTabActive)
            onPresentationEntered()
        else
            lyricsList.transActive = false
    }

    Connections {
        target: playerController
        function onProgressChanged() { root.resyncClock() }
        function onPlaybackStateChanged() { root.resyncClock() }
        function onTrackChanged() {
            root.resyncClock()
            lyricsWheel.stopScroll()
            lyricsList.transActive = false
            lyricsList.userScrolling = false
            lyricsList.hoverCount = 0
            lyricsList.needsInitialSnap = true
            lyricsList.lastObservedActiveIndex = -1
            if (lyricsController.activeIndex < 0 && lyricsList.count > 0)
                lyricsList.scheduleTransition("open")
        }
    }

    FrameAnimation {
        id: motionDriver
        running: root.isWindowActive
            && root.isOpen
            && root.isTabActive
            && (lyricsList.transActive || (playerController.playing && !playerController.buffering && root.needsSmoothClock))
        onTriggered: {
            const dtMs = Math.max(0.0, Math.min(100.0, frameTime * 1000.0))
            root.monoMs += dtMs
            if (playerController.playing && !playerController.buffering && root.needsSmoothClock) {
                const elapsed = Math.min(1500.0, Math.max(0.0, root.monoMs - root.anchorMonoMs))
                root.smoothPosMs = root.anchorPosMs + elapsed
            }
            if (lyricsList.transActive) {
                const dur = Math.max(1.0, lyricsList.transDurationMs)
                const t = Math.max(0.0, Math.min(1.0, (root.monoMs - lyricsList.transStartMonoMs) / dur))
                const eased = root.fastOutSlowIn(t)
                const nextOff = lyricsList.transInitOffset * (1.0 - eased)
                lyricsList.stepTransition(nextOff, t >= 1.0)
            }
        }
    }

    Component {
        id: breathingDotsComp
        BreathingDots {
            dotColor: Theme.textPrimary
        }
    }

    Component {
        id: activeGlowComp
        Text {
            width: parent ? parent.areaWidth : 120
            text: parent ? parent.lyricText : ""
            textFormat: Text.PlainText
            color: Theme.dynamicAccent
            opacity: Theme.isDark ? 0.24 : 0.14
            font.pixelSize: 28
            font.weight: Font.Bold
            lineHeight: 1.15
            wrapMode: Text.Wrap
        }
    }

    Component {
        id: translationComp
        Text {
            width: parent ? parent.areaWidth : 120
            text: parent ? parent.lyricTranslation : ""
            textFormat: Text.PlainText
            color: Theme.textSecondary
            opacity: parent && parent.isCurrentLine ? 0.92 : 0.78
            font.pixelSize: 16
            font.weight: Font.Medium
            lineHeight: 1.3
            wrapMode: Text.Wrap
        }
    }

    Component {
        id: wordFlowComp
        Flow {
            id: wordFlow
            width: parent ? parent.areaWidth : 120
            spacing: 0

            Repeater {
                model: wordFlow.parent ? wordFlow.parent.words : []
                delegate: Item {
                    id: wordCell
                    required property var modelData

                    readonly property real wStart: Number(modelData.startMs)
                    readonly property real wEnd: Math.max(wStart + 60, Number(modelData.endMs))
                    readonly property real wordProgress: Math.max(
                        0.0,
                        Math.min(1.0, (root.smoothPosMs - wStart) / (wEnd - wStart)))
                    readonly property bool isSweeping: wordProgress > 0.001 && wordProgress < 0.999
                    readonly property real floatY: isSweeping
                        ? (-2.5 * Math.sin(wordProgress * Math.PI))
                        : (wordProgress >= 0.999 ? -0.8 : 0.0)

                    width: Math.min(wordFlow.width, baseWord.implicitWidth)
                    height: baseWord.implicitHeight
                    transform: Translate { y: wordCell.floatY }

                    Text {
                        id: baseWord
                        text: wordCell.modelData.text
                        textFormat: Text.PlainText
                        color: Theme.textPrimary
                        opacity: wordCell.wordProgress >= 0.999 ? 1.0 : 0.36
                        font.pixelSize: 28
                        font.weight: Font.Bold
                        lineHeight: 1.15
                    }

                    Item {
                        visible: wordCell.isSweeping
                        anchors.left: parent.left
                        anchors.top: parent.top
                        width: wordCell.width * wordCell.wordProgress
                        height: baseWord.implicitHeight
                        clip: wordCell.isSweeping

                        Text {
                            text: wordCell.modelData.text
                            textFormat: Text.PlainText
                            color: Theme.textPrimary
                            font.pixelSize: 28
                            font.weight: Font.Bold
                            lineHeight: 1.15
                        }
                    }
                }
            }
        }
    }

    component BreathingDots: Row {
        id: dotsRoot
        property color dotColor: Theme.textPrimary
        spacing: 9

        readonly property real cyclePhase: ((Math.max(0.0, root.smoothPosMs) % 1080) / 1080.0) * Math.PI * 2

        Repeater {
            model: 3
            delegate: Rectangle {
                required property int index
                readonly property real wave: 0.5 - 0.5 * Math.cos(dotsRoot.cyclePhase - index * 0.85)
                width: 11
                height: 11
                radius: 5.5
                color: dotsRoot.dotColor
                scale: 0.76 + 0.42 * wave
                opacity: 0.26 + 0.70 * wave
            }
        }
    }

    // Empty / Loading State
    Text {
        anchors.centerIn: parent
        visible: lyricsList.count === 0
        text: lyricsController.loading ? "正在获取歌词..." : "纯音乐或暂无匹配歌词"
        color: Theme.textSecondary
        font.pixelSize: 18
        font.weight: Font.Medium
    }

    Timer {
        id: resumeFollowTimer
        interval: 2400
        repeat: false
        onTriggered: {
            if (lyricsWheel.scrolling || lyricsList.dragging || lyricsList.flicking || lyricsScrollBar.pressed) {
                resumeFollowTimer.restart()
                return
            }
            lyricsList.userScrolling = false
            lyricsList.startTransitionToActive("idleResume")
        }
    }

    Item {
        id: lyricsViewport
        anchors.fill: parent
        visible: lyricsList.count > 0
        layer.enabled: lyricsList.count > 0 && root.isWindowActive && root.visible && root.isTabActive
        layer.smooth: true
        layer.effect: ShaderEffect {
            property variant source
            property size texelSize: Qt.size(
                1.0 / Math.max(1.0, lyricsViewport.width),
                1.0 / Math.max(1.0, lyricsViewport.height))
            property real focusCenter: lyricsList.activeFocusCenter
            property real focusHalf: lyricsList.activeBandHalf
            property real blurStrength: (!lyricsController.synced || lyricsList.userScrolling || lyricsList.hoverCount > 0) ? 0.0 : 1.0

            Behavior on blurStrength {
                NumberAnimation { duration: 240; easing.type: Easing.OutCubic }
            }

            fragmentShader: "qrc:/qt/qml/YesPlayMusic/shaders/lyrics_viewport.frag.qsb"
        }

        ListView {
            id: lyricsList
            anchors.fill: parent
            clip: true
            spacing: 22
            topMargin: height * 0.28
            bottomMargin: height * 0.50
            boundsBehavior: Flickable.StopAtBounds
            maximumFlickVelocity: 5500
            flickDeceleration: 2400
            cacheBuffer: 260
            highlightRangeMode: ListView.NoHighlightRange
            model: lyricsController.model

            property bool userScrolling: false
            property bool programmaticScrolling: false
            property bool needsInitialSnap: true
            property int lastObservedActiveIndex: -1
            property int hoverCount: 0
            property real activeBandHalf: 0.09
            property real activeFocusCenter: 0.30

            property bool transActive: false
            property real transInitOffset: 0.0
            property real transTargetY: 0.0
            property real transCurOffset: 0.0
            property int transPivot: 0
            property real transStartMonoMs: 0.0
            property real transDurationMs: 720.0
            property string pendingTransitionMode: ""

            function flushScheduledTransition() {
                const mode = pendingTransitionMode
                pendingTransitionMode = ""
                if (mode.length === 0 || userScrolling)
                    return
                if (mode === "open" && !needsInitialSnap && lyricsController.activeIndex >= 0)
                    return
                startTransitionToActive(mode)
            }

            function scheduleTransition(mode) {
                pendingTransitionMode = mode
                Qt.callLater(flushScheduledTransition)
            }

            function setContentYProgrammatic(val) {
                programmaticScrolling = true
                contentY = val
                programmaticScrolling = false
            }

            function enterUserScroll() {
                transActive = false
                userScrolling = true
                resumeFollowTimer.restart()
            }

            function syncFocusBand() {
                const idx = lyricsController.activeIndex
                if (height <= 0 || idx < 0 || idx >= count)
                    return
                const item = itemAtIndex(idx)
                if (!item)
                    return
                const nextHalf = Math.min(0.24, Math.max(0.06, (item.height * 0.5 + 18) / Math.max(1.0, height)))
                const normY = ((item.y + item.height * 0.5) - contentY) / Math.max(1.0, height)
                const nextCenter = Math.max(0.16, Math.min(0.84, normY))
                if (Math.abs(nextHalf - activeBandHalf) > 0.001)
                    activeBandHalf = nextHalf
                if (Math.abs(nextCenter - activeFocusCenter) > 0.001)
                    activeFocusCenter = nextCenter
            }

            function stepTransition(nextOffset, done) {
                if (transPivot >= 0) {
                    const liveItem = itemAtIndex(transPivot)
                    if (liveItem && height > 0) {
                        const minY = originY - topMargin
                        const maxY = Math.max(minY, originY + contentHeight - height + bottomMargin)
                        const liveTarget = (liveItem.y + liveItem.height * 0.5) - height * 0.30
                        transTargetY = Math.max(minY, Math.min(maxY, liveTarget))
                    }
                } else if (height > 0) {
                    transTargetY = originY - topMargin
                }
                transCurOffset = nextOffset
                if (height > 0) {
                    const clampMin = originY - topMargin
                    const clampMax = Math.max(clampMin, originY + contentHeight - height + bottomMargin)
                    setContentYProgrammatic(Math.max(clampMin, Math.min(clampMax, transTargetY - nextOffset)))
                } else {
                    setContentYProgrammatic(transTargetY - nextOffset)
                }
                syncFocusBand()
                if (done) {
                    if (transPivot >= 0) {
                        let finalItem = itemAtIndex(transPivot)
                        if (!finalItem && transPivot < count) {
                            programmaticScrolling = true
                            positionViewAtIndex(transPivot, ListView.Center)
                            forceLayout()
                            finalItem = itemAtIndex(transPivot)
                            programmaticScrolling = false
                        }
                        if (finalItem && height > 0) {
                            const minY = originY - topMargin
                            const maxY = Math.max(minY, originY + contentHeight - height + bottomMargin)
                            const liveTarget = (finalItem.y + finalItem.height * 0.5) - height * 0.30
                            transTargetY = Math.max(minY, Math.min(maxY, liveTarget))
                            setContentYProgrammatic(transTargetY)
                        }
                    } else if (height > 0) {
                        transTargetY = originY - topMargin
                        setContentYProgrammatic(transTargetY)
                    }
                    transActive = false
                    transCurOffset = 0.0
                    transInitOffset = 0.0
                    syncFocusBand()
                }
            }

            function computeScrollDuration(idx, mode) {
                if (mode === "open")
                    return 720
                if (mode === "jump" || mode === "idleResume")
                    return 740
                const gap = lyricsController.model.lineGapMsAt(idx)
                if (gap <= 0)
                    return 780
                return Math.max(240, Math.min(820, Math.round(gap * 0.55)))
            }

            function startTransitionToActive(mode) {
                if (userScrolling || !root.isOpen || !root.isTabActive || width <= 0 || height <= 0 || count <= 0)
                    return
                const idx = lyricsController.activeIndex
                if (idx < 0 || idx >= count) {
                    if (!lyricsController.synced && mode !== "open")
                        return
                    if (mode !== "idleResume" && mode !== "open" && mode !== "jump")
                        return

                    lyricsWheel.stopScroll()
                    resumeFollowTimer.stop()
                    needsInitialSnap = false
                    lastObservedActiveIndex = -1

                    const savedY = contentY
                    programmaticScrolling = true
                    cancelFlick()
                    positionViewAtBeginning()
                    forceLayout()
                    programmaticScrolling = false

                    const minY = originY - topMargin
                    const maxY = Math.max(minY, originY + contentHeight - height + bottomMargin)
                    const targetY = minY
                    const clampedSaved = Math.max(minY, Math.min(maxY, savedY))
                    const startY = Math.min(clampedSaved, Math.min(maxY, targetY + 140))
                    setContentYProgrammatic(startY)
                    syncFocusBand()

                    const initOff = targetY - startY
                    if (Math.abs(initOff) < 1.0) {
                        transActive = false
                        transInitOffset = 0.0
                        transCurOffset = 0.0
                        setContentYProgrammatic(targetY)
                        syncFocusBand()
                        return
                    }

                    transPivot = -1
                    transTargetY = targetY
                    transInitOffset = initOff
                    transCurOffset = initOff
                    transDurationMs = computeScrollDuration(0, mode)
                    transStartMonoMs = root.monoMs
                    transActive = true
                    return
                }

                lyricsWheel.stopScroll()
                resumeFollowTimer.stop()
                needsInitialSnap = false
                lastObservedActiveIndex = idx

                const savedY = contentY
                const prevMidIdx = indexAt(16, savedY + height * 0.5)
                let item = itemAtIndex(idx)
                const hadItem = Boolean(item)
                if (!item || mode === "open") {
                    programmaticScrolling = true
                    cancelFlick()
                    positionViewAtIndex(idx, ListView.Center)
                    forceLayout()
                    item = itemAtIndex(idx)
                    programmaticScrolling = false
                }
                if (!item)
                    return

                const minY = originY - topMargin
                const maxY = Math.max(minY, originY + contentHeight - height + bottomMargin)
                const focusAnchor = height * 0.30
                const targetY = Math.max(minY, Math.min(maxY, (item.y + item.height * 0.5) - focusAnchor))

                let startY = savedY
                if (mode === "open") {
                    startY = Math.max(minY, Math.min(maxY, targetY + 64))
                    setContentYProgrammatic(startY)
                } else if (mode === "jump" || mode === "idleResume") {
                    if (!hadItem) {
                        const dir = (prevMidIdx >= 0 && prevMidIdx !== idx)
                            ? (prevMidIdx > idx ? 1 : -1)
                            : (savedY > targetY ? 1 : -1)
                        startY = Math.max(minY, Math.min(maxY, targetY + dir * 140))
                    } else {
                        const delta = targetY - savedY
                        const maxGlide = (mode === "idleResume") ? 180 : 120
                        if (Math.abs(delta) > maxGlide) {
                            startY = Math.max(minY, Math.min(maxY, targetY - (delta > 0 ? maxGlide : -maxGlide)))
                        }
                    }
                    setContentYProgrammatic(startY)
                } else {
                    if (!hadItem) {
                        const dir = (prevMidIdx >= 0 && prevMidIdx !== idx)
                            ? (prevMidIdx > idx ? 1 : -1)
                            : -1
                        startY = Math.max(minY, Math.min(maxY, targetY + dir * 96))
                        setContentYProgrammatic(startY)
                    } else {
                        startY = savedY
                    }
                }
                syncFocusBand()

                const initOff = targetY - startY
                if (Math.abs(initOff) < 1.0) {
                    transActive = false
                    transInitOffset = 0.0
                    transCurOffset = 0.0
                    setContentYProgrammatic(targetY)
                    syncFocusBand()
                    return
                }

                transPivot = idx
                transTargetY = targetY
                transInitOffset = initOff
                transCurOffset = initOff
                transDurationMs = computeScrollDuration(idx, mode)
                transStartMonoMs = root.monoMs
                transActive = true
            }

            Component.onCompleted: scheduleTransition("open")

            onWidthChanged: {
                if (needsInitialSnap && width > 0 && height > 0 && !userScrolling)
                    scheduleTransition("open")
            }

            onHeightChanged: {
                if (needsInitialSnap && width > 0 && height > 0 && !userScrolling)
                    scheduleTransition("open")
            }

            onCountChanged: {
                if (count > 0 && !userScrolling) {
                    needsInitialSnap = true
                    scheduleTransition("open")
                }
            }

            onVisibleChanged: {
                if (visible && !userScrolling && needsInitialSnap)
                    scheduleTransition("open")
            }

            onContentYChanged: {
                if (!programmaticScrolling)
                    syncFocusBand()
            }

            Connections {
                target: lyricsController
                function onActiveIndexChanged() {
                    if (lyricsList.userScrolling)
                        return
                    const nextIdx = lyricsController.activeIndex
                    if (nextIdx < 0) {
                        lyricsList.lastObservedActiveIndex = -1
                        lyricsList.scheduleTransition("jump")
                        return
                    }
                    const prevIdx = lyricsList.lastObservedActiveIndex
                    if (lyricsList.needsInitialSnap || prevIdx < 0) {
                        lyricsList.scheduleTransition("open")
                    } else if (Math.abs(nextIdx - prevIdx) > 4) {
                        lyricsList.scheduleTransition("jump")
                    } else {
                        lyricsList.scheduleTransition("advance")
                    }
                }
            }

            FastWheelScroll {
                id: lyricsWheel
                target: lyricsList
                onScrolledByUser: lyricsList.enterUserScroll()
            }

            onMovementStarted: {
                if (!programmaticScrolling)
                    enterUserScroll()
            }

            onDraggingChanged: {
                if (dragging && !programmaticScrolling)
                    enterUserScroll()
                else if (!dragging && userScrolling)
                    resumeFollowTimer.restart()
            }

            ScrollBar.vertical: ScrollBar {
                id: lyricsScrollBar
                policy: ScrollBar.AsNeeded
                width: 4
                onPressedChanged: {
                    if (pressed)
                        lyricsList.enterUserScroll()
                }
            }

            header: Item {
                width: lyricsList.width
                height: lyricsController.introActive ? 46 : 0
                opacity: lyricsController.introActive ? 1.0 : 0.0
                clip: true

                Behavior on height { NumberAnimation { duration: 280; easing.type: Easing.OutCubic } }
                Behavior on opacity { NumberAnimation { duration: 240; easing.type: Easing.OutQuad } }

                Loader {
                    anchors.left: parent.left
                    anchors.leftMargin: 16
                    anchors.verticalCenter: parent.verticalCenter
                    active: parent.height > 0.5
                    sourceComponent: breathingDotsComp
                }
            }

            delegate: Item {
                id: lyricDelegate
                required property int index
                required property int startMs
                required property string text
                required property string translation
                required property bool hasWordTiming

                readonly property bool isCurrent: index === lyricsController.activeIndex
                readonly property int dist: lyricsController.activeIndex >= 0
                    ? Math.abs(index - lyricsController.activeIndex)
                    : 0
                readonly property var wordList: (hasWordTiming && isCurrent)
                    ? lyricsController.model.wordsAt(index)
                    : []
                readonly property bool showInterludeDots: isCurrent && lyricsController.interludeActive
                readonly property real textAreaWidth: Math.max(120, (lyricsList.width - 44) / 1.08)

                // Continuous differential cascade offset matching amlv_lyrics.rs (zero frame-0 snap!)
                readonly property real cascadeY: {
                    if (!lyricsList.transActive || Math.abs(lyricsList.transInitOffset) < 0.5)
                        return 0.0
                    const initOff = lyricsList.transInitOffset
                    const curOff = lyricsList.transCurOffset
                    const pivot = lyricsList.transPivot
                    if (initOff > 0.0 && index > pivot) {
                        const lagSteps = Math.min(index - pivot, 8)
                        const factor = 1.0 + lagSteps * 0.14
                        const rowOff = initOff * Math.min(1.0, (curOff / initOff) * factor)
                        return rowOff - curOff
                    }
                    if (initOff < 0.0 && index < pivot) {
                        const lagSteps = Math.min(pivot - index, 8)
                        const factor = 1.0 + lagSteps * 0.14
                        const rowOff = initOff * Math.min(1.0, (curOff / initOff) * factor)
                        return rowOff - curOff
                    }
                    return 0.0
                }

                readonly property real depthOpacity: {
                    if (!lyricsController.synced)
                        return 0.88
                    if (isCurrent)
                        return 1.0
                    if (lyricHover.containsMouse)
                        return 0.90
                    if (lyricsList.userScrolling)
                        return 0.74
                    if (lyricsController.activeIndex >= 0 && index < lyricsController.activeIndex)
                        return Math.max(0.16, 0.30 - dist * 0.04)
                    return Math.max(0.20, 0.42 - dist * 0.05)
                }

                width: Math.max(120, lyricsList.width - 12)
                height: hoverPill.height + (interludeBox.visible ? (interludeBox.height + 6) : 0)
                transform: Translate { y: lyricDelegate.cascadeY }

                // Translucent hover pill strictly matching lyricBlock height
                Rectangle {
                    id: hoverPill
                    x: 0
                    y: 0
                    width: parent.width
                    height: lyricBlock.implicitHeight + 16
                    radius: 14
                    color: lyricHover.containsMouse && lyricsController.synced
                        ? Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.09)
                        : "transparent"
                    Behavior on color { ColorAnimation { duration: 140 } }
                }

                Column {
                    id: lyricBlock
                    x: 16
                    y: 10
                    width: lyricDelegate.textAreaWidth
                    spacing: 5
                    transformOrigin: Item.Left
                    scale: lyricDelegate.isCurrent ? 1.08 : (lyricHover.containsMouse ? 1.03 : 1.00)
                    opacity: lyricDelegate.depthOpacity

                    property real liftY: lyricDelegate.isCurrent ? -3.0 : 0.0
                    Behavior on liftY { NumberAnimation { duration: 360; easing.type: Easing.OutCubic } }

                    transform: Translate {
                        y: lyricBlock.liftY
                    }

                    Behavior on scale {
                        NumberAnimation {
                            duration: lyricDelegate.isCurrent ? 500 : 380
                            easing.type: lyricDelegate.isCurrent ? Easing.OutBack : Easing.OutCubic
                            easing.overshoot: 1.15
                        }
                    }
                    Behavior on opacity {
                        NumberAnimation {
                            duration: lyricDelegate.isCurrent ? 180 : 320
                            easing.type: Easing.OutCubic
                        }
                    }

                    Item {
                        width: lyricDelegate.textAreaWidth
                        height: wordFlowLoader.active && wordFlowLoader.item
                            ? wordFlowLoader.item.implicitHeight
                            : plainMainText.implicitHeight

                        // Subtle glow behind active non-karaoke line (lazy-loaded for active line only)
                        Loader {
                            property string lyricText: lyricDelegate.text
                            property real areaWidth: lyricDelegate.textAreaWidth
                            active: lyricDelegate.isCurrent && lyricDelegate.wordList.length === 0
                            visible: active
                            width: lyricDelegate.textAreaWidth
                            y: 1
                            sourceComponent: activeGlowComp
                        }

                        // Standard or inactive line text
                        Text {
                            id: plainMainText
                            visible: !wordFlowLoader.active
                            width: lyricDelegate.textAreaWidth
                            text: lyricDelegate.text
                            textFormat: Text.PlainText
                            color: Theme.textPrimary
                            font.pixelSize: 28
                            font.weight: Font.Bold
                            lineHeight: 1.15
                            wrapMode: Text.Wrap
                        }

                        // Word-by-word Apple Music karaoke sweep + subtle float for active cue-timed line only
                        Loader {
                            id: wordFlowLoader
                            property var words: lyricDelegate.wordList
                            property real areaWidth: lyricDelegate.textAreaWidth
                            active: lyricDelegate.wordList.length > 0
                            visible: active
                            width: lyricDelegate.textAreaWidth
                            sourceComponent: wordFlowComp
                        }
                    }

                    Loader {
                        id: translationLoader
                        property string lyricTranslation: lyricDelegate.translation
                        property real areaWidth: lyricDelegate.textAreaWidth
                        property bool isCurrentLine: lyricDelegate.isCurrent
                        active: lyricDelegate.translation.length > 0
                        visible: active
                        width: lyricDelegate.textAreaWidth
                        sourceComponent: translationComp
                    }
                }

                // Inline interlude breathing dots cleanly beneath hoverPill (lazy-loaded when active)
                Item {
                    id: interludeBox
                    x: 16
                    y: hoverPill.height + 4
                    width: lyricDelegate.textAreaWidth
                    height: lyricDelegate.showInterludeDots ? 36 : 0
                    visible: height > 0.5
                    opacity: lyricDelegate.showInterludeDots ? 1.0 : 0.0
                    clip: true

                    Behavior on height { NumberAnimation { duration: 280; easing.type: Easing.OutCubic } }
                    Behavior on opacity { NumberAnimation { duration: 240; easing.type: Easing.OutQuad } }

                    Loader {
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        active: interludeBox.visible
                        sourceComponent: breathingDotsComp
                    }
                }

                MouseArea {
                    id: lyricHover
                    anchors.fill: hoverPill
                    hoverEnabled: true
                    enabled: lyricsController.synced && lyricDelegate.startMs >= 0
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor

                    onEntered: lyricsList.hoverCount += 1
                    onExited: lyricsList.hoverCount = Math.max(0, lyricsList.hoverCount - 1)
                    Component.onDestruction: {
                        if (containsMouse)
                            lyricsList.hoverCount = Math.max(0, lyricsList.hoverCount - 1)
                    }

                    onClicked: {
                        const beforeIdx = lyricsController.activeIndex
                        lyricsWheel.stopScroll()
                        lyricsList.userScrolling = false
                        resumeFollowTimer.stop()
                        playerController.seekMs(lyricDelegate.startMs)
                        if (lyricsController.activeIndex === beforeIdx)
                            lyricsList.scheduleTransition("idleResume")
                    }
                }
            }
        }
    }
}
