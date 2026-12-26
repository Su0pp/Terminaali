import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Templates as T
import Terminaali
import TerminaaliCore

// Where to save something, typed in: for systems without a file picker of their own
Popup {
    id: dialog
    property var onChosen: null
    readonly property bool taken: opened && Config.fileExists(field.text.trim())

    function ask(path, action) {
        field.text = path
        onChosen = action
        open()
        field.forceActiveFocus()
        // The name without its ending, ready to be typed over
        field.select(path.lastIndexOf("/") + 1, path.lastIndexOf("."))
    }
    function accept() {
        const path = field.text.trim(), action = onChosen
        if (path.length === 0) return
        close()
        if (action) action(path)
    }

    parent: T.Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(520, parent ? parent.width - 40 : 520)
    padding: 24
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    T.Overlay.modal: Rectangle { color: "#99000000" } // no Behavior on it: see ConfirmDialog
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

    contentItem: Column {
        spacing: 14
        Text {
            text: "Save to a file"
            color: Theme.text
            font { family: Theme.uiFont; pixelSize: 20; weight: Font.DemiBold }
        }
        Rectangle {
            width: parent.width
            height: 40
            radius: 12
            color: Theme.base
            border.width: 2
            border.color: Theme.blue
            TextInput {
                id: field
                anchors { left: parent.left; right: parent.right; leftMargin: 16; rightMargin: 16; verticalCenter: parent.verticalCenter }
                color: Theme.text
                clip: true
                selectionColor: Theme.selection
                selectedTextColor: Theme.text
                font { family: Prefs.termFontName; pixelSize: 14 }
                Keys.onReturnPressed: dialog.accept()
                Keys.onEnterPressed: dialog.accept()
            }
        }
        Item {
            width: parent.width
            height: 40
            Text {
                anchors { left: parent.left; right: buttons.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
                visible: dialog.taken
                text: "Replaces the file that's there"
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
                    Behavior on radius { NumberAnimation { duration: Theme.fast } }
                    Text { id: saveLabel; anchors.centerIn: parent; text: dialog.taken ? "Replace" : "Save"; color: Theme.crust; font { family: Theme.uiFont; pixelSize: 14; weight: Font.DemiBold } }
                    MouseArea { id: saveArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: dialog.accept() }
                }
            }
        }
    }
}
