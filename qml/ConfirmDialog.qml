import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Templates as T
import Terminaali

// "Something is still running" question, Material 3 Expressive dialog
Popup {
    id: dialog
    property string heading
    property string message
    property string confirmText: "Close"
    property string preview: "" // text to look at first, such as what's about to be pasted
    property var onConfirm: null

    function ask(h, m, confirm, action, look) {
        heading = h
        message = m
        confirmText = confirm
        onConfirm = action
        preview = look || ""
        open()
    }

    parent: T.Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(preview.length > 0 ? 520 : 400, parent ? parent.width - 40 : 400)
    padding: 24
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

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

    contentItem: Column {
        spacing: 16
        focus: true
        Keys.onReturnPressed: confirmButton.trigger()
        Keys.onEnterPressed: confirmButton.trigger()

        Item {
            width: 44; height: 44
            Cookie { anchors.fill: parent; color: Theme.orange; lobes: 8; depth: 0.1 }
            Text {
                anchors.centerIn: parent
                text: "!"
                color: Theme.base
                font { family: Theme.uiFont; pixelSize: 22; weight: Font.Black }
            }
        }
        Text {
            width: parent.width
            text: dialog.heading
            color: Theme.text
            wrapMode: Text.Wrap
            font { family: Theme.uiFont; pixelSize: 20; weight: Font.DemiBold }
        }
        Text {
            width: parent.width
            text: dialog.message
            color: Theme.subtext
            wrapMode: Text.Wrap
            lineHeight: 1.15
            font { family: Theme.uiFont; pixelSize: 14 }
        }
        Rectangle {
            width: parent.width
            height: previewText.height + 24
            visible: dialog.preview.length > 0
            radius: 14
            color: Theme.base
            Text {
                id: previewText
                anchors { left: parent.left; right: parent.right; top: parent.top; margins: 12; leftMargin: 16; rightMargin: 16 }
                text: dialog.preview
                textFormat: Text.PlainText
                color: Theme.text
                wrapMode: Text.WrapAnywhere
                maximumLineCount: 8
                elide: Text.ElideRight
                font { family: Prefs.termFontName; pixelSize: 13 }
            }
        }
        Row {
            anchors.right: parent.right
            spacing: 8
            topPadding: 6

            Rectangle {
                width: cancelLabel.implicitWidth + 40; height: 40
                radius: cancelArea.pressed ? 12 : 20
                color: cancelArea.containsMouse ? Theme.surfaceHigh : "transparent"
                Behavior on radius { NumberAnimation { duration: Theme.fast } }
                Text { id: cancelLabel; anchors.centerIn: parent; text: "Cancel"; color: Theme.blue; font { family: Theme.uiFont; pixelSize: 14; weight: Font.DemiBold } }
                MouseArea { id: cancelArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: dialog.close() }
            }
            Rectangle {
                id: confirmButton
                function trigger() {
                    const action = dialog.onConfirm
                    dialog.onConfirm = null
                    dialog.close()
                    if (action) action()
                }
                width: confirmLabel.implicitWidth + 40; height: 40
                radius: confirmArea.pressed ? 12 : 20
                color: confirmArea.containsMouse ? Qt.lighter(Theme.red, 1.08) : Theme.red
                Behavior on radius { NumberAnimation { duration: Theme.fast } }
                Text { id: confirmLabel; anchors.centerIn: parent; text: dialog.confirmText; color: Theme.base; font { family: Theme.uiFont; pixelSize: 14; weight: Font.DemiBold } }
                MouseArea { id: confirmArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: confirmButton.trigger() }
            }
        }
    }
}
