import QtQuick
import QtQuick.Controls.Basic
import Terminaali
import TerminaaliCore

// Right-click menu for a tab
Popup {
    id: menu
    property int uid: -1
    signal rename(int uid)
    signal closeTab(int uid)
    signal closeOthers(int uid)
    padding: 6
    margins: 8 // stays inside the window
    width: 210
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
    contentItem: Column {
        spacing: 2
        MenuEntry { label: "Rename"; shortcut: Shortcuts.labels.renameTab; onTriggered: { menu.close(); menu.rename(menu.uid) } }
        MenuEntry { label: "Close others"; onTriggered: { menu.close(); menu.closeOthers(menu.uid) } }
        MenuEntry { label: "Close tab"; shortcut: Shortcuts.labels.closeTab; onTriggered: { menu.close(); menu.closeTab(menu.uid) } }
    }
}
