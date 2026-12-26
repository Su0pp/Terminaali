import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Window
import Terminaali
import TerminaaliCore

// Right-click menu in the Tokyo Night / Material 3 Expressive style
Popup {
    id: menu
    property var terminal
    padding: 6
    width: 250
    margins: 8 // stays inside the window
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
    signal paletteRequested
    signal saveOutputRequested(int index)
    signal moveToNewTabRequested
    signal settingsRequested
    property int paneUid: -1
    property int commandIndex: -1 // shell integration: the command right-clicked on
    property int panes: 1
    // Scrolls when the window is too short for all of it
    contentItem: Flickable {
        implicitHeight: Math.min(entries.height, (menu.parent && menu.parent.Window.window ? menu.parent.Window.window.height : 10000) - 28)
        contentHeight: entries.height
        clip: contentHeight > height
        boundsBehavior: Flickable.StopAtBounds
        ScrollIndicator.vertical: ScrollIndicator { }
        Column {
            id: entries
            width: parent.width
            spacing: 2
            MenuEntry { label: "New tab"; shortcut: Shortcuts.labels.newTab; onTriggered: { menu.close(); menu.newTabRequested() } }
            MenuEntry { label: "New window"; shortcut: Shortcuts.labels.newWindow; onTriggered: { menu.close(); menu.newWindowRequested() } }
            MenuEntry { label: "Split right"; shortcut: Shortcuts.labels.splitRight; onTriggered: { menu.close(); menu.splitRequested("h") } }
            MenuEntry { label: "Split down"; shortcut: Shortcuts.labels.splitDown; onTriggered: { menu.close(); menu.splitRequested("v") } }
            MenuEntry { label: "Move to new tab"; shortcut: Shortcuts.labels.paneToNewTab; visible: menu.panes > 1; onTriggered: { menu.close(); menu.moveToNewTabRequested() } }
            MenuEntry { label: "Close pane"; shortcut: Shortcuts.labels.closePane; visible: menu.panes > 1; onTriggered: { menu.close(); menu.closePaneRequested() } }
            Item { width: parent.width; height: 9; Rectangle { anchors.centerIn: parent; width: parent.width - 16; height: 1; color: Theme.surfaceHigh } }
            MenuEntry {
                label: "Copy"; shortcut: Shortcuts.labels.copy
                enabled: !!menu.terminal && menu.terminal.hasSelection
                onTriggered: { menu.terminal.copy(); menu.close() }
            }
            MenuEntry { label: "Paste"; shortcut: Shortcuts.labels.paste; onTriggered: { menu.terminal.paste(); menu.close() } }
            MenuEntry { label: "Select all"; shortcut: Shortcuts.labels.selectAll; onTriggered: { menu.terminal.selectAll(); menu.close() } }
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
            MenuEntry {
                label: "Save this command's output…"
                visible: menu.commandIndex >= 0 && !!menu.terminal && menu.terminal.commandOutput(menu.commandIndex).length > 0
                onTriggered: { menu.close(); menu.saveOutputRequested(menu.commandIndex) }
            }
            MenuEntry { label: "Search"; shortcut: Shortcuts.labels.search; onTriggered: { menu.close(); menu.searchRequested() } }
            MenuEntry { label: "Command history"; shortcut: Shortcuts.labels.history; onTriggered: { menu.close(); menu.historyRequested() } }
            MenuEntry { label: "Pick with hints"; shortcut: Shortcuts.labels.hints; onTriggered: { menu.close(); menu.terminal.forceActiveFocus(); menu.terminal.startHints() } }
            Item { width: parent.width; height: 9; Rectangle { anchors.centerIn: parent; width: parent.width - 16; height: 1; color: Theme.surfaceHigh } }
            MenuEntry {
                label: menu.link.startsWith("/") ? "Open file" : "Open link"
                visible: menu.link.length > 0
                onTriggered: { menu.terminal.openLink(menu.link); menu.close() }
            }
            MenuEntry {
                label: menu.link.startsWith("/") ? "Copy path" : "Copy link"
                visible: menu.link.length > 0
                onTriggered: { menu.terminal.copyText(menu.link); menu.close() }
            }
            MenuEntry { label: "Command palette"; shortcut: Shortcuts.labels.palette; onTriggered: { menu.close(); menu.paletteRequested() } }
            MenuEntry { label: "Settings"; shortcut: Shortcuts.labels.settings; onTriggered: { menu.close(); menu.settingsRequested() } }
            MenuEntry {
                label: "Clear scrollback"; shortcut: Shortcuts.labels.clearScrollback
                enabled: !!menu.terminal && menu.terminal.scrollbackSize > 0
                onTriggered: { menu.terminal.clearScrollback(); menu.close() }
            }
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
