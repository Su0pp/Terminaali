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
    contentItem: Column {
        spacing: 2
        MenuEntry { label: "New tab"; shortcut: "Ctrl+Shift+T"; onTriggered: { menu.close(); menu.newTabRequested() } }
        MenuEntry {
            label: "Copy"; shortcut: "Ctrl+Shift+C"
            enabled: !!menu.terminal && menu.terminal.hasSelection
            onTriggered: { menu.terminal.copy(); menu.close() }
        }
        MenuEntry { label: "Paste"; shortcut: "Ctrl+Shift+V"; onTriggered: { menu.terminal.paste(); menu.close() } }
        MenuEntry { label: "Select all"; shortcut: "Ctrl+Shift+A"; onTriggered: { menu.terminal.selectAll(); menu.close() } }
        Item { width: parent.width; height: 9; Rectangle { anchors.centerIn: parent; width: parent.width - 16; height: 1; color: Theme.surfaceHigh } }
        MenuEntry {
            label: "Open link"
            visible: menu.link.length > 0
            onTriggered: { Qt.openUrlExternally(menu.link.startsWith("www.") ? "https://" + menu.link : menu.link); menu.close() }
        }
        MenuEntry {
            label: "Copy link"
            visible: menu.link.length > 0
            onTriggered: { menu.terminal.copyText(menu.link); menu.close() }
        }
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
