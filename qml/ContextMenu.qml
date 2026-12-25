import QtQuick
import QtQuick.Controls.Basic
import Terminaali

// Right-click menu in the Tokyo Night / Material 3 Expressive style
Popup {
    id: menu
    property var terminal
    padding: 6
    width: 230
    modal: false
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.fast }
        NumberAnimation { property: "scale"; from: 0.92; to: 1; duration: Theme.medium; easing.type: Easing.OutBack; easing.overshoot: 1.4 }
    }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: Theme.fast } }

    background: Rectangle {
        radius: Theme.radiusMedium
        color: Theme.surface
        border.width: 1
        border.color: Theme.surfaceHigh
    }

    signal newTabRequested
    signal newWindowRequested
    signal splitRequested(string dir)
    signal closePaneRequested
    signal searchRequested
    signal historyRequested
    signal moveToNewTabRequested
    signal settingsRequested
    property int paneUid: -1
    property int commandIndex: -1 // shell integration: the command right-clicked on
    property int panes: 1
    contentItem: Column {
        spacing: 2
        MenuEntry { label: "New tab"; shortcut: "Ctrl+Shift+T"; onTriggered: { menu.close(); menu.newTabRequested() } }
        MenuEntry { label: "New window"; shortcut: "Ctrl+Shift+N"; onTriggered: { menu.close(); menu.newWindowRequested() } }
        MenuEntry { label: "Split right"; shortcut: "Ctrl+Shift+E"; onTriggered: { menu.close(); menu.splitRequested("h") } }
        MenuEntry { label: "Split down"; shortcut: "Ctrl+Shift+O"; onTriggered: { menu.close(); menu.splitRequested("v") } }
        MenuEntry { label: "Move to new tab"; visible: menu.panes > 1; onTriggered: { menu.close(); menu.moveToNewTabRequested() } }
        MenuEntry { label: "Close pane"; shortcut: "Ctrl+Shift+W"; visible: menu.panes > 1; onTriggered: { menu.close(); menu.closePaneRequested() } }
        Item { width: parent.width; height: 9; Rectangle { anchors.centerIn: parent; width: parent.width - 16; height: 1; color: Theme.surfaceHigh } }
        MenuEntry {
            label: "Copy"; shortcut: "Ctrl+Shift+C"
            enabled: !!menu.terminal && menu.terminal.hasSelection
            onTriggered: { menu.terminal.copy(); menu.close() }
        }
        MenuEntry { label: "Paste"; shortcut: "Ctrl+Shift+V"; onTriggered: { menu.terminal.paste(); menu.close() } }
        MenuEntry { label: "Select all"; shortcut: "Ctrl+Shift+A"; onTriggered: { menu.terminal.selectAll(); menu.close() } }
        MenuEntry {
            label: "Copy this command's output"
            visible: menu.commandIndex >= 0 && !!menu.terminal && menu.terminal.commandOutput(menu.commandIndex).length > 0
            onTriggered: { menu.terminal.copyText(menu.terminal.commandOutput(menu.commandIndex)); menu.close() }
        }
        MenuEntry {
            label: "Copy this command"
            visible: menu.commandIndex >= 0 && !!menu.terminal && menu.terminal.commandText(menu.commandIndex).length > 0
            onTriggered: { menu.terminal.copyText(menu.terminal.commandText(menu.commandIndex)); menu.close() }
        }
        MenuEntry { label: "Search"; shortcut: "Ctrl+Shift+F"; onTriggered: { menu.close(); menu.searchRequested() } }
        MenuEntry { label: "Command history"; shortcut: "Ctrl+Shift+L"; onTriggered: { menu.close(); menu.historyRequested() } }
        MenuEntry { label: "Pick with hints"; shortcut: "Ctrl+Shift+H"; onTriggered: { menu.close(); menu.terminal.forceActiveFocus(); menu.terminal.startHints() } }
        Item { width: parent.width; height: 9; Rectangle { anchors.centerIn: parent; width: parent.width - 16; height: 1; color: Theme.surfaceHigh } }
        MenuEntry {
            label: "Open link"
            visible: menu.link.length > 0
            onTriggered: { menu.terminal.openLink(menu.link); menu.close() }
        }
        MenuEntry {
            label: "Copy link"
            visible: menu.link.length > 0
            onTriggered: { menu.terminal.copyText(menu.link); menu.close() }
        }
        MenuEntry { label: "Settings"; shortcut: "Ctrl+,"; onTriggered: { menu.close(); menu.settingsRequested() } }
        MenuEntry {
            label: "Clear scrollback"
            enabled: !!menu.terminal && menu.terminal.scrollbackSize > 0
            onTriggered: { menu.terminal.clearScrollback(); menu.close() }
        }
    }

    property string link: ""
    function openAt(x, y) {
        link = terminal.hoveredLink
        menu.x = x
        menu.y = y
        open()
    }
}
