import QtQuick

// A menu or dialog that isn't made until it's first needed: need() gives the real thing
Loader {
    readonly property bool opened: item ? item.opened : false
    active: false
    function need() { active = true; return item }
}
