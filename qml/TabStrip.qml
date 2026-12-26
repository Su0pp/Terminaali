import QtQuick
import QtQuick.Window
import Terminaali

// The row of tabs: rounded pills, the active one morphs into a softer square
Item {
    id: strip
    property ListModel tabs
    property int currentUid: -1
    property var infoFor: function (uid) { return null }
    property int dropUid: -1 // a pane is being dragged over this tab (-2: over the + button)

    // Which tab is at a point in the strip: its id, -2 for the + button, -1 for none
    function tabAt(x, y) {
        const a = addButton.mapFromItem(strip, x, y)
        if (a.x >= 0 && a.y >= 0 && a.x < addButton.width && a.y < addButton.height) return -2
        for (let i = 0; i < repeater.count; ++i) {
            const item = repeater.itemAt(i)
            const p = item.mapFromItem(strip, x, y)
            if (p.x >= 0 && p.y >= 0 && p.x < item.width && p.y < item.height) return item.uid
        }
        return -1
    }

    signal activate(int uid)
    signal close(int uid)
    signal newTab
    signal renamed
    signal tabMenuRequested(int uid, real x, real y)

    function startRename(uid) {
        for (let i = 0; i < repeater.count; ++i) {
            const item = repeater.itemAt(i)
            if (item && item.uid === uid) { item.editing = true; return }
        }
    }
    function ensureVisible(uid) {
        for (let i = 0; i < tabs.count; ++i) {
            if (tabs.get(i).uid !== uid) continue
            const left = i * list.step, right = left + list.tabWidth
            if (left < list.contentX) list.contentX = left
            else if (right > list.contentX + list.width) list.contentX = right - list.width
            return
        }
    }

    Flickable {
        id: list
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom; right: addButton.left; rightMargin: 8 }
        clip: true
        interactive: false
        readonly property int count: repeater.count
        readonly property real spacing: 6
        readonly property real tabWidth: Math.max(130, Math.min(230, (width - (count - 1) * spacing) / Math.max(1, count)))
        readonly property real step: tabWidth + spacing
        contentWidth: Math.max(0, count * step - spacing)
        contentHeight: height
        onContentWidthChanged: contentX = Math.max(0, Math.min(contentX, contentWidth - width))

        Behavior on contentX { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutCubic } }

        // Wheel over the tabs scrolls them sideways
        WheelHandler {
            onWheel: (event) => {
                const d = event.angleDelta.y !== 0 ? event.angleDelta.y : event.angleDelta.x
                const max = Math.max(0, list.contentWidth - list.width)
                list.contentX = Math.max(0, Math.min(max, list.contentX - d))
            }
        }

        Repeater {
        id: repeater
        model: strip.tabs
        delegate: Item {
            id: tab
            required property int index
            required property int uid
            required property string customTitle
            readonly property var info: strip.infoFor(uid)
            readonly property string label: customTitle.length > 0 ? customTitle : info ? info.label : ""
            readonly property bool active: uid === strip.currentUid
            property bool editing: false
            // While dragged, the tab follows the mouse; the others slide out of the way
            property real dragX: 0
            x: mouse.dragging ? dragX : index * list.step
            width: list.tabWidth
            height: list.height
            z: mouse.dragging ? 10 : 0
            Behavior on x {
                enabled: !mouse.dragging
                NumberAnimation { duration: Theme.medium; easing.type: Easing.OutCubic }
            }
            // Pop in when opened
            scale: 0.7
            opacity: 0
            Component.onCompleted: { scale = 1; opacity = 1 }
            Behavior on scale { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutBack; easing.overshoot: 1.5 } }
            Behavior on opacity { NumberAnimation { duration: Theme.medium } }

            Rectangle {
                id: pill
                anchors.fill: parent
                anchors.topMargin: 5
                anchors.bottomMargin: 5
                radius: tab.active ? 12 : height / 2
                color: tab.active ? Theme.primaryContainer
                     : mouse.containsMouse || strip.dropUid === tab.uid ? Theme.surfaceHigh : Theme.surface
                border.width: strip.dropUid === tab.uid ? 2 : 0
                border.color: Theme.blue
                scale: mouse.pressed && !mouse.dragging ? 0.96 : 1
                Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutBack; easing.overshoot: 1.4 } }
                Behavior on color { ColorAnimation { duration: Theme.fast } }
                Behavior on scale { NumberAnimation { duration: Theme.fast } }

                // Status: spinning cookie while a program runs, dots for news
                Item {
                    id: status
                    width: 14; height: 14
                    anchors { left: parent.left; leftMargin: 12; verticalCenter: parent.verticalCenter }
                    readonly property bool busy: !!tab.info && tab.info.busy
                    readonly property bool bell: !!tab.info && tab.info.bell
                    readonly property bool done: !!tab.info && tab.info.done
                    readonly property bool news: !!tab.info && tab.info.news

                    Cookie {
                        id: spinner
                        anchors.fill: parent
                        visible: status.busy && !status.bell && !status.done
                        color: tab.active ? Theme.blue : Theme.muted
                        lobes: 7
                        depth: 0.14
                        // Ticks round in small steps rather than animating smoothly: each frame
                        // redraws the window, so this keeps a running program nearly free.
                        // It rests while Terminaali isn't focused.
                        Timer {
                            property int turns: 0
                            interval: turns < 85 ? 350 : 1400 // slower once it's been half a minute
                            repeat: true
                            onRunningChanged: turns = 0
                            running: spinner.visible && Window.window !== null && Window.window.active
                            onTriggered: { spinner.rotation = (spinner.rotation + 360 / 14) % 360; ++turns }
                        }
                    }
                    Rectangle {
                        anchors.centerIn: parent
                        visible: !status.busy || status.bell || status.done
                        width: status.bell || status.done || status.news ? 8 : 6
                        height: width
                        radius: width / 2
                        color: status.bell ? Theme.yellow : status.done ? Theme.green : status.news ? Theme.cyan
                             : tab.active ? Theme.blue : Theme.outline
                        Behavior on width { NumberAnimation { duration: Theme.fast; easing.type: Easing.OutBack } }
                        Behavior on color { ColorAnimation { duration: Theme.fast } }
                    }
                }

                ProgressLine {
                    visible: !!tab.info && tab.info.progress > 0
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: 14; rightMargin: 14; bottomMargin: 3 }
                    mode: tab.info ? tab.info.progress : 0
                    value: tab.info ? tab.info.progressValue : 0
                }

                Text {
                    id: label
                    visible: !tab.editing
                    anchors {
                        left: status.right; leftMargin: 9
                        right: paneBadge.visible ? paneBadge.left : closeButton.left; rightMargin: 4
                        verticalCenter: parent.verticalCenter
                    }
                    text: tab.label
                    elide: Text.ElideRight
                    color: tab.active ? Theme.text : Theme.subtext
                    font { family: Theme.uiFont; pixelSize: 13; weight: tab.active ? Font.DemiBold : Font.Normal }
                }

                TextInput {
                    id: editor
                    visible: tab.editing
                    anchors { left: label.left; right: label.right; verticalCenter: parent.verticalCenter }
                    color: Theme.text
                    selectionColor: Theme.selection
                    selectedTextColor: Theme.text
                    font: label.font
                    clip: true
                    onVisibleChanged: if (visible) {
                        text = tab.label
                        selectAll()
                        forceActiveFocus()
                    }
                    Keys.onReturnPressed: finish(true)
                    Keys.onEnterPressed: finish(true)
                    Keys.onEscapePressed: finish(false)
                    onActiveFocusChanged: if (!activeFocus && tab.editing) finish(true)
                    function finish(save) {
                        if (save) {
                            // An empty name goes back to the automatic one
                            strip.tabs.setProperty(tab.index, "customTitle", text.trim())
                        }
                        tab.editing = false
                        strip.renamed()
                    }
                }

                // How many panes the tab is split into; filled in while zoomed to one
                Rectangle {
                    id: paneBadge
                    visible: !!tab.info && tab.info.panes > 1
                    anchors { right: closeButton.left; rightMargin: 4; verticalCenter: parent.verticalCenter }
                    width: 20; height: 18
                    radius: tab.info && tab.info.zoomed ? 5 : 9
                    color: tab.info && tab.info.zoomed ? Theme.blue : "transparent"
                    border.width: 1.5
                    border.color: tab.active ? Theme.blue : Theme.outline
                    Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutBack } }
                    Text {
                        anchors.centerIn: parent
                        text: tab.info ? tab.info.panes : ""
                        color: tab.info && tab.info.zoomed ? Theme.base : tab.active ? Theme.blue : Theme.muted
                        font { family: Theme.uiFont; pixelSize: 11; weight: Font.Bold }
                    }
                }

                // Close: appears on the active tab and on hover
                Rectangle {
                    id: closeButton
                    width: 22; height: 22
                    radius: 11
                    anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter }
                    color: closeArea.containsMouse ? (tab.active ? Theme.selection : Theme.outline) : "transparent"
                    opacity: tab.active || mouse.containsMouse || closeArea.containsMouse ? 1 : 0
                    Behavior on opacity { NumberAnimation { duration: Theme.fast } }
                    Behavior on color { ColorAnimation { duration: Theme.fast } }
                    Repeater {
                        model: 2
                        Rectangle {
                            required property int index
                            anchors.centerIn: parent
                            width: 10; height: 1.6; radius: 0.8
                            rotation: index === 0 ? 45 : -45
                            color: closeArea.containsMouse ? Theme.text : Theme.muted
                        }
                    }
                    MouseArea {
                        id: closeArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: strip.close(tab.uid)
                    }
                }
            }

            MouseArea {
                id: mouse
                anchors.fill: parent
                anchors.rightMargin: 34
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                property bool dragging: false
                property real pressX: 0
                property real grabX: 0

                onPressed: (m) => {
                    pressX = m.x
                    dragging = false
                    if (m.button === Qt.LeftButton) strip.activate(tab.uid)
                }
                onClicked: (m) => {
                    if (m.button === Qt.MiddleButton) strip.close(tab.uid)
                    else if (m.button === Qt.RightButton) {
                        const p = mapToItem(strip, m.x, m.y)
                        strip.tabMenuRequested(tab.uid, p.x, p.y)
                    }
                }
                onDoubleClicked: (m) => { if (m.button === Qt.LeftButton) tab.editing = true }
                onPositionChanged: (m) => {
                    if (!pressed || !(pressedButtons & Qt.LeftButton)) return
                    const p = mapToItem(list.contentItem, m.x, height / 2)
                    if (!dragging) tab.dragX = tab.x
                    if (!dragging && Math.abs(m.x - pressX) > 8) {
                        grabX = pressX
                        dragging = true
                    }
                    if (!dragging) return
                    // Drag sideways to reorder; swap when the tab's middle crosses a neighbour
                    const maxX = list.contentWidth - tab.width
                    tab.dragX = Math.max(0, Math.min(maxX, p.x - grabX))
                    const target = Math.max(0, Math.min(list.count - 1, Math.round(tab.dragX / list.step)))
                    if (target !== tab.index)
                        strip.tabs.move(tab.index, target, 1)
                }
                onReleased: dragging = false
            }
        }
        }
    }

    // New tab
    Item {
        id: addButton
        width: 34; height: 34
        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
        Cookie {
            anchors.fill: parent
            color: addArea.containsMouse || strip.dropUid === -2 ? Theme.primaryContainer : Theme.surface
            lobes: 8
            depth: 0.08
            rotation: addArea.containsMouse ? 45 : 0
            scale: addArea.pressed ? 0.9 : strip.dropUid === -2 ? 1.15 : 1
            Behavior on rotation { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutBack; easing.overshoot: 1.6 } }
            Behavior on scale { NumberAnimation { duration: Theme.fast } }
        }
        Repeater {
            model: 2
            Rectangle {
                required property int index
                anchors.centerIn: parent
                width: index === 0 ? 14 : 2
                height: index === 0 ? 2 : 14
                radius: 1
                color: addArea.containsMouse ? Theme.blue : Theme.subtext
            }
        }
        MouseArea {
            id: addArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: strip.newTab()
        }
    }
}
