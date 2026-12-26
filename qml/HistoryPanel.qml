import QtQuick
import Terminaali

// The commands run in the focused pane, newest first (needs shell integration). Slides in
// from the right and stays open until closed, following the pane you're in.
Rectangle {
    id: panel
    property var session: null
    readonly property var term: session ? session.term : null
    property bool open: false
    property bool failedOnly: false
    property var entries: []
    signal closed
    signal saveRequested(string text, string command)

    function show() { reload(); list.currentIndex = 0; list.positionViewAtBeginning(); open = true; field.forceActiveFocus(); field.selectAll() }
    function hide() { if (open) { open = false; closed() } }

    function reload() {
        const all = term ? term.commandHistory() : []
        const words = field.text.toLowerCase().split(" ").filter(w => w.length > 0)
        const y = list.contentY
        const keep = list.currentIndex
        entries = all.filter(e => (!failedOnly || e.status === "failed")
                             && words.every(w => e.text.toLowerCase().indexOf(w) >= 0))
        list.contentY = Math.max(0, Math.min(y, list.contentHeight - list.height))
        list.currentIndex = Math.min(keep, entries.length - 1)
    }
    onTermChanged: reload()
    onFailedOnlyChanged: { reload(); list.currentIndex = 0; list.positionViewAtBeginning() }
    Connections { target: panel.term; function onHistoryChanged() { panel.reload() } function onCommandsChanged() { panel.reload() } }

    function duration(s) {
        if (s < 0) return ""
        if (s < 1) return Math.max(1, Math.round(s * 1000)) + " ms"
        if (s < 60) return s.toFixed(1) + " s"
        if (s < 3600) return Math.floor(s / 60) + " min " + Math.round(s % 60) + " s"
        return Math.floor(s / 3600) + " h " + Math.round(s % 3600 / 60) + " min"
    }
    function when(ms) {
        const d = new Date(ms), now = new Date()
        return Qt.formatDateTime(d, d.toDateString() === now.toDateString() ? "HH:mm" : "d MMM HH:mm")
    }
    function where(dir) {
        const home = session ? session.homeDirectory : ""
        return home.length > 0 && (dir === home || dir.indexOf(home + "/") === 0) ? "~" + dir.substring(home.length) : dir
    }
    function say(message) { help.message = message; messageTimer.restart() }
    Timer { id: messageTimer; interval: 2200 }
    function jump(e) { if (e && !term.jumpToCommand(e.id)) say("That one's no longer in the scrollback") }
    function enter(e, run) {
        if (!e) return
        const problem = term.enterCommand(e.text, run)
        if (problem.length > 0) say(problem)
        else term.forceActiveFocus()
    }

    radius: Theme.radiusLarge
    color: Theme.surface
    border.width: 1
    border.color: Theme.surfaceHigh
    opacity: open ? 1 : 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: Theme.fast } }
    transform: Translate { x: panel.open ? 0 : 40; Behavior on x { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutBack; easing.overshoot: 1.2 } } }
    // Swallow clicks so the panes underneath don't get them
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; hoverEnabled: true; onWheel: (w) => w.accepted = true }

    Text {
        id: title
        anchors { left: parent.left; leftMargin: 22; verticalCenter: closeButton.verticalCenter }
        text: "Command history"
        color: Theme.text
        font { family: Theme.uiFont; pixelSize: 17; weight: Font.DemiBold }
    }
    Rectangle {
        id: closeButton
        anchors { right: parent.right; top: parent.top; margins: 12 }
        width: 34; height: 34
        radius: closeArea.pressed ? 10 : 17
        color: closeArea.containsMouse ? Theme.surfaceHigh : "transparent"
        Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutBack } }
        Behavior on color { ColorAnimation { duration: Theme.fast } }
        Text { anchors.centerIn: parent; text: "✕"; color: closeArea.containsMouse ? Theme.text : Theme.subtext; font { family: Theme.uiFont; pixelSize: 14; weight: Font.DemiBold } }
        MouseArea { id: closeArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: panel.hide() }
    }

    Rectangle {
        id: filter
        anchors { left: parent.left; right: parent.right; top: closeButton.bottom; margins: 14; topMargin: 10 }
        height: 40
        radius: 20
        color: Theme.base
        TextInput {
            id: field
            anchors { left: parent.left; right: parent.right; leftMargin: 18; rightMargin: 18; verticalCenter: parent.verticalCenter }
            color: Theme.text
            selectionColor: Theme.selection
            selectedTextColor: Theme.text
            font { family: Theme.uiFont; pixelSize: 14 }
            clip: true
            Text { visible: field.text.length === 0; text: "Filter"; color: Theme.muted; font: field.font }
            onTextChanged: { panel.reload(); list.currentIndex = 0; list.positionViewAtBeginning() }
            Keys.onUpPressed: list.decrementCurrentIndex()
            Keys.onDownPressed: list.incrementCurrentIndex()
            Keys.onEscapePressed: panel.hide()
            function act(e) {
                const chosen = panel.entries[list.currentIndex]
                if (e.modifiers & Qt.ControlModifier) panel.enter(chosen, true)
                else if (e.modifiers & Qt.ShiftModifier) panel.enter(chosen, false)
                else panel.jump(chosen)
            }
            Keys.onReturnPressed: (e) => act(e)
            Keys.onEnterPressed: (e) => act(e)
        }
    }
    Segmented {
        id: which
        anchors { left: parent.left; leftMargin: 14; top: filter.bottom; topMargin: 10 }
        options: [{ label: "All", value: false }, { label: "Failed", value: true }]
        value: panel.failedOnly
        onPicked: (v) => panel.failedOnly = v
    }
    Text {
        anchors { right: parent.right; rightMargin: 22; verticalCenter: which.verticalCenter }
        text: panel.entries.length === 0 ? "" : panel.entries.length === 1 ? "1 command" : panel.entries.length + " commands"
        color: Theme.muted
        font { family: Theme.uiFont; pixelSize: 12 }
    }

    component Action: Rectangle {
        id: action
        property string label
        signal clicked
        width: actionText.implicitWidth + 22; height: 26
        radius: actionArea.pressed ? 8 : 13
        color: actionArea.containsMouse ? Theme.primaryContainer : Theme.surface
        Behavior on radius { NumberAnimation { duration: Theme.fast } }
        Behavior on color { ColorAnimation { duration: Theme.fast } }
        Text {
            id: actionText
            anchors.centerIn: parent
            text: action.label
            color: actionArea.containsMouse ? Theme.blue : Theme.subtext
            font { family: Theme.uiFont; pixelSize: 12; weight: Font.Medium }
        }
        MouseArea { id: actionArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: action.clicked() }
    }

    ListView {
        id: list
        anchors { left: parent.left; right: parent.right; top: which.bottom; bottom: help.top; leftMargin: 10; rightMargin: 10; topMargin: 10; bottomMargin: 6 }
        clip: true
        spacing: 2
        model: panel.entries
        boundsBehavior: Flickable.StopAtBounds
        highlightMoveDuration: 0
        currentIndex: 0
        delegate: Rectangle {
            id: row
            required property var modelData
            required property int index
            readonly property bool chosen: ListView.isCurrentItem
            readonly property bool failed: modelData.status === "failed"
            width: ListView.view.width
            height: texts.height + 20
            radius: Theme.radiusMedium
            color: chosen ? Theme.surfaceHigh : rowHover.hovered ? Theme.withAlpha(Theme.surfaceHigh, 0.5) : "transparent"
            Behavior on color { ColorAnimation { duration: Theme.fast } }
            HoverHandler { id: rowHover }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: { list.currentIndex = row.index; panel.jump(row.modelData) }
            }
            Rectangle {
                x: 10
                y: 12
                width: 4; height: 18; radius: 2
                color: row.failed ? Theme.red : row.modelData.status === "running" ? Theme.blue
                     : row.modelData.status === "ok" ? Theme.green : Theme.outline
            }
            Column {
                id: texts
                anchors { left: parent.left; leftMargin: 26; right: parent.right; rightMargin: 14; top: parent.top; topMargin: 10 }
                spacing: 4
                Text {
                    width: parent.width
                    text: row.modelData.text
                    textFormat: Text.PlainText
                    color: Theme.text
                    wrapMode: Text.WrapAnywhere
                    maximumLineCount: row.chosen ? 6 : 2
                    elide: Text.ElideRight
                    font { family: Prefs.termFontName; pixelSize: 13 }
                }
                Text {
                    width: parent.width
                    text: [row.failed ? "exit " + row.modelData.exitCode : row.modelData.status === "running" ? "running" : "",
                           panel.duration(row.modelData.seconds), panel.when(row.modelData.started),
                           panel.where(row.modelData.directory)].filter(t => t.length > 0).join("  ·  ")
                    textFormat: Text.PlainText
                    elide: Text.ElideMiddle
                    color: row.failed ? Theme.red : Theme.muted
                    font { family: Theme.uiFont; pixelSize: 12 }
                }
                Flow { // goes on to a second row in a narrow panel
                    width: parent.width
                    visible: row.chosen
                    topPadding: 4
                    spacing: 6
                    Action { label: "Run again"; onClicked: panel.enter(row.modelData, true) }
                    Action { label: "Edit"; onClicked: panel.enter(row.modelData, false) }
                    Action { label: "Copy"; onClicked: { panel.term.copyText(row.modelData.text); panel.say("Copied the command") } }
                    Action {
                        label: "Copy output"
                        visible: row.modelData.reachable
                        onClicked: panel.say(panel.term.copyOutputOf(row.modelData.id) ? "Copied the output" : "It printed nothing")
                    }
                    Action {
                        label: "Save output"
                        visible: row.modelData.reachable
                        onClicked: {
                            const text = panel.term.outputOf(row.modelData.id)
                            if (text.length > 0) panel.saveRequested(text, row.modelData.text)
                            else panel.say("It printed nothing")
                        }
                    }
                }
            }
        }
    }

    // Nothing to list: why
    Text {
        visible: panel.entries.length === 0
        anchors { left: parent.left; right: parent.right; margins: 28; verticalCenter: list.verticalCenter }
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        text: field.text.length > 0 ? "No commands match"
            : panel.failedOnly ? "No failed commands"
            : panel.term && !panel.term.hasShellIntegration
              ? "Commands show up here when shell integration is on in this pane. Fish has it by itself in new tabs; "
                + "bash and zsh need a line in their settings (see Settings → Shell integration)."
            : "Commands you run in this pane show up here"
        color: Theme.textMuted
        font { family: Theme.uiFont; pixelSize: 13 }
    }

    Text {
        id: help
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: 22; rightMargin: 22; bottomMargin: 14 }
        property string message // what just happened, for a moment
        text: messageTimer.running ? message : "Enter: jump to it  ·  Shift+Enter: edit  ·  Ctrl+Enter: run again"
        elide: Text.ElideRight
        color: messageTimer.running ? Theme.yellow : Theme.muted
        font { family: Theme.uiFont; pixelSize: 12 }
    }
}
