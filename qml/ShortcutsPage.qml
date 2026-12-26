import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Templates as T
import Terminaali
import TerminaaliCore

// Every shortcut, with its keys as chips: click one to press new keys, × to take it away
Rectangle {
    id: page
    property bool open: false
    signal closed

    function show() { open = true; filter.text = ""; flick.contentY = 0; filter.forceActiveFocus() }
    function hide() { if (open) { open = false; closed() } }

    color: Theme.base
    radius: Theme.radiusLarge
    opacity: open ? 1 : 0
    visible: opacity > 0
    transform: Translate { x: page.open ? 0 : 24; Behavior on x { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutCubic } } }
    Behavior on opacity { NumberAnimation { duration: Theme.medium } }
    Keys.onEscapePressed: hide()
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; hoverEnabled: true; onWheel: (w) => w.accepted = true }

    // By name or by keys, in any order: "tab", "ctrl shift e"
    function matches(action, group) {
        const words = filter.text.toLowerCase().split(/[\s]+/).filter(w => w.length > 0)
        const all = (action.name + " " + group + " " + action.keys.map(k => k.label).join(" ")).toLowerCase()
        return words.every(w => all.indexOf(w) >= 0)
    }

    component PillButton: Rectangle {
        id: pill
        property string label
        property bool filled: false
        property color tint: Theme.blue
        signal clicked
        width: pillText.implicitWidth + 36; height: 40
        radius: pillArea.pressed ? 12 : 20
        opacity: enabled ? 1 : 0.4
        color: filled ? (pillArea.containsMouse ? Qt.lighter(tint, 1.08) : tint) : pillArea.containsMouse ? Theme.surfaceHigh : "transparent"
        Behavior on radius { NumberAnimation { duration: Theme.fast } }
        Text { id: pillText; anchors.centerIn: parent; text: pill.label; color: pill.filled ? Theme.crust : pill.tint; font { family: Theme.uiFont; pixelSize: 14; weight: Font.DemiBold } }
        MouseArea { id: pillArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: pill.clicked() }
    }

    component RoundGlyph: Rectangle {
        id: round
        property string glyph
        property string hint
        signal clicked
        width: 30; height: 30
        radius: roundArea.pressed ? 9 : 15
        color: roundArea.containsMouse ? Theme.surfaceHigh : "transparent"
        Behavior on radius { NumberAnimation { duration: Theme.fast } }
        Behavior on color { ColorAnimation { duration: Theme.fast } }
        Text { anchors.centerIn: parent; text: round.glyph; color: roundArea.containsMouse ? Theme.text : Theme.textMuted; font { family: Theme.uiFont; pixelSize: 16 } }
        MouseArea { id: roundArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: round.clicked() }
        Rectangle {
            visible: roundArea.containsMouse
            z: 5
            anchors { right: parent.right; bottom: parent.top; bottomMargin: 2 }
            width: hintText.implicitWidth + 20; height: 26
            radius: 13
            color: Theme.surfaceHigh
            Text { id: hintText; anchors.centerIn: parent; text: round.hint; color: Theme.text; font { family: Theme.uiFont; pixelSize: 12 } }
        }
    }

    // ---- header

    Item {
        id: header
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: 72
        Rectangle {
            id: back
            width: 40; height: 40
            radius: backArea.pressed ? 12 : 20
            anchors { left: parent.left; leftMargin: 16; verticalCenter: parent.verticalCenter }
            color: backArea.containsMouse ? Theme.surfaceHigh : "transparent"
            Behavior on radius { NumberAnimation { duration: Theme.fast } }
            Text { anchors.centerIn: parent; text: "←"; color: Theme.text; font { family: Theme.uiFont; pixelSize: 20 } }
            MouseArea { id: backArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: page.hide() }
        }
        Text {
            anchors { left: back.right; leftMargin: 12; verticalCenter: parent.verticalCenter }
            text: "Shortcuts"
            color: Theme.text
            font { family: Theme.uiFont; pixelSize: 24; weight: Font.DemiBold }
        }
        PillButton {
            anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
            label: "Reset all"
            tint: Theme.red
            enabled: Shortcuts.groups.some(g => g.actions.some(a => a.changed))
            onClicked: Shortcuts.resetAll()
        }
    }

    // ---- list

    Rectangle {
        id: filterBox
        width: content.width
        x: content.x
        anchors.top: header.bottom
        height: 42
        radius: 21
        color: Theme.surface
        TextInput {
            id: filter
            anchors { left: parent.left; right: parent.right; leftMargin: 20; rightMargin: 20; verticalCenter: parent.verticalCenter }
            color: Theme.text
            selectionColor: Theme.selection
            selectedTextColor: Theme.text
            font { family: Theme.uiFont; pixelSize: 14 }
            clip: true
            Text { visible: filter.text.length === 0; text: "Filter by name or keys"; color: Theme.muted; font: filter.font }
            onTextChanged: flick.contentY = 0
            Keys.onEscapePressed: page.hide()
        }
    }

    Flickable {
        id: flick
        anchors { left: parent.left; right: parent.right; top: filterBox.bottom; bottom: parent.bottom; topMargin: 16; bottomMargin: 8 }
        contentHeight: content.height + 40
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollIndicator.vertical: ScrollIndicator { }

        Column {
            id: content
            width: Math.min(720, flick.width - 48)
            x: (flick.width - width) / 2
            spacing: 26

            Repeater {
                model: Shortcuts.groups.length
                delegate: Column {
                    id: group
                    required property int index
                    readonly property var info: Shortcuts.groups[index]
                    readonly property var actions: info.actions.filter(a => page.matches(a, info.title))
                    visible: actions.length > 0
                    width: content.width
                    spacing: 10
                    Text {
                        text: group.info.title
                        color: Theme.blue
                        font { family: Theme.uiFont; pixelSize: 13; weight: Font.DemiBold }
                        leftPadding: 18
                    }
                    Rectangle {
                        width: parent.width
                        height: rows.height
                        radius: 22
                        color: Theme.surface
                        Column {
                            id: rows
                            width: parent.width
                            Repeater {
                                model: group.actions
                                delegate: Item {
                                    id: row
                                    required property var modelData
                                    required property int index
                                    width: rows.width
                                    height: Math.max(52, chips.height + 16)
                                    // Thin gaps between rows, in the page colour
                                    Rectangle { visible: row.index > 0; width: parent.width; height: 2; color: Theme.base }
                                    Text {
                                        anchors { left: parent.left; leftMargin: 20; right: chips.left; rightMargin: 16; verticalCenter: parent.verticalCenter }
                                        text: row.modelData.name
                                        color: Theme.text
                                        wrapMode: Text.Wrap
                                        font { family: Theme.uiFont; pixelSize: 14; weight: Font.Medium }
                                    }
                                    Flow {
                                        id: chips
                                        anchors { right: buttons.left; rightMargin: 6; verticalCenter: parent.verticalCenter }
                                        // As wide as what's in it, up to a bit over half the row
                                        width: Math.min(row.width * 0.55, needed)
                                        readonly property real needed: {
                                            let w = 0
                                            for (let i = 0; i < repeater.count; ++i) w += (repeater.itemAt(i) ? repeater.itemAt(i).width : 0) + (i > 0 ? spacing : 0)
                                            return w + 1
                                        }
                                        spacing: 6
                                        layoutDirection: Qt.RightToLeft
                                        Repeater {
                                            id: repeater
                                            // Laid out from the right, so the first ends up leftmost
                                            model: row.modelData.keys.slice().reverse()
                                            delegate: Rectangle {
                                                id: chip
                                                required property var modelData
                                                width: chipText.implicitWidth + 40; height: 30
                                                radius: chipArea.pressed ? 9 : 15
                                                color: chipArea.containsMouse || removeArea.containsMouse ? Theme.primaryContainer : Theme.surfaceHigh
                                                Behavior on radius { NumberAnimation { duration: Theme.fast } }
                                                Behavior on color { ColorAnimation { duration: Theme.fast } }
                                                Text {
                                                    id: chipText
                                                    anchors { left: parent.left; leftMargin: 13; verticalCenter: parent.verticalCenter }
                                                    text: chip.modelData.label
                                                    color: row.modelData.changed ? Theme.blue : Theme.subtext
                                                    font { family: Theme.uiFont; pixelSize: 13; weight: Font.Medium }
                                                }
                                                MouseArea {
                                                    id: chipArea
                                                    anchors.fill: parent
                                                    hoverEnabled: true
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: recorder.ask(row.modelData.id, row.modelData.name, chip.modelData.keys)
                                                }
                                                Text {
                                                    anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
                                                    text: "✕"
                                                    color: removeArea.containsMouse ? Theme.red : Theme.muted
                                                    font { family: Theme.uiFont; pixelSize: 11 }
                                                    MouseArea {
                                                        id: removeArea
                                                        anchors { fill: parent; margins: -8 }
                                                        hoverEnabled: true
                                                        cursorShape: Qt.PointingHandCursor
                                                        onClicked: Shortcuts.remove(row.modelData.id, chip.modelData.keys)
                                                    }
                                                }
                                            }
                                        }
                                    }
                                    Row {
                                        id: buttons
                                        anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
                                        width: 62 // the same with and without the reset button, so the chips line up
                                        layoutDirection: Qt.RightToLeft
                                        spacing: 2
                                        RoundGlyph { glyph: "+"; hint: "Add keys"; onClicked: recorder.ask(row.modelData.id, row.modelData.name, "") }
                                        RoundGlyph { visible: row.modelData.changed; glyph: "↺"; hint: "Back to the default"; onClicked: Shortcuts.reset(row.modelData.id) }
                                    }
                                }
                            }
                        }
                    }
                }
            }
            Text {
                visible: !Shortcuts.groups.some(g => g.actions.some(a => page.matches(a, g.title)))
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: "No shortcuts match"
                color: Theme.textMuted
                font { family: Theme.uiFont; pixelSize: 13 }
            }
        }
    }

    // ---- press the new keys

    Popup {
        id: recorder
        property string action
        property string actionName
        property string replacing  // the keys being changed, or "" to add some
        property string keys       // what was pressed
        property string label
        readonly property string problem: keys.length > 0 ? Shortcuts.problemWith(keys) : ""
        readonly property string owner: keys.length > 0 ? Shortcuts.ownerOf(keys) : ""
        readonly property bool usable: keys.length > 0 && problem.length === 0

        function ask(id, name, old) {
            action = id; actionName = name; replacing = old
            keys = ""; label = ""
            open()
        }
        function save() {
            if (!usable) return
            Shortcuts.assign(action, keys, replacing)
            close()
        }
        onOpened: Shortcuts.recording = true
        onAboutToHide: Shortcuts.recording = false
        onClosed: filter.forceActiveFocus()
        Component.onDestruction: Shortcuts.recording = false

        Connections {
            target: Shortcuts
            enabled: recorder.opened
            function onRecorded(keys, label) {
                if (keys === "Esc") { recorder.close(); return }
                // Enter keeps what was pressed before it
                if (keys === "Return" && recorder.usable) { recorder.save(); return }
                recorder.keys = keys
                recorder.label = label
            }
            // Holding down a modifier starts over; letting go of it keeps what was pressed
            function onModifiersHeld(label, pressed) {
                if (pressed) recorder.keys = ""
                if (recorder.keys.length === 0) recorder.label = label.length > 0 ? label + "…" : ""
            }
        }

        parent: T.Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(420, parent ? parent.width - 40 : 420)
        padding: 24
        modal: true
        focus: true
        closePolicy: Popup.CloseOnPressOutside
        T.Overlay.modal: Item { // see ConfirmDialog
            Rectangle {
                anchors.fill: parent
                color: "#99000000"
                NumberAnimation on opacity { from: 0; to: 1; duration: Theme.fast }
            }
        }
        enter: Transition {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.fast }
            NumberAnimation { property: "scale"; from: 0.88; to: 1; duration: Theme.medium; easing.type: Easing.OutBack; easing.overshoot: 1.5 }
        }
        exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: Theme.fast } }
        background: Rectangle { radius: Theme.radiusLarge; color: Theme.surface; border.width: 1; border.color: Theme.surfaceHigh }

        contentItem: Column {
            spacing: 16
            Text {
                width: parent.width
                text: recorder.actionName
                color: Theme.text
                wrapMode: Text.Wrap
                font { family: Theme.uiFont; pixelSize: 20; weight: Font.DemiBold }
            }
            Rectangle {
                width: parent.width
                height: 72
                radius: 22
                color: Theme.base
                border.width: 2
                border.color: recorder.problem.length > 0 ? Theme.red : recorder.usable ? Theme.blue : Theme.surfaceHigh
                Behavior on border.color { ColorAnimation { duration: Theme.fast } }
                Text {
                    anchors.centerIn: parent
                    text: recorder.label.length > 0 ? recorder.label : "Press the new keys"
                    color: recorder.label.length > 0 ? Theme.text : Theme.muted
                    font { family: Theme.uiFont; pixelSize: recorder.label.length > 0 ? 22 : 15; weight: Font.DemiBold }
                }
            }
            Text {
                width: parent.width
                text: recorder.problem.length > 0 ? recorder.problem
                    : recorder.owner.length > 0 && recorder.owner !== recorder.action
                      ? "Now used for “" + Shortcuts.name(recorder.owner) + "”, which will lose it"
                    : recorder.owner === recorder.action && recorder.keys.length > 0 && recorder.keys !== recorder.replacing
                      ? "It already has these"
                    : recorder.usable && Shortcuts.warningAbout(recorder.keys).length > 0 ? Shortcuts.warningAbout(recorder.keys)
                    : "Enter saves, Esc cancels. Keys that Hyprland or another program takes first don't get here."
                color: recorder.problem.length > 0 ? Theme.red
                     : recorder.usable && (recorder.owner.length > 0 || Shortcuts.warningAbout(recorder.keys).length > 0) ? Theme.yellow : Theme.textMuted
                wrapMode: Text.Wrap
                font { family: Theme.uiFont; pixelSize: 13 }
            }
            Row {
                anchors.right: parent.right
                spacing: 8
                PillButton { label: "Cancel"; onClicked: recorder.close() }
                PillButton { label: "Save"; filled: true; enabled: recorder.usable; onClicked: recorder.save() }
            }
        }
    }
}
