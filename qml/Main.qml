import QtQuick
import QtQuick.Window
import Terminaali
import TerminaaliCore

Window {
    id: window
    width: 960
    height: 620
    minimumWidth: 360
    minimumHeight: 220
    visible: !quick
    // The quick terminal draws its own rounded card, so the window itself is see-through
    color: quick ? "transparent" : Prefs.windowColor
    title: {
        if (quick) return "Quick terminal"
        const l = version >= 0 ? tabLabel(currentTab) : ""
        return l.length > 0 && l !== "Terminaali" ? l + " — Terminaali" : "Terminaali"
    }

    property var app: null           // App.qml: opens windows, hands out ids
    property var restoreData: null   // a window from the saved session, to rebuild
    property bool quick: false       // the drop-down quick terminal (terminaali --quick)
    property bool shownQuick: false
    property bool quickPrepared: false
    property bool emptied: false     // its last tab was closed: nothing to bring back
    property string startProgram: ""
    property var startArguments: []
    property string startDirectory: ""
    property string homeDirectory: ""

    // ---------------------------------------------------------------- model
    //
    // tabs:     the tab strip, in order ({ uid: tab id, customTitle })
    // trees:    tab id -> its panes, { leaf: session uid } or { dir: "h"|"v", ratio, a, b }
    // focusOf:  tab id -> the pane with the keyboard
    // zoomedOf: tab id -> showing only the focused pane
    // sessions: session uid -> Session item (all live in `panes`, placed by layout())
    ListModel { id: tabs }
    property int currentTab: -1
    property var trees: ({})
    property var focusOf: ({})
    property var zoomedOf: ({})
    property var sessions: ({})
    property int version: 0          // bumped whenever the maps above change
    property bool quitting: false
    // Dividers between the current tab's panes: which splits have one, and where they are.
    // (Splits are found by id: Qt copies what goes into a Repeater's model.)
    property var handleIds: []
    property var handleRects: ({})
    property int nextSplitId: 1

    readonly property var focusedSession: version >= 0 ? focusedIn(currentTab) : null

    function indexOfTab(id) {
        for (let i = 0; i < tabs.count; ++i)
            if (tabs.get(i).uid === id) return i
        return -1
    }
    function focusedIn(tabId) {
        const u = focusOf[tabId]
        return u !== undefined ? sessions[u] || null : null
    }
    function leaves(node, out) {
        out = out || []
        if (!node) return out
        if (node.leaf !== undefined) out.push(node.leaf)
        else { leaves(node.a, out); leaves(node.b, out) }
        return out
    }
    function sessionsIn(tabId) { return leaves(trees[tabId]).map(u => sessions[u]).filter(s => !!s) }
    function tabOf(uid) {
        for (const t in trees)
            if (leaves(trees[t]).indexOf(uid) >= 0) return Number(t)
        return -1
    }
    function tabLabel(tabId) {
        const i = indexOfTab(tabId)
        if (i < 0) return ""
        const custom = tabs.get(i).customTitle
        if (custom.length > 0) return custom
        const s = focusedIn(tabId)
        return s ? s.label : ""
    }
    // What the tab strip shows for a tab (reads session properties, so bindings follow them)
    function infoFor(tabId) {
        const list = sessionsIn(tabId)
        const f = focusedIn(tabId)
        return {
            label: f ? f.label : "",
            busy: list.some(s => s.term.busy),
            bell: list.some(s => s.hasBell),
            done: list.some(s => s.hasDone),
            news: list.some(s => s.hasActivity),
            panes: list.length,
            zoomed: !!zoomedOf[tabId] && list.length > 1,
            // How far along it is: the focused pane's, or that of the first one that says
            progress: (f && f.term.progressState > 0 ? f : list.find(s => s.term.progressState > 0) || { term: { progressState: 0 } }).term.progressState,
            progressValue: (f && f.term.progressState > 0 ? f : list.find(s => s.term.progressState > 0) || { term: { progressValue: 0 } }).term.progressValue
        }
    }
    function changed() {
        version++
        layout()
        if (app) app.markDirty()
    }

    // ---------------------------------------------------------------- tabs and panes

    function focusedDirectory() {
        if (Prefs.newTabDir === "home") return homeDirectory
        const s = focusedSession
        const d = s ? s.term.liveDirectory() : ""
        return d.length > 0 ? d : startDirectory
    }

    function makeSession(directory, program, args, restoredContent, command) {
        const uid = app.allocId()
        if (!program) {
            const sh = Prefs.shellCommand()
            program = sh.program
            args = sh.args
        }
        const s = sessionComponent.createObject(panes, {
            uid: uid,
            program: program || "",
            arguments: args || [],
            workingDirectory: directory,
            homeDirectory: homeDirectory,
            restoredContent: restoredContent || "",
            startCommand: command || ""
        })
        sessions[uid] = s
        return uid
    }

    function newTab(directory, program, args) {
        if (!directory) directory = focusedDirectory()
        const uid = makeSession(directory, program, args)
        const tabId = app.allocId()
        trees[tabId] = { leaf: uid }
        focusOf[tabId] = uid
        const at = indexOfTab(currentTab)
        tabs.insert(at >= 0 ? at + 1 : tabs.count, { uid: tabId, customTitle: "" })
        currentTab = tabId
        changed()
        Qt.callLater(() => tabStrip.ensureVisible(tabId))
    }

    function replaceLeaf(node, uid, withNode) {
        if (node.leaf !== undefined) return node.leaf === uid ? withNode : node
        node.a = replaceLeaf(node.a, uid, withNode)
        node.b = replaceLeaf(node.b, uid, withNode)
        return node
    }
    function removeLeaf(node, uid) {
        if (node.leaf !== undefined) return node.leaf === uid ? null : node
        const a = removeLeaf(node.a, uid), b = removeLeaf(node.b, uid)
        if (!a) return b
        if (!b) return a
        node.a = a
        node.b = b
        return node
    }

    // "h": new pane to the right; "v": new pane below
    function split(dir) {
        const tabId = currentTab
        const focused = focusOf[tabId]
        if (focused === undefined) return
        const uid = makeSession(focusedDirectory())
        trees[tabId] = replaceLeaf(trees[tabId], focused, { id: nextSplitId++, dir: dir, ratio: 0.5, a: { leaf: focused }, b: { leaf: uid } })
        focusOf[tabId] = uid
        zoomedOf[tabId] = false
        changed()
    }

    function destroySession(uid) {
        const s = sessions[uid]
        delete sessions[uid]
        if (s) s.destroy() // hangs up whatever runs in it
    }

    // A pane goes away (its shell ended, or you closed it)
    function removePane(uid) {
        const tabId = tabOf(uid)
        if (tabId < 0) return
        const order = leaves(trees[tabId])
        const tree = removeLeaf(trees[tabId], uid)
        if (!tree) { removeTab(tabId); return }
        trees[tabId] = tree
        if (focusOf[tabId] === uid) {
            // Focus the pane that came before it, like closing a tab
            const left = leaves(tree)
            const i = order.indexOf(uid)
            focusOf[tabId] = left[Math.max(0, Math.min(left.length - 1, i - 1))]
        }
        zoomedOf[tabId] = false
        destroySession(uid)
        changed()
        trimLater.restart()
    }

    function removeTab(tabId) {
        const i = indexOfTab(tabId)
        if (i < 0) return
        if (tabs.count === 1) {
            // The last tab: this window ends, and isn't one to bring back next time
            emptied = true
            if (app && !quick) app.saveSession()
            closeWindow()
            return
        }
        if (tabId === currentTab)
            currentTab = tabs.get(i + 1 < tabs.count ? i + 1 : i - 1).uid
        tabs.remove(i)
        leaves(trees[tabId]).forEach(destroySession)
        delete trees[tabId]
        delete focusOf[tabId]
        delete zoomedOf[tabId]
        changed()
        trimLater.restart()
    }

    // The same, but ask first when a program is still running
    function runningIn(list) {
        if (!Prefs.confirmClose) return []
        return list.filter(s => s.term.liveBusy()).map(s => s.term.foregroundProcess || "A program")
    }
    function describe(names) {
        const unique = names.filter((n, i) => names.indexOf(n) === i)
        if (unique.length === 1) return unique[0] + " is still running"
        return unique.slice(0, -1).join(", ") + " and " + unique[unique.length - 1] + " are still running"
    }
    function requestCloseTab(tabId) {
        const busy = runningIn(sessionsIn(tabId))
        if (busy.length === 0) { removeTab(tabId); return }
        confirm.need().ask("Close this tab?", describe(busy) + " in it. Closing the tab stops it.",
                    "Close tab", () => removeTab(tabId))
    }
    function requestClosePane(uid) {
        const tabId = tabOf(uid)
        if (sessionsIn(tabId).length === 1) { requestCloseTab(tabId); return }
        const busy = runningIn([sessions[uid]])
        if (busy.length === 0) { removePane(uid); return }
        confirm.need().ask("Close this pane?", describe(busy) + " in it. Closing the pane stops it.",
                    "Close pane", () => removePane(uid))
    }
    function requestCloseOthers(tabId) {
        const others = []
        for (let i = 0; i < tabs.count; ++i)
            if (tabs.get(i).uid !== tabId) others.push(tabs.get(i).uid)
        const doIt = () => { currentTab = tabId; others.forEach(t => removeTab(t)) }
        let busy = []
        others.forEach(t => busy = busy.concat(runningIn(sessionsIn(t))))
        if (busy.length === 0) doIt()
        else confirm.need().ask("Close the other tabs?", describe(busy) + " in them. Closing them stops it.",
                         "Close tabs", doIt)
    }

    function askToPaste(uid, text, runs, root) {
        const shown = text.replace(/\n+$/, "")
        const lines = shown.split("\n").length
        const what = lines > 1 ? lines + " lines" : "this"
        let why = !runs ? "They wait until you press Enter."
                : lines > 1 ? "Each line runs straight away, as if you'd pressed Enter after it."
                : "It ends with a line break, so it runs straight away."
        if (!runs && lines === 1) why = "It waits until you press Enter."
        if (root) why += " It asks for administrator rights, so it can change anything on the system."
        confirm.need().ask("Paste " + what + "?", why, "Paste", () => {
            if (sessions[uid]) sessions[uid].term.sendPaste(text)
        }, shown.length > 2000 ? shown.substring(0, 2000) + "…" : shown)
    }

    // Close this window for good (its shells are hung up as it goes)
    function closeWindow() {
        quitting = true
        window.close()
    }

    onClosing: (close) => {
        if (!quitting) {
            let busy = []
            for (const u in sessions) busy = busy.concat(runningIn([sessions[u]]))
            if (busy.length > 0) {
                close.accepted = false
                confirm.need().ask("Close this window?", describe(busy) + " in it. Closing the window stops "
                            + (busy.length === 1 ? "it." : "them."), "Close window", () => closeWindow())
                return
            }
        }
        // Gone for good: destroying the window hangs up its shells and frees its memory.
        // The last window open is saved first, so it comes back next time.
        if (app && !quick && app.windows.length === 1 && !emptied) app.saveSession()
        quitting = true
        Qt.callLater(window.destroy)
    }

    function selectTab(i) {
        if (tabs.count === 0) return
        i = (i + tabs.count) % tabs.count
        currentTab = tabs.get(i).uid
        tabStrip.ensureVisible(currentTab)
    }
    function moveTab(by) {
        const i = indexOfTab(currentTab)
        const j = i + by
        if (i < 0 || j < 0 || j >= tabs.count) return
        tabs.move(i, j, 1)
        tabStrip.ensureVisible(currentTab)
    }
    function focusPane(uid) {
        const tabId = tabOf(uid)
        if (tabId < 0 || focusOf[tabId] === uid) return
        focusOf[tabId] = uid
        changed()
    }
    function toggleZoom() {
        if (sessionsIn(currentTab).length < 2) return
        zoomedOf[currentTab] = !zoomedOf[currentTab]
        changed()
    }
    // Move the keyboard to the nearest pane in a direction (dx, dy)
    function neighbor(dx, dy) {
        const cur = focusedSession
        if (!cur || zoomedOf[currentTab]) return null
        const cx = cur.x + cur.width / 2, cy = cur.y + cur.height / 2
        let best = null, bestScore = 1e9
        for (const s of sessionsIn(currentTab)) {
            if (s === cur) continue
            const ox = s.x + s.width / 2, oy = s.y + s.height / 2
            const along = (ox - cx) * dx + (oy - cy) * dy
            if (along <= 0) continue
            // Must overlap sideways, so "right" doesn't jump to a pane far below
            const overlaps = dx !== 0 ? (s.y < cur.y + cur.height && s.y + s.height > cur.y)
                                      : (s.x < cur.x + cur.width && s.x + s.width > cur.x)
            if (!overlaps) continue
            const score = along + Math.abs((ox - cx) * dy) + Math.abs((oy - cy) * dx)
            if (score < bestScore) { bestScore = score; best = s }
        }
        return best
    }
    function focusToward(dx, dy) {
        const n = neighbor(dx, dy)
        if (n) focusPane(n.uid)
    }

    // ---------------------------------------------------------------- moving panes

    function swapLeaves(node, a, b) {
        if (node.leaf !== undefined) {
            if (node.leaf === a) node.leaf = b
            else if (node.leaf === b) node.leaf = a
            return
        }
        swapLeaves(node.a, a, b)
        swapLeaves(node.b, a, b)
    }
    // Keyboard: trade places with the pane in that direction
    function swapToward(dx, dy) {
        const cur = focusedSession
        const n = neighbor(dx, dy)
        if (!cur || !n) return
        swapLeaves(trees[currentTab], cur.uid, n.uid)
        changed()
    }
    // Take a pane out of its tab without stopping it; a tab left empty goes away
    function detachPane(uid) {
        const tabId = tabOf(uid)
        if (tabId < 0) return
        const tree = removeLeaf(trees[tabId], uid)
        if (tree) {
            trees[tabId] = tree
            if (focusOf[tabId] === uid) focusOf[tabId] = leaves(tree)[0]
            zoomedOf[tabId] = false
        } else {
            tabs.remove(indexOfTab(tabId))
            delete trees[tabId]
            delete focusOf[tabId]
            delete zoomedOf[tabId]
        }
    }
    // Put a pane beside another one ("left", "right", "top", "bottom"), or swap ("center")
    function dropPane(uid, target, side) {
        if (uid === target || tabOf(target) < 0) return
        const tabId = tabOf(target)
        if (side === "center" && tabOf(uid) === tabId) {
            swapLeaves(trees[tabId], uid, target)
        } else {
            if (side === "center") side = "right"
            currentTab = tabId
            detachPane(uid)
            const first = side === "left" || side === "top"
            trees[tabId] = replaceLeaf(trees[tabId], target, {
                id: nextSplitId++, dir: side === "left" || side === "right" ? "h" : "v", ratio: 0.5,
                a: { leaf: first ? uid : target }, b: { leaf: first ? target : uid }
            })
        }
        focusOf[tabId] = uid
        zoomedOf[tabId] = false
        changed()
    }
    // Into another tab, to the right of its focused pane
    function paneToTab(uid, tabId) {
        if (tabOf(uid) === tabId || !trees[tabId]) return
        dropPane(uid, focusOf[tabId], "right")
    }
    function paneToNewTab(uid) {
        const src = tabOf(uid)
        if (src < 0 || sessionsIn(src).length < 2) return
        detachPane(uid)
        const tabId = app.allocId()
        trees[tabId] = { leaf: uid }
        focusOf[tabId] = uid
        tabs.insert(indexOfTab(src) + 1, { uid: tabId, customTitle: "" })
        currentTab = tabId
        changed()
        Qt.callLater(() => tabStrip.ensureVisible(tabId))
    }

    // Dragging a pane by its grip
    property int draggingPane: -1
    property point dragPoint: Qt.point(0, 0)
    property var dropTarget: null // { kind: "pane", uid, side, rect } | { kind: "tab", uid } | { kind: "new" }

    function paneDragMoved(uid, x, y) {
        draggingPane = uid
        dragPoint = Qt.point(x, y)
        let target = null
        // Over the tab strip: a tab, or the + button
        const t = tabStrip.mapFromItem(window.contentItem, x, y)
        if (t.y >= 0 && t.y < tabStrip.height) {
            const hit = tabStrip.tabAt(t.x, t.y)
            if (hit === -2) {
                if (sessionsIn(tabOf(uid)).length > 1) target = { kind: "new" }
            } else if (hit >= 0 && hit !== tabOf(uid)) {
                target = { kind: "tab", uid: hit }
            }
        } else {
            // Over a pane: which side of it, or the middle
            const px = x - panes.x, py = y - panes.y
            for (const s of sessionsIn(currentTab)) {
                if (!s.shown || px < s.x || px >= s.x + s.width || py < s.y || py >= s.y + s.height) continue
                if (s.uid === uid) break
                const rx = (px - s.x) / s.width - 0.5, ry = (py - s.y) / s.height - 0.5
                let side
                if (Math.abs(rx) < 0.17 && Math.abs(ry) < 0.17) side = "center"
                else if (Math.abs(rx) > Math.abs(ry)) side = rx < 0 ? "left" : "right"
                else side = ry < 0 ? "top" : "bottom"
                const hw = (s.width - gap) / 2, hh = (s.height - gap) / 2
                const r = side === "left" ? Qt.rect(s.x, s.y, hw, s.height)
                        : side === "right" ? Qt.rect(s.x + s.width - hw, s.y, hw, s.height)
                        : side === "top" ? Qt.rect(s.x, s.y, s.width, hh)
                        : side === "bottom" ? Qt.rect(s.x, s.y + s.height - hh, s.width, hh)
                        : Qt.rect(s.x, s.y, s.width, s.height)
                target = { kind: "pane", uid: s.uid, side: side, rect: r }
                break
            }
        }
        dropTarget = target
    }
    function paneDragEnded(uid) {
        const t = dropTarget
        draggingPane = -1
        dropTarget = null
        if (!t) return
        if (t.kind === "pane") dropPane(uid, t.uid, t.side)
        else if (t.kind === "tab") paneToTab(uid, t.uid)
        else if (t.kind === "new") paneToNewTab(uid)
    }

    // ---------------------------------------------------------------- layout

    readonly property real gap: 6

    function layout() {
        const tree = trees[currentTab]
        const list = []
        const zoom = !!zoomedOf[currentTab]
        const focused = focusOf[currentTab]
        const visibleUids = []

        function place(uid, x, y, w, h, single) {
            const s = sessions[uid]
            if (!s) return
            s.x = Math.round(x); s.y = Math.round(y)
            s.width = Math.round(x + w) - Math.round(x)
            s.height = Math.round(y + h) - Math.round(y)
            s.single = single
            visibleUids.push(uid)
        }
        function walk(node, x, y, w, h) {
            if (node.leaf !== undefined) { place(node.leaf, x, y, w, h, false); return }
            if (node.dir === "h") {
                const aw = (w - gap) * node.ratio
                walk(node.a, x, y, aw, h)
                walk(node.b, x + aw + gap, y, w - aw - gap, h)
                list.push({ id: node.id, dir: "h", x: x + aw, y: y, w: gap, h: h, start: x, size: w })
            } else {
                const ah = (h - gap) * node.ratio
                walk(node.a, x, y, w, ah)
                walk(node.b, x, y + ah + gap, w, h - ah - gap)
                list.push({ id: node.id, dir: "v", x: x, y: y + ah, w: w, h: gap, start: y, size: h })
            }
        }
        if (tree) {
            if (zoom || tree.leaf !== undefined) place(zoom ? focused : tree.leaf, 0, 0, panes.width, panes.height, true)
            else walk(tree, 0, 0, panes.width, panes.height)
        }
        // Panes in other tabs start once they're looked at, except ones with a command to run
        for (const t in trees) {
            const waiting = Number(t) !== currentTab && panes.width > 0
                            && leaves(trees[t]).some(u => sessions[u] && sessions[u].width < 1 && sessions[u].startCommand.length > 0)
            if (!waiting) continue
            const shownNow = visibleUids.length, dividers = list.length
            if (trees[t].leaf !== undefined) place(trees[t].leaf, 0, 0, panes.width, panes.height, true)
            else walk(trees[t], 0, 0, panes.width, panes.height)
            visibleUids.length = shownNow
            list.length = dividers
        }
        for (const u in sessions) {
            const s = sessions[u]
            const on = visibleUids.indexOf(Number(u)) >= 0
            s.shown = on
            s.focused = on && Number(u) === focused
            s.canDrag = on && (visibleUids.length > 1 || tabs.count > 1)
        }
        const next = zoom ? [] : list
        const rects = {}
        next.forEach(h => rects[h.id] = h)
        handleRects = rects
        const ids = next.map(h => h.id)
        if (ids.length !== handleIds.length || ids.some((id, i) => id !== handleIds[i]))
            handleIds = ids
        if (focusedSession && !confirm.opened && !settingsPage.open && !palette.opened && !layoutDialog.opened && !pathDialog.opened) focusedSession.term.forceActiveFocus()
    }

    onCurrentTabChanged: changed()

    function findSplit(node, id) {
        if (!node || node.leaf !== undefined) return null
        if (node.id === id) return node
        return findSplit(node.a, id) || findSplit(node.b, id)
    }
    function setRatio(id, ratio) {
        const node = findSplit(trees[currentTab], id)
        if (!node) return
        node.ratio = Math.max(0.12, Math.min(0.88, ratio))
        layout()
    }

    // ---------------------------------------------------------------- header

    Item {
        id: header
        anchors { left: parent.left; right: parent.right; top: parent.top }
        // Settings → hide the tab bar while there's only one tab (it comes back while a
        // pane is being dragged, so it can still be dropped into a new tab)
        readonly property bool hidden: Prefs.hideTabBar && tabs.count <= 1 && window.draggingPane < 0
        height: hidden ? 0 : 46
        opacity: hidden ? 0 : 1
        clip: true
        Behavior on height { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutCubic } }
        Behavior on opacity { NumberAnimation { duration: Theme.fast } }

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

        // Settings: a gear made from a cookie with a hole
        Item {
            id: gear
            width: 34; height: 34
            anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
            Cookie {
                anchors.fill: parent
                anchors.margins: 3
                color: gearArea.containsMouse || settingsPage.open ? Theme.primaryContainer : Theme.surface
                lobes: 8
                depth: 0.16
                rotation: settingsPage.open ? 90 : gearArea.containsMouse ? 30 : 0
                Behavior on rotation { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutBack; easing.overshoot: 1.6 } }
            }
            Rectangle {
                anchors.centerIn: parent
                width: 10; height: 10; radius: 5
                color: "transparent"
                border.width: 2.5
                border.color: gearArea.containsMouse || settingsPage.open ? Theme.blue : Theme.subtext
            }
            MouseArea {
                id: gearArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: settingsPage.open ? settingsPage.hide() : settingsPage.show()
            }
        }

        TabStrip {
            id: tabStrip
            anchors { left: badge.right; leftMargin: 10; right: gear.left; rightMargin: 6; top: parent.top; bottom: parent.bottom }
            tabs: tabs
            currentUid: window.currentTab
            dropUid: window.dropTarget && window.dropTarget.kind === "tab" ? window.dropTarget.uid
                   : window.dropTarget && window.dropTarget.kind === "new" ? -2 : -1
            infoFor: function (tabId) { return window.version >= 0 ? window.infoFor(tabId) : null }
            onActivate: (tabId) => window.currentTab = tabId
            onClose: (tabId) => window.requestCloseTab(tabId)
            onNewTab: window.newTab()
            onRenamed: if (window.focusedSession) window.focusedSession.term.forceActiveFocus()
            onTabMenuRequested: (tabId, x, y) => {
                tabMenu.need().uid = tabId
                const p = tabStrip.mapToItem(window.contentItem, x, y)
                tabMenu.item.x = p.x; tabMenu.item.y = p.y
                tabMenu.item.open()
            }
        }
    }

    // ---------------------------------------------------------------- panes

    Item {
        id: panes
        anchors { fill: parent; topMargin: Math.max(8, header.height); leftMargin: 8; rightMargin: 8; bottomMargin: 8 }
        onWidthChanged: window.layout()
        onHeightChanged: window.layout()

        // Dividers: drag to resize; a grip pill shows on hover
        Repeater {
            model: window.handleIds
            delegate: Item {
                required property var modelData
                readonly property var r: window.handleRects[modelData] || ({ dir: "h", x: 0, y: 0, w: 0, h: 0, start: 0, size: 1 })
                readonly property bool horizontal: r.dir === "h"
                x: r.x - (horizontal ? 4 : 0)
                y: r.y - (horizontal ? 0 : 4)
                width: r.w + (horizontal ? 8 : 0)
                height: r.h + (horizontal ? 0 : 8)
                z: 20

                Rectangle {
                    anchors.centerIn: parent
                    width: parent.horizontal ? 4 : (handleArea.pressed ? 56 : 36)
                    height: parent.horizontal ? (handleArea.pressed ? 56 : 36) : 4
                    radius: 2
                    color: handleArea.pressed ? Theme.blue : Theme.outline
                    opacity: handleArea.containsMouse || handleArea.pressed ? 1 : 0
                    Behavior on opacity { NumberAnimation { duration: Theme.fast } }
                    Behavior on width { NumberAnimation { duration: Theme.fast } }
                    Behavior on height { NumberAnimation { duration: Theme.fast } }
                }
                MouseArea {
                    id: handleArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: parent.horizontal ? Qt.SplitHCursor : Qt.SplitVCursor
                    preventStealing: true
                    onPositionChanged: (mouse) => {
                        if (!pressed) return
                        const d = parent.r
                        const p = mapToItem(panes, mouse.x, mouse.y)
                        window.setRatio(parent.modelData, ((parent.horizontal ? p.x : p.y) - d.start) / d.size)
                    }
                    // Double-click: back to an even split
                    onDoubleClicked: window.setRatio(parent.modelData, 0.5)
                }
            }
        }
    }

    // Where a dragged pane would land
    Rectangle {
        id: dropIndicator
        parent: panes
        z: 30
        readonly property var r: window.dropTarget && window.dropTarget.kind === "pane" ? window.dropTarget.rect : null
        visible: opacity > 0
        opacity: r ? 1 : 0
        x: r ? r.x : x; y: r ? r.y : y
        width: r ? r.width : width; height: r ? r.height : height
        radius: 22
        color: Theme.withAlpha(Theme.blue, 0.16)
        border.width: 2
        border.color: Theme.blue
        Behavior on opacity { NumberAnimation { duration: Theme.fast } }
        Behavior on x { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutCubic } }
        Behavior on y { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutCubic } }
        Behavior on width { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutCubic } }
        Behavior on height { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutCubic } }

        // Swapping gets a little label
        Rectangle {
            anchors.centerIn: parent
            visible: !!window.dropTarget && window.dropTarget.side === "center"
            width: swapText.implicitWidth + 28; height: 32
            radius: 16
            color: Theme.blue
            Text {
                id: swapText
                anchors.centerIn: parent
                text: "Swap"
                color: Theme.base
                font { family: Theme.uiFont; pixelSize: 13; weight: Font.DemiBold }
            }
        }
    }

    // The pane being dragged, as a small card under the mouse
    Rectangle {
        id: ghost
        z: 100
        readonly property var session: window.draggingPane >= 0 && window.version >= 0 ? window.sessions[window.draggingPane] : null
        visible: opacity > 0
        opacity: session ? 0.95 : 0
        scale: session ? 1 : 0.8
        x: window.dragPoint.x - width / 2
        y: window.dragPoint.y + 14
        width: Math.min(240, Math.max(150, ghostLabel.implicitWidth + 64))
        height: 52
        radius: 18
        color: Theme.surfaceHigh
        border.width: 2
        border.color: window.dropTarget ? Theme.blue : Theme.outline
        Behavior on opacity { NumberAnimation { duration: Theme.fast } }
        Behavior on scale { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutBack; easing.overshoot: 1.6 } }
        Item {
            id: ghostIcon
            width: 24; height: 24
            anchors { left: parent.left; leftMargin: 14; verticalCenter: parent.verticalCenter }
            Cookie { anchors.fill: parent; color: Theme.blue }
            Text {
                anchors.centerIn: parent
                anchors.verticalCenterOffset: -1
                text: "›_"
                color: Theme.base
                font { family: Theme.monoFonts[1]; pixelSize: 11; weight: Font.Black }
            }
        }
        Text {
            id: ghostLabel
            anchors { left: ghostIcon.right; leftMargin: 10; right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
            text: !window.dropTarget ? (ghost.session ? ghost.session.label : "")
                : window.dropTarget.kind === "new" ? "Move to a new tab"
                : window.dropTarget.kind === "tab" ? "Move to “" + window.tabLabel(window.dropTarget.uid) + "”"
                : window.dropTarget.side === "center" ? "Swap panes"
                : ({ left: "Move to the left", right: "Move to the right", top: "Move above", bottom: "Move below" })[window.dropTarget.side]
            elide: Text.ElideRight
            color: Theme.text
            font { family: Theme.uiFont; pixelSize: 13; weight: Font.Medium }
        }
    }

    Component {
        id: sessionComponent
        Session {
            id: s
            onCloseRequested: window.removePane(s.uid)
            onFocusRequested: window.focusPane(s.uid)
            onContextMenuRequested: (x, y) => {
                contextMenu.need().terminal = s.term
                contextMenu.item.paneUid = s.uid
                contextMenu.item.commandIndex = s.term.commandAt(y - s.term.y)
                contextMenu.item.panes = window.sessionsIn(window.tabOf(s.uid)).length
                const p = s.mapToItem(window.contentItem, x, y)
                contextMenu.item.openAt(p.x, p.y)
            }
            onCommandFinished: (name, seconds, exitCode) => window.commandFinished(s, name, seconds, exitCode)
            onDragMoved: (x, y) => window.paneDragMoved(s.uid, x, y)
            onDragEnded: window.paneDragEnded(s.uid)
            acceptDrops: !settingsPage.open && !confirm.opened && !palette.opened && !layoutDialog.opened && !pathDialog.opened
            onPasteQuestion: (text, runs, root) => window.askToPaste(s.uid, text, runs, root)
            lifted: window.draggingPane === s.uid
            showProgress: header.hidden
            onHasBellChanged: window.version++
            onHasActivityChanged: window.version++
            onHasDoneChanged: window.version++
            Connections {
                target: s.term
                function onBell() { if (!window.active) window.alert(0) }
            }
        }
    }

    // ---------------------------------------------------------------- notifications

    function duration(seconds) {
        seconds = Math.round(seconds)
        if (seconds < 60) return seconds + " s"
        const m = Math.floor(seconds / 60), sec = seconds % 60
        if (m < 60) return m + " min" + (sec > 0 ? " " + sec + " s" : "")
        return Math.floor(m / 60) + " h " + (m % 60) + " min"
    }

    // A program that ran for a while finished somewhere you weren't looking
    function commandFinished(session, name, seconds, exitCode) {
        if (!Prefs.notifyDone || seconds < Prefs.notifyAfter) return
        const looking = session.shown && session.focused && window.active
        if (looking) return
        if (!session.shown) session.hasDone = true
        const tabId = tabOf(session.uid)
        const where = tabLabel(tabId)
        const what = name.length > 0 ? (name.length > 48 ? name.substring(0, 47) + "…" : name) : "Command"
        Notifier.notify(exitCode > 0 ? what + " failed" : what + " finished",
                        (exitCode > 0 ? "Exit status " + exitCode + " after " : "Ran for ") + duration(seconds)
                        + (where.length > 0 ? " in “" + where + "”" : ""),
                        String(session.uid))
        if (!window.active) window.alert(0)
    }

    Connections {
        target: Notifier
        function onActivated(tag) {
            const uid = Number(tag)
            const tabId = window.tabOf(uid)
            if (tabId < 0) return
            window.currentTab = tabId
            window.focusPane(uid)
            window.raise()
            window.requestActivate()
        }
    }

    // ---------------------------------------------------------------- settings

    // The colour engine follows the setting and the screen the window is on
    // The colour engine follows the screen of whichever window you're using
    function claimScreen() { if (window.active && window.screen) ColorScheme.screenName = window.screen.name }
    onActiveChanged: {
        claimScreen()
        // The quick terminal: click elsewhere and it gets out of the way
        if (quick && !active && shownQuick && Prefs.quickHideOnBlur) blurHide.restart()
    }
    onScreenChanged: claimScreen()

    // Command history, on the right; also only there while it's open
    Loader {
        id: historyLoader
        anchors { top: parent.top; right: parent.right; bottom: parent.bottom; topMargin: Math.max(8, header.height) + 8; rightMargin: 16; bottomMargin: 16 }
        width: Math.min(400, parent.width - 32)
        z: 40
        active: false
        sourceComponent: Component {
            HistoryPanel {
                session: window.focusedSession
                onSaveRequested: (text, command) => window.saveText(window.focusedSession, text, command)
                onClosed: {
                    if (window.focusedSession) window.focusedSession.term.forceActiveFocus()
                    unloadHistory.restart()
                }
            }
        }
    }
    Timer { id: unloadHistory; interval: 600; onTriggered: if (historyLoader.item && !historyLoader.item.open) historyLoader.active = false }
    function toggleHistory() {
        if (historyLoader.item && historyLoader.item.open) { historyLoader.item.hide(); return }
        unloadHistory.stop()
        historyLoader.active = true
        historyLoader.item.show()
    }

    // The settings page only exists while it's open, so it costs nothing the rest of the time
    Loader {
        id: settingsLoader
        anchors { fill: parent; topMargin: Math.max(8, header.height); leftMargin: 8; rightMargin: 8; bottomMargin: 8 }
        z: 50
        active: false
        sourceComponent: Component {
            SettingsPage {
                onClosed: {
                    if (window.focusedSession) window.focusedSession.term.forceActiveFocus()
                    unloadSettings.restart()
                }
                onSaveLayout: window.saveLayout()
                onOpenLayout: (name) => { settingsPage.hide(); window.openLayout(Layouts.find(name)) }
                onEditLayout: (name) => layoutDialog.need().edit(Layouts.find(name), name)
                onDeleteLayout: (name) => confirm.need().ask("Delete this layout?", "“" + name + "” is gone for good. Open windows aren't affected.",
                                                      "Delete", () => Layouts.remove(name))
            }
        }
    }
    Timer {
        id: unloadSettings
        interval: 600 // after the closing fade
        onTriggered: if (settingsLoader.item && !settingsLoader.item.open) {
            settingsLoader.active = false
            Config.trimMemory()
        }
    }
    QtObject {
        id: settingsPage
        readonly property bool open: settingsLoader.item ? settingsLoader.item.open : false
        function show() {
            unloadSettings.stop()
            settingsLoader.active = true
            settingsLoader.item.show()
        }
        function hide() { if (settingsLoader.item) settingsLoader.item.hide() }
    }
    // For main.cpp's test snapshots
    function showPage(name: string) { if (name === "settings") settingsPage.show(); else if (name === "history") toggleHistory()
        else if (name === "palette") openPalette(); else if (name === "layout") saveLayout()
        else if (name === "shortcuts") { settingsPage.show(); settingsLoader.item.showShortcuts() } }

    // ---------------------------------------------------------------- popups

    LazyPopup {
        id: contextMenu
        sourceComponent: Component {
            ContextMenu {
                onNewTabRequested: window.newTab()
                onNewWindowRequested: window.app.openWindow(window.focusedDirectory())
                onSplitRequested: (dir) => { window.focusPane(paneUid); window.split(dir) }
                onClosePaneRequested: window.requestClosePane(paneUid)
                onMoveToNewTabRequested: window.paneToNewTab(paneUid)
                onSettingsRequested: settingsPage.show()
                onSearchRequested: { window.focusPane(paneUid); if (window.focusedSession) window.focusedSession.openSearch() }
                onPaletteRequested: { window.focusPane(paneUid); Qt.callLater(window.openPalette) }
                onSaveOutputRequested: (index) => {
                    const s = window.sessions[paneUid]
                    if (s) window.saveText(s, s.term.commandOutput(index), s.term.commandText(index))
                }
                onHistoryRequested: { window.focusPane(paneUid); if (!(historyLoader.item && historyLoader.item.open)) window.toggleHistory() }
                onClosed: if (window.focusedSession && !confirm.opened) window.focusedSession.term.forceActiveFocus()
            }
        }
    }

    LazyPopup {
        id: tabMenu
        sourceComponent: Component {
            TabMenu {
                onRename: (tabId) => tabStrip.startRename(tabId)
                onCloseTab: (tabId) => window.requestCloseTab(tabId)
                onCloseOthers: (tabId) => window.requestCloseOthers(tabId)
                onClosed: if (window.focusedSession && !confirm.opened) window.focusedSession.term.forceActiveFocus()
            }
        }
    }

    LazyPopup {
        id: confirm
        sourceComponent: Component {
            ConfirmDialog {
                onClosed: window.refocus()
            }
        }
    }

    // ---------------------------------------------------------------- saving text to a file

    LazyPopup { id: pathDialog; sourceComponent: Component { PathDialog { onClosed: window.refocus() } } }
    property var saving: null // { request, uid, text, path }: the file picker is open for it
    function saveText(session, text, command) {
        if (text.length === 0) { session.say("There's nothing to save"); return }
        // Named after the command, as far as a file name can be
        let name = command.split("\n")[0].replace(/[\/\\\x00-\x1f]+/g, "_").replace(/^[.\s]+/, "").substring(0, 60).trim()
        if (name.length === 0) name = "terminal " + Qt.formatDateTime(new Date(), "yyyy-MM-dd HH.mm")
        const folder = session.term.liveDirectory() || homeDirectory
        saving = { uid: session.uid, text: text + "\n", path: folder.replace(/\/$/, "") + "/" + name + ".txt",
                   request: FilePicker.save("Save to a file", folder, name + ".txt") }
    }
    function writeTo(path, job) {
        const problem = Config.writeText(path, job.text)
        const s = sessions[job.uid] || focusedSession
        if (s) s.say(problem.length > 0 ? "Couldn't save it: " + problem : "Saved " + path.substring(path.lastIndexOf("/") + 1))
    }
    Connections {
        target: FilePicker
        enabled: window.saving !== null
        function onPicked(request, path) {
            const job = window.saving
            if (!job || job.request !== request) return
            window.saving = null
            window.writeTo(path, job)
        }
        function onCancelled(request) { if (window.saving && window.saving.request === request) window.saving = null }
        function onUnavailable(request) {
            const job = window.saving
            if (!job || job.request !== request) return
            window.saving = null
            pathDialog.need().ask(job.path, path => window.writeTo(path, job))
        }
    }

    // ---------------------------------------------------------------- command palette and layouts

    LazyPopup {
        id: palette
        sourceComponent: Component {
            CommandPalette {
                onDone: window.refocus()
            }
        }
    }
    LazyPopup {
        id: layoutDialog
        sourceComponent: Component {
            LayoutDialog {
                onSaved: (name) => { if (window.focusedSession) window.focusedSession.say("Saved “" + name + "”") }
                onFailed: if (window.focusedSession) window.focusedSession.say("Couldn't write " + Config.layoutsFile)
                onClosed: window.refocus()
            }
        }
    }
    function refocus() {
        if (settingsPage.open) settingsLoader.item.forceActiveFocus()
        else if (focusedSession && !confirm.opened) focusedSession.term.forceActiveFocus()
    }

    // The open tabs, for the palette of any window
    function tabList() {
        const out = []
        for (let i = 0; i < tabs.count; ++i) out.push({ uid: tabs.get(i).uid, label: tabLabel(tabs.get(i).uid) || "Terminaali" })
        return out
    }
    function goToTab(tabId) {
        if (indexOfTab(tabId) < 0) return
        currentTab = tabId
        tabStrip.ensureVisible(tabId)
        if (quick && !shownQuick) reveal()
        else if (!active) { raise(); requestActivate() }
    }

    // Whether an action would do anything right now
    function applies(id) {
        const term = focusedSession ? focusedSession.term : null
        const several = sessionsIn(currentTab).length > 1
        if (id === "palette" || id === "lastTab" || /^tab\d$/.test(id)) return false // tabs are listed by name
        if (/^(focus|swap)(Left|Right|Up|Down)$/.test(id) || id === "zoomPane" || id === "paneToNewTab") return several
        if (/^(next|previous)Tab$|^moveTab/.test(id)) return tabs.count > 1
        if (!term) return true
        if (id === "copy") return term.hasSelection
        if (/^(page|scroll)|^clearScrollback$/.test(id)) return !term.altScreen && term.scrollbackSize > 0
        if (/^(previous|next)Prompt$|^selectOutput$|^saveOutput$|^history$/.test(id)) return !term.altScreen && term.hasShellIntegration
        return true
    }
    function layoutEntries() {
        Layouts.reload()
        return Layouts.list.map(l => ({
            id: "layout:" + l.name, name: l.name, group: "Layout  ·  " + Layouts.describe(l), keys: "",
            run: () => openLayout(l), other: () => app.openWindow(focusedDirectory(), "", [], l)
        }))
    }
    function openPalette() {
        const list = []
        const act = (id) => () => {
            if (settingsPage.open && id !== "settings") settingsPage.hide()
            if (Shortcuts.isForTerminal(id)) { if (focusedSession) focusedSession.term.runShortcut(id) }
            else runShortcut(id)
        }
        for (const g of Shortcuts.groups)
            for (const a of g.actions)
                if (applies(a.id))
                    list.push({ id: a.id, name: a.name, group: g.title, keys: a.keys.length > 0 ? a.keys[0].label : "", run: act(a.id) })
        list.push({ id: "editShortcuts", name: "Edit shortcuts", group: "Settings", keys: "", run: () => showPage("shortcuts") })
        if (tabs.count > 1)
            list.push({ id: "closeOthers", name: "Close other tabs", group: "Windows and tabs", keys: "", run: () => requestCloseOthers(currentTab) })
        const open = app.windows.concat(app.quickWindow ? [app.quickWindow] : [])
        for (const w of open)
            for (const t of w.tabList())
                if (w !== window || t.uid !== currentTab)
                    list.push({ id: "tab:" + t.uid, name: t.label, group: w === window ? "Tab" : w.quick ? "Tab in the quick terminal" : "Tab in another window",
                                keys: "", run: () => w.goToTab(t.uid) })
        palette.need().show(list.concat(layoutEntries()), "Search actions, tabs and layouts")
    }

    // A layout's tabs, added after the ones already open
    function openLayout(layout) {
        if (!layout) return
        const first = tabs.count
        if (!addTabs(layout.tabs)) return
        currentTab = tabs.get(first + Math.max(0, Math.min(tabs.count - first - 1, layout.current || 0))).uid
        changed()
        Qt.callLater(() => tabStrip.ensureVisible(currentTab))
    }
    // This window's tabs, splits and folders, with what's running now as each pane's command
    function saveLayout() {
        const out = { name: "", current: Math.max(0, indexOfTab(currentTab)), tabs: [] }
        const home = dir => dir === homeDirectory ? "~" : dir.indexOf(homeDirectory + "/") === 0 ? "~" + dir.substring(homeDirectory.length) : dir
        const copy = node => {
            if (node.leaf === undefined) return { dir: node.dir, ratio: Math.round(node.ratio * 1000) / 1000, a: copy(node.a), b: copy(node.b) }
            const term = sessions[node.leaf].term
            return { leaf: { dir: home(term.liveDirectory()), command: term.runningCommand() } }
        }
        for (let i = 0; i < tabs.count; ++i) {
            const t = tabs.get(i)
            out.tabs.push({ title: t.customTitle, zoomed: !!zoomedOf[t.uid], focus: Math.max(0, leaves(trees[t.uid]).indexOf(focusOf[t.uid])), tree: copy(trees[t.uid]) })
        }
        layoutDialog.need().edit(out)
    }

    // ---------------------------------------------------------------- keyboard

    // Which keys do what is in Shortcuts (src/shortcuts.cpp); the ones for a terminal alone
    // (copy, scroll, zoom…) go to TerminalView
    Connections {
        target: Shortcuts
        function onActivated(target, id) {
            if (target !== window || confirm.opened || layoutDialog.opened || pathDialog.opened) return
            if (!palette.opened) { window.runShortcut(id); return }
            // The palette's own keys close it again; others do what they do once it's gone
            if (id !== "palette") palette.item.chosen = () => window.runShortcut(id)
            palette.item.close()
        }
    }
    function runShortcut(id) {
        const pane = focusedSession
        switch (id) {
        case "newWindow": app.openWindow(focusedDirectory()); break
        case "newTab": newTab(); break
        case "closeTab": requestCloseTab(currentTab); break
        case "nextTab": selectTab(indexOfTab(currentTab) + 1); break
        case "previousTab": selectTab(indexOfTab(currentTab) - 1); break
        case "moveTabLeft": moveTab(-1); break
        case "moveTabRight": moveTab(1); break
        case "renameTab": tabStrip.startRename(currentTab); break
        case "palette": openPalette(); break
        case "openLayout": palette.need().show(layoutEntries(), "Open a layout"); break
        case "saveLayout": saveLayout(); break
        case "saveAll": if (focusedSession) saveText(focusedSession, focusedSession.term.allText(), ""); break
        case "saveOutput": {
            if (!focusedSession) break
            const last = focusedSession.term.lastFinishedCommand()
            if (last >= 0) saveText(focusedSession, focusedSession.term.commandOutput(last), focusedSession.term.commandText(last))
            else focusedSession.say("No finished command here. This needs shell integration.")
            break
        }
        case "settings": settingsPage.open ? settingsPage.hide() : settingsPage.show(); break
        case "splitRight": split("h"); break
        case "splitDown": split("v"); break
        case "closePane": if (pane) requestClosePane(pane.uid); break
        case "zoomPane": toggleZoom(); break
        case "paneToNewTab": if (pane && sessionsIn(currentTab).length > 1) paneToNewTab(pane.uid); break
        case "focusLeft": focusToward(-1, 0); break
        case "focusRight": focusToward(1, 0); break
        case "focusUp": focusToward(0, -1); break
        case "focusDown": focusToward(0, 1); break
        case "swapLeft": swapToward(-1, 0); break
        case "swapRight": swapToward(1, 0); break
        case "swapUp": swapToward(0, -1); break
        case "swapDown": swapToward(0, 1); break
        case "search": if (pane) pane.openSearch(); break
        case "history": toggleHistory(); break
        case "lastTab": selectTab(tabs.count - 1); break
        default: if (id.startsWith("tab")) selectTab(Math.min(Number(id.substring(3)), tabs.count) - 1)
        }
    }

    // Hand memory freed by closed panes back to the system (glibc keeps it otherwise)
    Timer { id: trimLater; interval: 2000; onTriggered: Config.trimMemory() }

    // ---------------------------------------------------------------- quick terminal

    // Its card: rounded, in the window colour, sliding down from the top edge
    Rectangle {
        visible: window.quick
        anchors.fill: parent
        z: -1
        radius: Theme.radiusLarge
        color: Prefs.windowColor
        border.width: 1
        border.color: Theme.surfaceHigh
    }

    function reveal() {
        const scr = window.screen
        const h = Math.round((scr ? scr.height : 900) * Prefs.quickHeight)
        if (!quickPrepared) {
            // A layer-shell panel where possible (set up before the first show)
            QuickPanel.prepare(window)
            quickPrepared = true
        }
        if (scr) {
            window.width = scr.width - 16
            if (!QuickPanel.layerShell) { window.x = scr.virtualX + 8; window.y = scr.virtualY + 8 }
        }
        window.height = h
        shownQuick = true
        slide.stop()
        window.contentItem.y = -h
        window.show()
        window.raise()
        window.requestActivate()
        slide.to = 0
        slide.start()
    }
    function conceal() {
        if (!shownQuick) return
        shownQuick = false
        slide.stop()
        slide.to = -window.height
        slide.start()
    }
    NumberAnimation {
        id: slide
        target: window.contentItem
        property: "y"
        duration: Theme.medium
        easing.type: to === 0 ? Easing.OutCubic : Easing.InCubic
        onFinished: if (!window.shownQuick) window.hide()
    }
    // Click elsewhere and it gets out of the way (Settings → Quick terminal)
    Timer {
        id: blurHide
        interval: 150
        onTriggered: if (window.quick && window.shownQuick && !window.active && !confirm.opened) window.conceal()
    }

    // ---------------------------------------------------------------- saving and restoring

    // This window as plain data: size, tabs, how they're split, each pane's folder and text
    function snapshot() {
        if (emptied || quick) return null // the quick terminal isn't part of the session
        const out = { width: window.width, height: window.height, current: Math.max(0, indexOfTab(currentTab)), tabs: [] }
        for (let i = 0; i < tabs.count; ++i) {
            const t = tabs.get(i)
            const tree = trees[t.uid]
            if (!tree) continue
            const order = leaves(tree)
            out.tabs.push({
                title: t.customTitle,
                zoomed: !!zoomedOf[t.uid],
                focus: Math.max(0, order.indexOf(focusOf[t.uid])),
                tree: saveNode(tree)
            })
        }
        return out
    }
    function saveNode(node) {
        if (node.leaf !== undefined) {
            const s = sessions[node.leaf]
            return { leaf: {
                dir: s ? s.term.liveDirectory() : homeDirectory,
                content: s && Prefs.restoreContent ? s.term.saveContent(1000) : ""
            } }
        }
        return { dir: node.dir, ratio: node.ratio, a: saveNode(node.a), b: saveNode(node.b) }
    }

    // ...and back. Programs that were running aren't started again: each pane gets a shell
    // in its folder, with its old text above.
    function loadNode(node) {
        if (node.leaf !== undefined) {
            // Layouts write the home folder as ~, and may have a command to run
            const dir = String(node.leaf.dir || "~").trim().replace(/^~(?=\/|$)/, homeDirectory)
            return { leaf: makeSession(Config.dirExists(dir) ? dir : homeDirectory, "", [], node.leaf.content || "", node.leaf.command || "") }
        }
        return { id: nextSplitId++, dir: node.dir === "v" ? "v" : "h",
                 ratio: Math.max(0.12, Math.min(0.88, Number(node.ratio) || 0.5)),
                 a: loadNode(node.a), b: loadNode(node.b) }
    }
    function restore(data) {
        if (data.width > 200 && data.height > 150) { window.width = data.width; window.height = data.height }
        if (!addTabs(data.tabs || [])) return false
        currentTab = tabs.get(Math.max(0, Math.min(tabs.count - 1, data.current || 0))).uid
        changed()
        return true
    }
    function addTabs(list) {
        const before = tabs.count
        for (const t of list) {
            if (!t.tree) continue
            const tabId = app.allocId()
            trees[tabId] = loadNode(t.tree)
            const order = leaves(trees[tabId])
            focusOf[tabId] = order[Math.max(0, Math.min(order.length - 1, t.focus || 0))]
            zoomedOf[tabId] = !!t.zoomed && order.length > 1
            tabs.append({ uid: tabId, customTitle: t.title || "" })
        }
        return tabs.count > before
    }

    Component.onCompleted: {
        Shortcuts.attach(window)
        if (!(restoreData && restore(restoreData)))
            newTab(startDirectory, startProgram, startArguments)
        trimLater.interval = 4000 // and once start-up has settled
        trimLater.restart()
    }
}
