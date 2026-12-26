import QtQuick
import QtQuick.Window
import Terminaali

// One pane: a terminal on its own rounded card, with its scrollbar, search,
// jump button and hints. Main places it; a tab can hold several.
Item {
    id: session
    property int uid: -1
    property string homeDirectory: ""
    property alias term: term
    property alias program: term.program
    property alias arguments: term.arguments
    property alias workingDirectory: term.workingDirectory
    property alias startCommand: term.startCommand
    property alias restoredContent: term.restoredContent
    property bool shown: false    // its tab is the current one
    property bool focused: false  // the pane with the keyboard in its tab
    property bool single: true    // the only pane showing (no split, or zoomed)
    property bool hasActivity: false
    property bool hasBell: false
    property bool hasDone: false  // a long command finished while you weren't looking

    signal closeRequested
    signal contextMenuRequested(real x, real y)
    signal focusRequested
    // exitCode is -1 when unknown (no shell integration: only "the program in front went away")
    signal commandFinished(string name, real seconds, int exitCode)
    signal dragMoved(real x, real y) // window coordinates
    signal dragEnded
    // Text the shell might run straight away: paste it with term.sendPaste() if that's fine
    signal pasteQuestion(string text, bool runs, bool root)
    property bool acceptDrops: true
    property bool showProgress: false // along the top: the tab bar that would show it is hidden
    property bool canDrag: false     // set by Main: there's somewhere to move it
    property bool lifted: false      // being dragged right now

    function openSearch() { searchBar.show() }
    function say(message) { toast.text = message; toastTimer.restart() } // briefly, at the bottom

    // Tab title: one you gave it, else what the shell says, else what's running or where
    readonly property string shortDirectory: {
        const d = term.currentDirectory
        if (d.length === 0) return ""
        if (d === homeDirectory) return "~"
        if (d === "/") return "/"
        return d.substring(d.lastIndexOf("/") + 1)
    }
    readonly property string label: term.title.length > 0 ? term.title
                                   : term.busy && term.foregroundProcess.length > 0 ? term.foregroundProcess
                                   : shortDirectory.length > 0 ? shortDirectory : "Terminaali"

    visible: shown
    onShownChanged: if (shown) { hasActivity = false; hasBell = false; hasDone = false }
    onFocusedChanged: if (focused && shown && !searchBar.open) term.forceActiveFocus()

    // New panes grow in
    property bool grown: false
    opacity: !grown ? 0 : lifted ? 0.45 : 1
    Component.onCompleted: grown = true
    Behavior on opacity { NumberAnimation { duration: Theme.medium } }

    readonly property real cardRadius: single ? Theme.radiusLarge : 22
    // Lifted while dragged: the pane fades back and shrinks a touch
    scale: lifted ? 0.97 : 1
    Behavior on scale { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutBack } }
    Rectangle {
        id: card
        anchors.fill: parent
        radius: session.cardRadius
        // The theme's background, or the one a program set
        color: term.programBackground.a > 0 ? Theme.withAlpha(term.programBackground, Prefs.cardColor.a) : Prefs.cardColor
        Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutBack } }
    }

    // How long the program in front has been running, for "finished" notifications
    property bool wasBusy: false
    property real busySince: 0
    property string busyName: ""
    Connections {
        target: term
        function onProcessInfoChanged() {
            if (term.busy && !session.wasBusy) {
                session.busySince = Date.now()
                session.busyName = term.foregroundProcess
            } else if (!term.busy && session.wasBusy) {
                // With shell integration the shell reports this itself, exit status and all
                if (!term.hasShellIntegration)
                    session.commandFinished(session.busyName, (Date.now() - session.busySince) / 1000, -1)
            } else if (term.busy && term.foregroundProcess.length > 0) {
                session.busyName = term.foregroundProcess
            }
            session.wasBusy = term.busy
        }
    }

    TerminalView {
        id: term
        anchors {
            fill: parent
            margins: session.single ? 16 : 12
            topMargin: session.single ? 14 : 10
            bottomMargin: session.single ? 12 : 8
        }
        focus: session.focused
        onActiveFocusChanged: if (activeFocus) session.focusRequested()
        fontFamilies: Prefs.termFonts
        defaultFontSize: Prefs.fontSize
        lineHeight: Prefs.lineHeight
        cursorStyle: Prefs.cursorStyle
        cursorBlink: Prefs.cursorBlink
        wheelLines: Prefs.wheelLines
        scrollbackLimit: Prefs.scrollback
        foreground: Theme.text
        background: Theme.base
        cursorColor: Theme.text
        cursorTextColor: Theme.base
        ansiColors: Prefs.ansi
        selectionColor: Theme.selection
        hintColor: Theme.yellow
        onHintUsed: (message) => session.say(message)
        linkColor: Theme.blue

        onFinished: session.closeRequested()
        shellIntegration: Prefs.shellIntegration
        images: Prefs.inlineImages
        editorCommand: Prefs.editorCommand
        pasteWarning: Prefs.pasteWarning
        onPasteQuestion: (text, runs, root) => session.pasteQuestion(text, runs, root)
        acceptDrops: session.acceptDrops
        clipboardWrite: Prefs.programsCopy
        clipboardRead: Prefs.programsPaste
        escapeHides: !!(Window.window && Window.window.quick) && Prefs.quickEscapeHides
        onEscapeHideRequested: Window.window.conceal()
        onCommandFinished: (command, exitCode, seconds) => session.commandFinished(command, seconds, exitCode)
        onActivity: {
            if (!session.shown) session.hasActivity = true
            if (Window.window && Window.window.app) Window.window.app.markDirty()
        }
        onBell: {
            if (session.shown) { if (Prefs.bellFlash) bellFlash.restart() }
            else session.hasBell = true
        }
        onGridChanged: if (!zoomBadge.running) sizeBadge.restart()
        onZoomed: { sizeBadge.stop(); zoomBadge.restart() }
        onScrollChanged: scrollbar.poke()
        onContextMenuRequested: (x, y) => session.contextMenuRequested(x + term.x, y + term.y)
        // Ctrl+Shift+drag anywhere moves the pane, like the grip
        onPaneDragMoved: (x, y) => { if (session.canDrag) session.dragMoved(x, y) }
        onPaneDragEnded: if (session.canDrag) session.dragEnded()
    }

    // Split panes: the one you're typing in gets a soft ring, the others dim a little
    Rectangle {
        anchors.fill: parent
        radius: session.cardRadius
        color: Theme.crust
        opacity: !session.single && !session.focused ? 0.28 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.medium } }
    }
    Rectangle {
        anchors.fill: parent
        radius: session.cardRadius
        color: "transparent"
        border.width: 2
        border.color: Theme.withAlpha(Theme.blue, 0.55)
        opacity: !session.single && session.focused ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.medium } }
    }

    // Something from another app is being dragged over the pane
    Rectangle {
        anchors.fill: parent
        radius: session.cardRadius
        color: Theme.withAlpha(Theme.blue, 0.1)
        border.width: 2
        border.color: Theme.blue
        opacity: term.dropHover ? 1 : 0
        visible: opacity > 0
        z: 6
        Behavior on opacity { NumberAnimation { duration: Theme.fast } }
        Rectangle {
            anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 14 }
            height: 34
            width: dropText.implicitWidth + 32
            radius: 17
            color: Theme.surfaceHigh
            Text {
                id: dropText
                anchors.centerIn: parent
                text: "Drop to paste"
                color: Theme.text
                font { family: Theme.uiFont; pixelSize: 12 }
            }
        }
    }

    // Shell integration: a mark beside each command's prompt, coloured by how it went.
    // Click one to select that command's output.
    Repeater {
        model: term.markers
        delegate: Item {
            id: mark
            required property var modelData
            x: term.x - (session.single ? 11 : 9)
            y: term.y + modelData.y
            width: 8
            height: term.cellHeight
            z: 4
            visible: modelData.y >= -2 && modelData.y < term.height - 2
            readonly property color tint: modelData.status === "failed" ? Theme.red
                                        : modelData.status === "running" ? Theme.blue
                                        : modelData.status === "ok" ? Theme.green : Theme.outline
            Rectangle {
                anchors.centerIn: parent
                width: markArea.containsMouse ? 6 : 4
                height: parent.height - 4
                radius: width / 2
                color: mark.tint
                opacity: mark.modelData.status === "ok" && !markArea.containsMouse ? 0.55 : 1
                Behavior on width { NumberAnimation { duration: Theme.fast; easing.type: Easing.OutBack } }
            }
            MouseArea {
                id: markArea
                anchors.fill: parent
                anchors.margins: -3
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: { term.selectCommandOutput(mark.modelData.index); term.forceActiveFocus() }
            }
            // What the mark means, on hover
            Rectangle {
                visible: markArea.containsMouse
                x: parent.width + 6
                anchors.verticalCenter: parent.verticalCenter
                width: tip.implicitWidth + 20; height: 26
                radius: 13
                color: Theme.surfaceHigh
                Text {
                    id: tip
                    anchors.centerIn: parent
                    text: (mark.modelData.status === "failed" ? "Failed, exit " + mark.modelData.exitCode
                          : mark.modelData.status === "running" ? "Running"
                          : mark.modelData.status === "ok" ? "Succeeded" : "Finished")
                          + " · click to select the output"
                    color: Theme.text
                    font { family: Theme.uiFont; pixelSize: 12 }
                }
            }
        }
    }

    ProgressLine {
        visible: session.showProgress && term.progressState > 0
        anchors { left: parent.left; right: parent.right; top: parent.top; leftMargin: session.cardRadius; rightMargin: session.cardRadius; topMargin: 3 }
        mode: term.progressState
        value: term.progressValue
        z: 5
    }

    // Bell: a brief yellow outline around the pane
    Rectangle {
        anchors.fill: parent
        radius: session.cardRadius
        color: "transparent"
        border.width: 2
        border.color: Theme.yellow
        opacity: bellFlash.running ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.fast } }
        Timer { id: bellFlash; interval: 180 }
    }

    // Size or font size, shown briefly in the corner when it changes
    Rectangle {
        anchors { right: parent.right; top: parent.top; rightMargin: 14; topMargin: 12 }
        height: 28
        width: badgeText.implicitWidth + 24
        radius: Theme.radiusFull
        color: Theme.surfaceHigh
        opacity: sizeBadge.running || zoomBadge.running ? 0.97 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.medium } }
        Text {
            id: badgeText
            anchors.centerIn: parent
            text: zoomBadge.running ? term.fontSize.toFixed(1) + " pt" : term.columns + " × " + term.rows
            color: Theme.subtext
            font { family: Theme.uiFont; pixelSize: 12; weight: Font.Medium }
        }
        Timer { id: sizeBadge; interval: 900 }
        Timer { id: zoomBadge; interval: 1200 }
    }

    // Grip: drag the pane by it, like a window
    HoverHandler { id: paneHover }
    Item {
        id: grip
        visible: session.canDrag
        z: 6
        width: 96; height: 16
        anchors { top: parent.top; horizontalCenter: parent.horizontalCenter }
        Rectangle {
            anchors.centerIn: parent
            anchors.verticalCenterOffset: -1
            width: gripArea.containsMouse || gripArea.pressed ? 44 : 32
            height: 5
            radius: 2.5
            color: gripArea.pressed ? Theme.blue : gripArea.containsMouse ? Theme.subtext : Theme.outline
            opacity: gripArea.containsMouse || gripArea.pressed ? 1
                   : paneHover.hovered && paneHover.point.position.y < 48 ? 0.8 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.fast } }
            Behavior on width { NumberAnimation { duration: Theme.fast; easing.type: Easing.OutBack } }
            Behavior on color { ColorAnimation { duration: Theme.fast } }
        }
        MouseArea {
            id: gripArea
            anchors.fill: parent
            hoverEnabled: true
            preventStealing: true
            cursorShape: dragging ? Qt.ClosedHandCursor : Qt.OpenHandCursor
            property bool dragging: false
            property point start
            onPressed: (mouse) => { start = Qt.point(mouse.x, mouse.y); dragging = false }
            onPositionChanged: (mouse) => {
                if (!pressed) return
                if (!dragging && Math.hypot(mouse.x - start.x, mouse.y - start.y) > 6) dragging = true
                if (!dragging) return
                const p = mapToItem(null, mouse.x, mouse.y)
                session.dragMoved(p.x, p.y)
            }
            onReleased: { if (dragging) session.dragEnded(); dragging = false }
            onCanceled: { if (dragging) session.dragEnded(); dragging = false }
        }
    }

    StickyCommand {
        term: term
        allowed: Prefs.stickyCommand && !searchBar.open
        anchors { left: parent.left; right: parent.right; top: parent.top; leftMargin: 8; rightMargin: 8; topMargin: 5 }
        height: Math.max(24, term.y + term.cellHeight - 5) // exactly over the first line
        z: 5
        onSaid: (message) => session.say(message)
    }

    SearchBar {
        id: searchBar
        term: term
        width: Math.min(404, session.width - 24)
        anchors { right: parent.right; top: parent.top; rightMargin: 12; topMargin: 10 }
        z: 5
        onClosed: if (session.focused) term.forceActiveFocus()
    }

    // Scrollbar: a slim pill that appears while scrolling or when hovered
    Item {
        id: scrollbar
        anchors { right: parent.right; top: parent.top; bottom: parent.bottom; rightMargin: 4; topMargin: 14; bottomMargin: 14 }
        width: 12
        visible: !term.altScreen && term.scrollbackSize > 0
        readonly property real total: term.scrollbackSize + term.rows
        readonly property real thumbH: Math.max(36, height * term.rows / total)
        readonly property real fromTop: term.scrollbackSize - term.scrollPosition
        property bool shown: searchBar.open || hideTimer.running || barArea.containsMouse || barArea.pressed

        function poke() { if (term.scrollPosition > 0 || hideTimer.running) hideTimer.restart() }
        Timer { id: hideTimer; interval: 1100 }

        Rectangle {
            anchors.right: parent.right
            width: barArea.containsMouse || barArea.pressed ? 8 : 5
            radius: width / 2
            height: scrollbar.thumbH
            y: scrollbar.total > term.rows
               ? (scrollbar.height - height) * scrollbar.fromTop / (scrollbar.total - term.rows) : 0
            color: barArea.pressed ? Theme.blue : Theme.outline
            opacity: scrollbar.shown ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.medium } }
            Behavior on width { NumberAnimation { duration: Theme.fast } }
        }
        // Where the search matches are, the current one standing out
        Repeater {
            model: searchBar.open ? term.searchMarks : []
            delegate: Rectangle {
                required property real modelData
                anchors.right: parent.right
                y: modelData * scrollbar.height
                width: 8; height: 2
                radius: 1
                color: Theme.yellow
                opacity: 0.75
            }
        }
        Rectangle {
            visible: searchBar.open && term.searchMark >= 0
            anchors.right: parent.right
            y: term.searchMark * scrollbar.height - 1
            width: 12; height: 4
            radius: 2
            color: Theme.orange
        }
        MouseArea {
            id: barArea
            anchors.fill: parent
            hoverEnabled: true
            function jump(my) {
                const frac = Math.max(0, Math.min(1, (my - scrollbar.thumbH / 2) / (scrollbar.height - scrollbar.thumbH)))
                term.scrollTo(term.scrollbackSize * (1 - frac), false)
            }
            onPressed: (mouse) => jump(mouse.y)
            onPositionChanged: (mouse) => { if (pressed) jump(mouse.y) }
        }
    }

    // Back to the bottom: a cookie button while reading the scrollback
    Item {
        width: 44; height: 44
        anchors { right: parent.right; bottom: parent.bottom; rightMargin: 22; bottomMargin: 18 }
        property bool shown: term.scrollPosition > 0.5 && !term.altScreen
        opacity: shown ? 1 : 0
        scale: shown ? (jumpArea.pressed ? 0.9 : 1) : 0.6
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.fast } }
        Behavior on scale { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutBack; easing.overshoot: 1.6 } }

        Cookie {
            anchors.fill: parent
            color: jumpArea.containsMouse ? Theme.cyan : Theme.blue
            rotation: jumpArea.containsMouse ? 20 : 0
            Behavior on rotation { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutBack } }
        }
        Text {
            anchors.centerIn: parent
            text: "↓"
            color: Theme.base
            font { family: Theme.uiFont; pixelSize: 20; weight: Font.Bold }
        }
        MouseArea {
            id: jumpArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: { term.scrollToBottom(); term.forceActiveFocus() }
        }
    }

    // Hint mode: how it works, at the bottom while it's on
    Rectangle {
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 14 }
        height: 34
        width: hintRow.implicitWidth + 32
        radius: 17
        color: Theme.surfaceHigh
        border.width: 1
        border.color: Theme.withAlpha(Theme.yellow, 0.5)
        opacity: term.hintMode ? 1 : 0
        scale: term.hintMode ? 1 : 0.9
        visible: opacity > 0
        z: 6
        Behavior on opacity { NumberAnimation { duration: Theme.fast } }
        Behavior on scale { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutBack; easing.overshoot: 1.5 } }
        Row {
            id: hintRow
            anchors.centerIn: parent
            spacing: 14
            Text { text: term.hintCount + (term.hintCount === 1 ? " pick" : " picks"); color: Theme.yellow; font { family: Theme.uiFont; pixelSize: 12; weight: Font.DemiBold } }
            Text { text: "letter: open"; color: Theme.subtext; font { family: Theme.uiFont; pixelSize: 12 } }
            Text { text: "Shift+letter: copy"; color: Theme.subtext; font { family: Theme.uiFont; pixelSize: 12 } }
            Text { text: "Esc: cancel"; color: Theme.muted; font { family: Theme.uiFont; pixelSize: 12 } }
        }
    }

    // What a hint did ("Copied …", "Opening …")
    Rectangle {
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 14 }
        height: 34
        width: Math.min(toast.implicitWidth + 32, session.width - 40)
        radius: 17
        color: Theme.surfaceHigh
        opacity: toastTimer.running && !term.hintMode ? 1 : 0
        visible: opacity > 0
        z: 6
        Behavior on opacity { NumberAnimation { duration: Theme.medium } }
        Text {
            id: toast
            anchors.centerIn: parent
            width: Math.min(implicitWidth, session.width - 72)
            elide: Text.ElideMiddle
            color: Theme.text
            font { family: Theme.uiFont; pixelSize: 12 }
        }
        Timer { id: toastTimer; interval: 1600 }
    }

    // Link under the mouse, browser-style
    Rectangle {
        id: linkHint
        property bool shown: term.hoveredLink.length > 0
        anchors { left: parent.left; bottom: parent.bottom; leftMargin: 14; bottomMargin: 12 }
        height: 30
        width: Math.min(linkRow.implicitWidth + 28, parent.width - 120)
        radius: Theme.radiusFull
        color: Theme.surfaceHigh
        opacity: shown ? 0.97 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.fast } }

        Row {
            id: linkRow
            anchors { left: parent.left; leftMargin: 14; verticalCenter: parent.verticalCenter }
            spacing: 10
            Text {
                text: term.hoveredLink
                width: Math.min(implicitWidth, session.width - 120 - 28 - ctrlText.implicitWidth - 10)
                elide: Text.ElideMiddle
                color: Theme.blue
                font { family: Theme.uiFont; pixelSize: 12 }
            }
            Text {
                id: ctrlText
                text: "Ctrl+click to open"
                color: Theme.muted
                font { family: Theme.uiFont; pixelSize: 12 }
            }
        }
    }
}
