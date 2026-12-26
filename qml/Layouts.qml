pragma Singleton
import QtQuick
import TerminaaliCore

// Saved layouts: a set of tabs and panes, each pane with a folder and a command, to open in
// one go. Kept in ~/.config/terminaali/layouts.json, in the same shape as the saved session:
//   { name, current, tabs: [{ title, focus, zoomed, tree }] }
//   tree: { leaf: { dir, command } } or { dir: "h"|"v", ratio, a, b }
QtObject {
    id: root
    property var list: []
    property var unread: [] // ones a hand edit broke: left as they are when the rest is saved

    // Read again each time they're about to be used, as the file can be edited by hand
    function reload() {
        let data = null
        try { data = JSON.parse(Config.loadLayouts()) } catch (e) { }
        const all = data && Array.isArray(data.layouts) ? data.layouts : []
        const fine = l => !!l && typeof l.name === "string" && Array.isArray(l.tabs) && l.tabs.length > 0
                          && l.tabs.every(t => !!t && wellFormed(t.tree))
        list = all.filter(fine)
        unread = all.filter(l => !fine(l))
    }
    function wellFormed(node) {
        if (!node) return false
        if (node.leaf !== undefined) return !!node.leaf
        return wellFormed(node.a) && wellFormed(node.b)
    }

    function find(name) {
        const n = name.trim().toLowerCase()
        return list.find(l => l.name.toLowerCase() === n) || null
    }
    // Saves a layout, in the place of the one called `replacing` or of one with its own name
    function save(layout, replacing) {
        reload()
        const old = replacing ? find(replacing) : null
        const same = find(layout.name)
        const next = list.filter(l => l !== same || l === old)
        const at = old ? next.indexOf(old) : -1
        if (at >= 0) next[at] = layout
        else next.push(layout)
        return write(next)
    }
    function remove(name) {
        reload()
        const l = find(name)
        return write(list.filter(x => x !== l))
    }
    function write(next) {
        next.sort((a, b) => a.name.localeCompare(b.name))
        const ok = Config.saveLayouts(JSON.stringify({ version: 1, layouts: next.concat(unread) }, null, 2) + "\n")
        reload()
        return ok
    }

    function leavesOf(node, out) {
        out = out || []
        if (node.leaf !== undefined) out.push(node.leaf)
        else { leavesOf(node.a, out); leavesOf(node.b, out) }
        return out
    }
    // "2 tabs, 3 panes · btop, npm run dev"
    function describe(layout) {
        let panes = []
        layout.tabs.forEach(t => leavesOf(t.tree, panes))
        const count = (n, what) => n + " " + what + (n === 1 ? "" : "s")
        const commands = panes.map(p => (p.command || "").split("\n")[0]).filter(c => c.length > 0)
        return count(layout.tabs.length, "tab") + ", " + count(panes.length, "pane")
               + (commands.length > 0 ? "  ·  " + commands.join(", ") : "")
    }

    Component.onCompleted: reload()
}
