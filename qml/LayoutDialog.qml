import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Templates as T
import Terminaali

// Naming a layout and going over what each of its panes starts with, before it's saved
Popup {
    id: dialog
    property var layout: null       // being edited: only this copy changes until it's saved
    property string original: ""    // the name it had, or "" for a new one
    property var rows: []           // [{ title, leaf }], a pane each
    signal saved(string name)
    signal failed

    readonly property string newName: nameField.text.trim()
    readonly property bool taken: opened && newName.length > 0 && newName.toLowerCase() !== original.toLowerCase()
                                  && !!Layouts.find(newName)

    function edit(data, name) {
        Layouts.reload()
        layout = JSON.parse(JSON.stringify(data))
        original = name || ""
        const list = []
        layout.tabs.forEach((t, i) => {
            const panes = Layouts.leavesOf(t.tree)
            panes.forEach((leaf, j) => list.push({
                title: (t.title && t.title.length > 0 ? t.title : "Tab " + (i + 1)) + (panes.length > 1 ? "  ·  pane " + (j + 1) : ""),
                leaf: leaf
            }))
        })
        rows = list
        nameField.text = original
        open()
        nameField.forceActiveFocus()
        nameField.selectAll()
    }
    function save() {
        if (newName.length === 0) { nameField.forceActiveFocus(); return }
        layout.name = newName
        const ok = Layouts.save(layout, original)
        close()
        if (ok) saved(newName)
        else failed()
    }

    parent: T.Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(560, parent ? parent.width - 40 : 560)
    padding: 24
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape

    // The fade is on a child: a Behavior on the overlay's own opacity crashes Qt when the
    // program ends while the dialog is open
    T.Overlay.modal: Item {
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
    background: Rectangle {
        radius: Theme.radiusLarge
        color: Theme.surface
        border.width: 1
        border.color: Theme.surfaceHigh
    }

    component Field: Rectangle {
        id: box
        property alias text: input.text
        property alias input: input
        property string hint
        property bool mono: false
        property color fill: Theme.surface
        signal edited(string text)
        function selectAll() { input.selectAll() }
        height: 38
        radius: input.activeFocus ? 12 : 19
        color: fill
        border.width: input.activeFocus ? 2 : 0
        border.color: Theme.blue
        Behavior on radius { NumberAnimation { duration: Theme.fast } }
        TextInput {
            id: input
            anchors { left: parent.left; right: parent.right; leftMargin: 16; rightMargin: 16; verticalCenter: parent.verticalCenter }
            color: Theme.text
            clip: true
            selectionColor: Theme.selection
            selectedTextColor: Theme.text
            activeFocusOnTab: true
            onActiveFocusChanged: if (!activeFocus) cursorPosition = 0 // show the start of a long one
            Component.onCompleted: cursorPosition = 0
            font { family: box.mono ? Prefs.termFontName : Theme.uiFont; pixelSize: 14 }
            onTextEdited: box.edited(text)
            Keys.onReturnPressed: dialog.save()
            Keys.onEnterPressed: dialog.save()
            Text { visible: input.text.length === 0; text: box.hint; color: Theme.muted; font: input.font }
        }
    }

    contentItem: Column {
        spacing: 14
        Text {
            width: parent.width
            text: dialog.original.length > 0 ? "Edit layout" : "Save as a layout"
            color: Theme.text
            font { family: Theme.uiFont; pixelSize: 20; weight: Font.DemiBold }
        }
        Field {
            id: nameField
            width: parent.width
            fill: Theme.base
            hint: "Name"
            function forceActiveFocus() { input.forceActiveFocus() }
        }
        Text {
            width: parent.width
            text: "Each pane opens a shell in its folder and runs the command, if there is one. When the command ends, the shell stays."
            color: Theme.textMuted
            wrapMode: Text.Wrap
            font { family: Theme.uiFont; pixelSize: 12 }
        }
        Flickable {
            width: parent.width
            height: Math.min(contentHeight, Math.max(90, (dialog.parent ? dialog.parent.height : 600) - 330))
            contentHeight: paneColumn.height
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollIndicator.vertical: ScrollIndicator { }
            Column {
                id: paneColumn
                width: parent.width
                spacing: 8
                Repeater {
                    model: dialog.rows.length
                    delegate: Rectangle {
                        id: paneRow
                        required property int index
                        readonly property var row: dialog.rows[index] || null
                        width: paneColumn.width
                        height: paneFields.height + 24
                        radius: Theme.radiusMedium
                        color: Theme.base
                        Column {
                            id: paneFields
                            x: 12; y: 12
                            width: parent.width - 24
                            spacing: 6
                            Text {
                                leftPadding: 6
                                width: parent.width
                                text: paneRow.row ? paneRow.row.title : ""
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                color: Theme.blue
                                font { family: Theme.uiFont; pixelSize: 12; weight: Font.DemiBold }
                            }
                            Row {
                                width: parent.width
                                spacing: 6
                                Field {
                                    width: (parent.width - 6) * 0.45
                                    mono: true
                                    hint: "~"
                                    text: paneRow.row ? paneRow.row.leaf.dir || "" : ""
                                    onEdited: (t) => paneRow.row.leaf.dir = t
                                }
                                Field {
                                    width: (parent.width - 6) * 0.55
                                    mono: true
                                    hint: "No command"
                                    text: paneRow.row ? paneRow.row.leaf.command || "" : ""
                                    onEdited: (t) => paneRow.row.leaf.command = t
                                }
                            }
                        }
                    }
                }
            }
        }
        Item {
            width: parent.width
            height: 40
            Text {
                anchors { left: parent.left; right: buttons.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
                visible: dialog.taken
                text: "Replaces the one you have with this name"
                color: Theme.yellow
                wrapMode: Text.Wrap
                font { family: Theme.uiFont; pixelSize: 12 }
            }
            Row {
                id: buttons
                anchors.right: parent.right
                spacing: 8
                Rectangle {
                    width: cancelLabel.implicitWidth + 40; height: 40
                    radius: cancelArea.pressed ? 12 : 20
                    color: cancelArea.containsMouse ? Theme.surfaceHigh : "transparent"
                    Behavior on radius { NumberAnimation { duration: Theme.fast } }
                    Text { id: cancelLabel; anchors.centerIn: parent; text: "Cancel"; color: Theme.blue; font { family: Theme.uiFont; pixelSize: 14; weight: Font.DemiBold } }
                    MouseArea { id: cancelArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: dialog.close() }
                }
                Rectangle {
                    width: saveLabel.implicitWidth + 40; height: 40
                    radius: saveArea.pressed ? 12 : 20
                    color: saveArea.containsMouse ? Qt.lighter(Theme.blue, 1.08) : Theme.blue
                    opacity: dialog.newName.length > 0 ? 1 : 0.45
                    Behavior on radius { NumberAnimation { duration: Theme.fast } }
                    Text { id: saveLabel; anchors.centerIn: parent; text: dialog.taken ? "Replace" : "Save"; color: Theme.crust; font { family: Theme.uiFont; pixelSize: 14; weight: Font.DemiBold } }
                    MouseArea { id: saveArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: dialog.save() }
                }
            }
        }
    }
}
