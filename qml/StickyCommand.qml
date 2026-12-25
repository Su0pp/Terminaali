import QtQuick
import Terminaali

// While you read long output, the command it came from, at the top of its pane.
// Click it to go to where it was run.
Rectangle {
    id: bar
    property var term
    property bool allowed: true
    signal said(string message)

    readonly property var command: term.stickyCommand
    readonly property bool shown: allowed && command.text !== undefined
    // Keeps showing the last one while it fades out
    property var last: ({ id: -1, text: "", status: "", exitCode: 0 })
    onCommandChanged: if (command.text !== undefined) last = command

    radius: Math.min(17, height / 2)
    color: hover.hovered ? Theme.surfaceHigh : Theme.surface
    border.width: 1
    border.color: Theme.surfaceHigh
    opacity: shown ? 1 : 0
    visible: opacity > 0
    enabled: shown
    Behavior on opacity { NumberAnimation { duration: Theme.fast } }
    Behavior on color { ColorAnimation { duration: Theme.fast } }

    HoverHandler { id: hover }
    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: { bar.term.jumpToCommand(bar.last.id); bar.term.forceActiveFocus() }
        onWheel: (w) => w.accepted = false // keep scrolling the terminal underneath
    }
    Rectangle {
        id: mark
        anchors { left: parent.left; leftMargin: 14; verticalCenter: parent.verticalCenter }
        width: 4; height: 16; radius: 2
        color: bar.last.status === "failed" ? Theme.red : bar.last.status === "running" ? Theme.blue
             : bar.last.status === "ok" ? Theme.green : Theme.outline
    }
    Text {
        anchors { left: mark.right; leftMargin: 10; right: side.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
        text: bar.last.text
        textFormat: Text.PlainText
        elide: Text.ElideRight
        color: Theme.text
        font { family: Prefs.termFontName; pixelSize: 13 }
    }
    Row {
        id: side
        anchors { right: parent.right; rightMargin: 5; verticalCenter: parent.verticalCenter }
        spacing: 10
        Text {
            anchors.verticalCenter: parent.verticalCenter
            visible: text.length > 0
            text: bar.last.status === "failed" ? "exit " + bar.last.exitCode : bar.last.status === "running" ? "running" : ""
            color: bar.last.status === "failed" ? Theme.red : Theme.blue
            font { family: Theme.uiFont; pixelSize: 12 }
        }
        Rectangle {
            width: copyLabel.implicitWidth + 22; height: bar.height - 8
            radius: 12
            color: copyArea.containsMouse ? Theme.primaryContainer : "transparent"
            Behavior on color { ColorAnimation { duration: Theme.fast } }
            Text {
                id: copyLabel
                anchors.centerIn: parent
                text: "Copy output"
                color: copyArea.containsMouse ? Theme.blue : Theme.muted
                font { family: Theme.uiFont; pixelSize: 12 }
            }
            MouseArea {
                id: copyArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: { if (bar.term.copyOutputOf(bar.last.id)) bar.said("Copied the output"); bar.term.forceActiveFocus() }
            }
        }
    }
}
