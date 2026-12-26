import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Templates as T
import Terminaali
import TerminaaliCore

// Everything Terminaali can do, plus the open tabs and saved layouts, found by typing
Popup {
    id: palette
    // [{ id, name, group, keys, run, other }]: other is what Shift+Enter does, if anything
    property var entries: []
    property var shown: []
    property string hint: "Search actions, tabs and layouts"
    property var chosen: null // what to do once it's out of the way
    signal done // closed, and the chosen action (if any) is next

    function show(list, hintText) {
        entries = list
        hint = hintText
        chosen = null
        field.text = ""
        filter()
        open()
        field.forceActiveFocus()
    }
    function pick(entry, other) {
        if (!entry || (other && !entry.other)) return
        const recent = [entry.id].concat(Prefs.paletteRecent.filter(id => id !== entry.id)).slice(0, 6)
        Prefs.paletteRecent = recent
        chosen = other ? entry.other : entry.run
        close()
    }

    function score(entry, words, whole) {
        const name = entry.name.toLowerCase(), all = name + " " + entry.group.toLowerCase()
        let s = 0
        if (name.startsWith(whole)) s += 100
        // "sr" finds "Split right"
        const initials = name.split(/[\s\/_.-]+/).map(w => w.charAt(0)).join("")
        if (whole.length > 1 && initials.startsWith(whole)) return 90
        for (const w of words) {
            const at = all.indexOf(w)
            if (at < 0) return -1
            if (at < name.length) s += 10
            if (at === 0 || " /_.-".indexOf(all.charAt(at - 1)) >= 0) s += 20
        }
        return s
    }
    function filter() {
        const whole = field.text.trim().toLowerCase()
        const words = whole.split(/\s+/).filter(w => w.length > 0)
        const recent = Prefs.paletteRecent
        const rank = e => { const i = recent.indexOf(e.id); return i < 0 ? 99 : i }
        let list = entries.map((e, i) => ({ e: e, i: i, s: words.length > 0 ? score(e, words, whole) : 0, r: rank(e) }))
        if (words.length > 0) list = list.filter(x => x.s >= 0)
        list.sort((a, b) => b.s - a.s || a.r - b.r || a.i - b.i)
        shown = list.map(x => x.e)
        results.currentIndex = shown.length > 0 ? 0 : -1
        results.positionViewAtBeginning()
    }

    parent: T.Overlay.overlay
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round(Math.min(72, parent.height * 0.1)) : 0
    width: Math.min(580, parent ? parent.width - 32 : 580)
    padding: 10
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    onClosed: {
        done()
        const act = chosen
        chosen = null
        entries = []
        shown = []
        if (act) act()
    }

    T.Overlay.modal: Rectangle { color: "#55000000" }
    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.fast }
        NumberAnimation { property: "scale"; from: 0.94; to: 1; duration: Theme.medium; easing.type: Easing.OutBack; easing.overshoot: 1.4 }
    }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: 90 } }
    background: Rectangle {
        radius: Theme.radiusLarge
        color: Theme.surface
        border.width: 1
        border.color: Theme.surfaceHigh
    }

    contentItem: Column {
        spacing: 8
        Rectangle {
            width: parent.width
            height: 44
            radius: 22
            color: Theme.base
            TextInput {
                id: field
                anchors { left: parent.left; right: parent.right; leftMargin: 20; rightMargin: 20; verticalCenter: parent.verticalCenter }
                color: Theme.text
                selectionColor: Theme.selection
                selectedTextColor: Theme.text
                font { family: Theme.uiFont; pixelSize: 15 }
                clip: true
                Text { visible: field.text.length === 0; text: palette.hint; color: Theme.muted; font: field.font }
                onTextEdited: palette.filter()
                Keys.onUpPressed: results.step(-1)
                Keys.onDownPressed: results.step(1)
                Keys.onReturnPressed: (e) => palette.pick(palette.shown[results.currentIndex], !!(e.modifiers & Qt.ShiftModifier))
                Keys.onEnterPressed: (e) => palette.pick(palette.shown[results.currentIndex], !!(e.modifiers & Qt.ShiftModifier))
                Keys.onPressed: (e) => {
                    if (e.key === Qt.Key_PageUp) results.jump(-8)
                    else if (e.key === Qt.Key_PageDown) results.jump(8)
                    else return
                    e.accepted = true
                }
            }
        }
        ListView {
            id: results
            function step(by) { if (count > 0) currentIndex = (currentIndex + by + count) % count }
            function jump(by) { if (count > 0) currentIndex = Math.max(0, Math.min(count - 1, currentIndex + by)) }
            width: parent.width
            height: Math.min(contentHeight, 9 * 44, (palette.parent ? palette.parent.height : 600) - palette.y - 130)
            visible: count > 0
            clip: true
            spacing: 2
            model: palette.shown
            boundsBehavior: Flickable.StopAtBounds
            highlightMoveDuration: 0
            ScrollIndicator.vertical: ScrollIndicator { }
            delegate: Rectangle {
                id: row
                required property var modelData
                required property int index
                readonly property bool chosen: ListView.isCurrentItem
                width: ListView.view.width
                height: 42
                radius: chosen ? Theme.radiusMedium : Theme.radiusSmall
                color: chosen ? Theme.primaryContainer : rowArea.containsMouse ? Theme.surfaceHigh : "transparent"
                Text {
                    id: nameText
                    anchors { left: parent.left; leftMargin: 16; verticalCenter: parent.verticalCenter }
                    width: Math.min(implicitWidth, row.width - 32 - keysText.width - 12)
                    text: row.modelData.name
                    textFormat: Text.PlainText
                    elide: Text.ElideMiddle
                    color: Theme.text
                    font { family: Theme.uiFont; pixelSize: 14; weight: row.chosen ? Font.DemiBold : Font.Normal }
                }
                Text {
                    anchors { left: nameText.right; leftMargin: 10; right: keysText.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
                    text: row.modelData.group
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    color: row.chosen ? Theme.subtext : Theme.muted
                    font { family: Theme.uiFont; pixelSize: 12 }
                }
                Text {
                    id: keysText
                    anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
                    text: row.modelData.keys || ""
                    color: row.chosen ? Theme.subtext : Theme.muted
                    font { family: Theme.uiFont; pixelSize: 12 }
                }
                MouseArea {
                    id: rowArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: (m) => palette.pick(row.modelData, !!(m.modifiers & Qt.ShiftModifier))
                }
            }
        }
        Text {
            width: parent.width
            height: visible ? 34 : 0
            leftPadding: 18
            verticalAlignment: Text.AlignVCenter
            readonly property var current: palette.shown[results.currentIndex] || null
            visible: palette.shown.length === 0 || (!!current && !!current.other)
            text: palette.shown.length === 0 ? (field.text.length > 0 ? "Nothing matches" : "No layouts yet. “Save as a layout” makes one from this window.")
                                             : "Enter: open in this window  ·  Shift+Enter: in a new one"
            color: Theme.muted
            elide: Text.ElideRight
            font { family: Theme.uiFont; pixelSize: 12 }
        }
    }
}
