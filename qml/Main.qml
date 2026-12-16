import QtQuick
import QtQuick.Window
import Terminaali

Window {
    id: window
    width: 960
    height: 620
    minimumWidth: 360
    minimumHeight: 220
    visible: true
    color: Theme.crust
    title: currentSession && currentSession.label !== "Terminaali"
           ? currentSession.label + " — Terminaali" : "Terminaali"

    property string startProgram: ""
    property var startArguments: []
    property string startDirectory: ""
    property string homeDirectory: ""

    // Tabs in the order shown; sessions in the order made (never reordered, so
    // moving a tab never restarts its shell)
    ListModel { id: tabs }
    ListModel { id: sessionModel }
    property int nextUid: 1
    property int currentUid: -1
    property var sessions: ({})
    readonly property var currentSession: sessionsVersion >= 0 ? sessions[currentUid] || null : null
    property int sessionsVersion: 0

    function indexOfUid(uid) {
        for (let i = 0; i < tabs.count; ++i)
            if (tabs.get(i).uid === uid) return i
        return -1
    }

    function newTab(directory, program, args) {
        const uid = nextUid++
        if (directory === undefined || directory.length === 0)
            directory = currentSession ? currentSession.term.liveDirectory() : ""
        if (directory.length === 0)
            directory = startDirectory
        sessionModel.append({ uid: uid, program: program || "", args: JSON.stringify(args || []), directory: directory })
        const at = indexOfUid(currentUid)
        tabs.insert(at >= 0 ? at + 1 : tabs.count, { uid: uid, customTitle: "" })
        currentUid = uid
        Qt.callLater(() => tabStrip.ensureVisible(uid))
    }

    function closeTab(uid) {
        const i = indexOfUid(uid)
        if (i < 0) return
        if (tabs.count === 1) { Qt.quit(); return }
        if (uid === currentUid)
            currentUid = tabs.get(i + 1 < tabs.count ? i + 1 : i - 1).uid
        tabs.remove(i)
        for (let s = 0; s < sessionModel.count; ++s)
            if (sessionModel.get(s).uid === uid) { sessionModel.remove(s); break }
    }

    function selectTab(i) {
        if (tabs.count === 0) return
        i = (i + tabs.count) % tabs.count
        currentUid = tabs.get(i).uid
        tabStrip.ensureVisible(currentUid)
    }
    function moveTab(by) {
        const i = indexOfUid(currentUid)
        const j = i + by
        if (i < 0 || j < 0 || j >= tabs.count) return
        tabs.move(i, j, 1)
        tabStrip.ensureVisible(currentUid)
    }

    // Header: app badge and the tab strip
    Item {
        id: header
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: 46

        Item {
            id: badge
            width: 24; height: 24
            anchors { left: parent.left; leftMargin: 14; verticalCenter: parent.verticalCenter }
            Cookie {
                anchors.fill: parent
                color: Theme.blue
            }
            Text {
                anchors.centerIn: parent
                anchors.verticalCenterOffset: -1
                text: "›_"
                color: Theme.base
                font { family: Theme.monoFonts[1]; pixelSize: 11; weight: Font.Black }
            }
        }

        TabStrip {
            id: tabStrip
            anchors { left: badge.right; leftMargin: 10; right: parent.right; rightMargin: 10; top: parent.top; bottom: parent.bottom }
            tabs: tabs
            currentUid: window.currentUid
            sessionFor: function (uid) { return window.sessionsVersion >= 0 ? window.sessions[uid] || null : null }
            onActivate: (uid) => window.currentUid = uid
            onClose: (uid) => window.closeTab(uid)
            onNewTab: window.newTab()
            onTabMenuRequested: (uid, x, y) => {
                tabMenu.uid = uid
                const p = tabStrip.mapToItem(window.contentItem, x, y)
                tabMenu.x = p.x; tabMenu.y = p.y
                tabMenu.open()
            }
        }
    }

    // The terminals sit on a rounded surface, Material 3 Expressive style
    Rectangle {
        id: surface
        anchors { fill: parent; topMargin: header.height; leftMargin: 8; rightMargin: 8; bottomMargin: 8 }
        radius: Theme.radiusLarge
        color: Theme.base

        Repeater {
            model: sessionModel
            delegate: Session {
                anchors.fill: parent
                uid: model.uid
                program: model.program
                arguments: JSON.parse(model.args)
                workingDirectory: model.directory
                homeDirectory: window.homeDirectory
                current: uid === window.currentUid
                Component.onCompleted: {
                    window.sessions[uid] = this
                    window.sessionsVersion++
                }
                Component.onDestruction: {
                    delete window.sessions[uid]
                    window.sessionsVersion++
                }
                onCloseRequested: window.closeTab(uid)
                onContextMenuRequested: (x, y) => {
                    contextMenu.terminal = term
                    contextMenu.openAt(x + surface.x, y + surface.y)
                }
            }
        }
    }

    // customTitle lives in the tab model; keep sessions in step when it changes
    Connections {
        target: tabs
        function onDataChanged() {
            for (const k in window.sessions) {
                const s = window.sessions[k]
                const i = window.indexOfUid(s.uid)
                if (i >= 0) s.customTitle = tabs.get(i).customTitle
            }
        }
    }

    ContextMenu {
        id: contextMenu
        onNewTabRequested: window.newTab()
        onClosed: if (window.currentSession) window.currentSession.term.forceActiveFocus()
    }

    TabMenu {
        id: tabMenu
        onRename: (uid) => tabStrip.startRename(uid)
        onCloseTab: (uid) => window.closeTab(uid)
        onCloseOthers: (uid) => {
            const others = []
            for (let i = 0; i < tabs.count; ++i)
                if (tabs.get(i).uid !== uid) others.push(tabs.get(i).uid)
            window.currentUid = uid
            others.forEach(u => window.closeTab(u))
        }
        onClosed: if (window.currentSession) window.currentSession.term.forceActiveFocus()
    }

    // Keyboard
    Shortcut { sequence: "Ctrl+Shift+T"; onActivated: window.newTab() }
    Shortcut { sequence: "Ctrl+Shift+W"; onActivated: window.closeTab(window.currentUid) }
    // (activatedAmbiguously too: Qt counts Ctrl+Tab and Ctrl+Shift+Tab as overlapping)
    Shortcut {
        sequences: ["Ctrl+Tab", "Ctrl+PgDown"]
        onActivated: window.selectTab(window.indexOfUid(window.currentUid) + 1)
        onActivatedAmbiguously: activated()
    }
    Shortcut {
        sequences: ["Ctrl+Shift+Tab", "Ctrl+PgUp"]
        onActivated: window.selectTab(window.indexOfUid(window.currentUid) - 1)
        onActivatedAmbiguously: activated()
    }
    Shortcut { sequence: "Ctrl+Shift+PgDown"; onActivated: window.moveTab(1) }
    Shortcut { sequence: "Ctrl+Shift+PgUp"; onActivated: window.moveTab(-1) }
    Shortcut { sequence: "Ctrl+Shift+R"; onActivated: tabStrip.startRename(window.currentUid) }
    Instantiator {
        model: 9
        delegate: Shortcut {
            required property int index
            sequence: "Alt+" + (index + 1)
            // Alt+9 is always the last tab
            onActivated: window.selectTab(index === 8 ? tabs.count - 1 : Math.min(index, tabs.count - 1))
        }
    }

    Component.onCompleted: newTab(startDirectory, startProgram, startArguments)
}
