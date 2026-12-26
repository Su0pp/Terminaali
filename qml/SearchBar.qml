import QtQuick
import Terminaali

// Floating search pill for one pane's scrollback
Rectangle {
    id: bar
    property var term
    property bool open: false
    signal closed

    function show() {
        open = true
        field.forceActiveFocus()
        field.selectAll()
        if (field.text.length > 0) term.search(field.text, caseButton.checked, regexButton.checked)
    }
    function hide() {
        if (!open) return
        open = false
        term.clearSearch()
        closed()
    }

    width: 404
    height: 46
    radius: Theme.radiusFull
    color: Theme.surface
    border.width: 1
    border.color: Theme.surfaceHigh
    opacity: open ? 1 : 0
    scale: open ? 1 : 0.9
    visible: opacity > 0
    transformOrigin: Item.TopRight
    Behavior on opacity { NumberAnimation { duration: Theme.fast } }
    Behavior on scale { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutBack; easing.overshoot: 1.5 } }

    // Magnifier
    Item {
        id: glass
        width: 16; height: 16
        anchors { left: parent.left; leftMargin: 16; verticalCenter: parent.verticalCenter }
        Rectangle { x: 0; y: 0; width: 11; height: 11; radius: 5.5; color: "transparent"; border.width: 2; border.color: Theme.muted }
        Rectangle { x: 10; y: 9; width: 2; height: 7; radius: 1; rotation: -45; color: Theme.muted }
    }

    TextInput {
        id: field
        anchors { left: glass.right; leftMargin: 10; right: count.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
        color: Theme.text
        selectionColor: Theme.selection
        selectedTextColor: Theme.text
        font { family: Theme.uiFont; pixelSize: 14 }
        clip: true
        Text {
            visible: field.text.length === 0
            text: "Search"
            color: Theme.muted
            font: field.font
        }
        onTextChanged: debounce.restart()
        Keys.onReturnPressed: (e) => bar.term.searchStep((e.modifiers & Qt.ShiftModifier) ? -1 : 1)
        Keys.onEnterPressed: (e) => bar.term.searchStep((e.modifiers & Qt.ShiftModifier) ? -1 : 1)
        Keys.onUpPressed: bar.term.searchStep(1)
        Keys.onDownPressed: bar.term.searchStep(-1)
        Keys.onEscapePressed: bar.hide()
    }
    Timer {
        id: debounce
        interval: 120
        onTriggered: {
            if (field.text.length > 0) bar.term.search(field.text, caseButton.checked, regexButton.checked)
            else bar.term.clearSearch()
        }
    }

    Text {
        id: count
        anchors { right: caseButton.left; rightMargin: 6; verticalCenter: parent.verticalCenter }
        text: field.text.length === 0 ? "" : !bar.term.searchValid ? "Not a valid regex"
              : bar.term.searchCount === 0 ? "No matches"
              : bar.term.searchIndex + " / " + bar.term.searchCount + (bar.term.searchCut ? "+" : "")
        color: field.text.length > 0 && bar.term.searchCount === 0 ? Theme.red : Theme.muted
        font { family: Theme.uiFont; pixelSize: 12 }
    }

    component RoundButton: Rectangle {
        id: btn
        property string glyph
        property bool checked: false
        signal clicked
        width: 30; height: 30
        radius: checked ? 9 : 15
        color: checked ? Theme.primaryContainer : area.containsMouse ? Theme.surfaceHigh : "transparent"
        Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutBack } }
        Behavior on color { ColorAnimation { duration: Theme.fast } }
        Text {
            anchors.centerIn: parent
            text: btn.glyph
            color: btn.checked ? Theme.blue : area.containsMouse ? Theme.text : Theme.subtext
            font { family: Theme.uiFont; pixelSize: 14; weight: Font.DemiBold }
        }
        MouseArea {
            id: area
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: btn.clicked()
        }
    }

    RoundButton {
        id: caseButton
        glyph: "Aa"
        anchors { right: regexButton.left; rightMargin: 2; verticalCenter: parent.verticalCenter }
        onClicked: { checked = !checked; debounce.restart(); field.forceActiveFocus() }
    }
    RoundButton {
        id: regexButton
        glyph: ".*"
        anchors { right: upButton.left; rightMargin: 2; verticalCenter: parent.verticalCenter }
        onClicked: { checked = !checked; debounce.restart(); field.forceActiveFocus() }
    }
    RoundButton {
        id: upButton
        glyph: "↑"
        anchors { right: downButton.left; rightMargin: 2; verticalCenter: parent.verticalCenter }
        onClicked: { bar.term.searchStep(1); field.forceActiveFocus() }
    }
    RoundButton {
        id: downButton
        glyph: "↓"
        anchors { right: closeButton.left; rightMargin: 2; verticalCenter: parent.verticalCenter }
        onClicked: { bar.term.searchStep(-1); field.forceActiveFocus() }
    }
    RoundButton {
        id: closeButton
        glyph: "✕"
        anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
        onClicked: bar.hide()
    }
}
