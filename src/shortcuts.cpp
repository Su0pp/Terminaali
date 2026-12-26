#include "shortcuts.h"
#include "config.h"

#include <QKeyEvent>
#include <QKeySequence>

Shortcuts *Shortcuts::s_instance = nullptr;

namespace {
constexpr int kModifiers = int(Qt::ShiftModifier) | int(Qt::ControlModifier) | int(Qt::AltModifier) | int(Qt::MetaModifier);

bool isModifier(int key)
{
    switch (key) {
    case Qt::Key_Shift: case Qt::Key_Control: case Qt::Key_Alt: case Qt::Key_Meta: case Qt::Key_AltGr:
    case Qt::Key_Super_L: case Qt::Key_Super_R: case Qt::Key_Hyper_L: case Qt::Key_Hyper_R:
    case Qt::Key_CapsLock: case Qt::Key_NumLock: case Qt::Key_ScrollLock: case Qt::Key_Multi_key:
        return true;
    default:
        return false;
    }
}

bool isLetter(int key) { return key < 0x1000000 && QChar::isLetter(uint(key)); }

// Key and modifiers as one number, the way QKeySequence counts them; 0 for a lone modifier
int combined(const QKeyEvent *e)
{
    int key = e->key();
    int mods = int(e->modifiers()) & kModifiers;
    if (key == 0 || key == Qt::Key_unknown || isModifier(key))
        return 0;
    if (key == Qt::Key_Backtab) {
        key = Qt::Key_Tab;
        mods |= int(Qt::ShiftModifier);
    } else if (key == Qt::Key_Enter) {
        key = Qt::Key_Return;
    }
    return mods | key;
}

int parse(const QString &keys)
{
    const QKeySequence s = QKeySequence::fromString(keys, QKeySequence::PortableText);
    return s.count() == 1 ? s[0].toCombined() : 0;
}

QString text(int combination)
{
    return QKeySequence(QKeyCombination::fromCombined(combination)).toString(QKeySequence::PortableText);
}

// How one key and its modifiers are kept in the settings file
const QString kNone = QStringLiteral("none"), kBetween = QStringLiteral("; ");
} // namespace

Shortcuts::Shortcuts(Config *config, QObject *parent) : QObject(parent), m_config(config)
{
    s_instance = this;
    QString group;
    auto add = [&](const char *id, const char *name, Scope scope, const QStringList &defaults) {
        m_actions.append(Action{QString::fromLatin1(id), group, QString::fromUtf8(name), scope, defaults, defaults});
    };

    group = QStringLiteral("Windows and tabs");
    add("newWindow", "New window", Window, {"Ctrl+Shift+N"});
    add("newTab", "New tab", Window, {"Ctrl+Shift+T"});
    add("closeTab", "Close tab", Window, {"Ctrl+Shift+Q"});
    add("nextTab", "Next tab", Window, {"Ctrl+Tab", "Ctrl+PgDown"});
    add("previousTab", "Previous tab", Window, {"Ctrl+Shift+Tab", "Ctrl+PgUp"});
    add("moveTabLeft", "Move tab left", Window, {"Ctrl+Shift+PgUp"});
    add("moveTabRight", "Move tab right", Window, {"Ctrl+Shift+PgDown"});
    add("renameTab", "Rename tab", Window, {"Ctrl+Shift+R"});
    add("palette", "Command palette", Window, {"Ctrl+Shift+P"});
    add("openLayout", "Open a layout", Window, {});
    add("saveLayout", "Save as a layout", Window, {});
    add("settings", "Settings", Window, {"Ctrl+,"});

    group = QStringLiteral("Panes");
    add("splitRight", "Split right", Window, {"Ctrl+Shift+E"});
    add("splitDown", "Split down", Window, {"Ctrl+Shift+O"});
    add("closePane", "Close pane", Window, {"Ctrl+Shift+W"});
    add("zoomPane", "Zoom pane to fill the tab, and back", Window, {"Ctrl+Shift+Z"});
    add("paneToNewTab", "Move pane to a new tab", Window, {});
    add("focusLeft", "Go to the pane on the left", Window, {"Ctrl+Alt+Left"});
    add("focusRight", "Go to the pane on the right", Window, {"Ctrl+Alt+Right"});
    add("focusUp", "Go to the pane above", Window, {"Ctrl+Alt+Up"});
    add("focusDown", "Go to the pane below", Window, {"Ctrl+Alt+Down"});
    add("swapLeft", "Swap with the pane on the left", Window, {"Ctrl+Alt+Shift+Left"});
    add("swapRight", "Swap with the pane on the right", Window, {"Ctrl+Alt+Shift+Right"});
    add("swapUp", "Swap with the pane above", Window, {"Ctrl+Alt+Shift+Up"});
    add("swapDown", "Swap with the pane below", Window, {"Ctrl+Alt+Shift+Down"});

    group = QStringLiteral("Text and scrollback");
    add("copy", "Copy", Terminal, {"Ctrl+Shift+C"});
    add("paste", "Paste", Terminal, {"Ctrl+Shift+V", "Shift+Ins"});
    add("selectAll", "Select all", Terminal, {"Ctrl+Shift+A"});
    add("search", "Search", Window, {"Ctrl+Shift+F"});
    add("hints", "Pick with hints", Terminal, {"Ctrl+Shift+H"});
    add("pageUp", "Scroll back a page", Terminal, {"Shift+PgUp"});
    add("pageDown", "Scroll forward a page", Terminal, {"Shift+PgDown"});
    add("scrollTop", "Scroll to the top", Terminal, {"Ctrl+Shift+Home"});
    add("scrollBottom", "Scroll to the bottom", Terminal, {"Ctrl+Shift+End"});
    add("clearScrollback", "Clear scrollback", Terminal, {});
    add("saveAll", "Save everything in the pane to a file", Window, {});
    add("zoomIn", "Bigger text", Terminal, {"Ctrl+=", "Ctrl++"});
    add("zoomOut", "Smaller text", Terminal, {"Ctrl+-"});
    add("zoomReset", "Normal text size", Terminal, {"Ctrl+0"});

    group = QStringLiteral("Commands (with shell integration)");
    add("history", "Command history", Window, {"Ctrl+Shift+L"});
    add("previousPrompt", "Previous prompt", Terminal, {"Ctrl+Shift+Up"});
    add("nextPrompt", "Next prompt", Terminal, {"Ctrl+Shift+Down"});
    add("saveOutput", "Save the last command's output to a file", Window, {});
    add("selectOutput", "Select the last command's output", Terminal, {"Ctrl+Shift+G"});

    group = QStringLiteral("Go to a tab");
    for (int i = 1; i <= 8; ++i) {
        const QByteArray n = QByteArray::number(i);
        add(("tab" + n).constData(), ("Tab " + n).constData(), Window, {QStringLiteral("Alt+%1").arg(i)});
    }
    add("lastTab", "Last tab", Window, {"Alt+9"});

    load();
    connect(m_config, &Config::wasReset, this, [this] { load(); emit changed(); });
}

Shortcuts::Action *Shortcuts::find(const QString &id)
{
    for (Action &a : m_actions)
        if (a.id == id)
            return &a;
    return nullptr;
}

const Shortcuts::Action *Shortcuts::find(const QString &id) const
{
    return const_cast<Shortcuts *>(this)->find(id);
}

bool Shortcuts::isForTerminal(const QString &id) const
{
    const Action *a = find(id);
    return a && a->scope == Terminal;
}

void Shortcuts::load()
{
    for (Action &a : m_actions) {
        const QString saved = m_config->value(QStringLiteral("shortcuts/") + a.id, QString()).toString();
        a.keys = a.defaults;
        if (saved.isEmpty())
            continue;
        a.keys.clear();
        if (saved == kNone)
            continue;
        for (const QString &k : saved.split(kBetween))
            if (const int c = parse(k)) // skips what a hand edit got wrong
                a.keys << text(c);
    }
    index();
}

void Shortcuts::store(Action &a)
{
    const QString key = QStringLiteral("shortcuts/") + a.id;
    if (a.keys == a.defaults)
        m_config->remove(key);
    else
        m_config->setValue(key, a.keys.isEmpty() ? kNone : a.keys.join(kBetween));
}

void Shortcuts::index()
{
    m_byKey.clear();
    // Keys you picked win over another action's default
    for (const bool picked : {true, false})
        for (int i = 0; i < m_actions.size(); ++i) {
            const Action &a = m_actions[i];
            if ((a.keys != a.defaults) != picked)
                continue;
            for (const QString &k : a.keys) {
                const int c = parse(k);
                if (c && !m_byKey.contains(c))
                    m_byKey.insert(c, i);
            }
        }
}

QString Shortcuts::match(const QKeyEvent *e, Scope scope) const
{
    const int c = combined(e);
    if (!c)
        return {};
    auto it = m_byKey.constFind(c);
    // Some layouts need Shift to type a sign: Ctrl++ should work there too
    const int key = c & ~kModifiers;
    if (it == m_byKey.cend() && (c & int(Qt::ShiftModifier)) && key > Qt::Key_Space && key < 0x1000000 && !isLetter(key))
        it = m_byKey.constFind(c & ~int(Qt::ShiftModifier));
    if (it == m_byKey.cend() || m_actions[*it].scope != scope)
        return {};
    return m_actions[*it].id;
}

QString Shortcuts::label(const QString &keys) const
{
    QString s = keys;
    // Only at the end, where the key itself is
    auto rename = [&](const char *from, const char *to) {
        const QLatin1String f(from);
        if (s == f || s.endsWith(QLatin1Char('+') + f))
            s = s.chopped(f.size()) + QLatin1String(to);
    };
    rename("PgUp", "PageUp");
    rename("PgDown", "PageDown");
    rename("Ins", "Insert");
    rename("Del", "Delete");
    rename("Return", "Enter");
    s.replace(QLatin1String("Meta+"), QLatin1String("Super+"));
    return s;
}

QVariantMap Shortcuts::labels() const
{
    QVariantMap m;
    for (const Action &a : m_actions)
        m.insert(a.id, a.keys.isEmpty() ? QString() : label(a.keys.first()));
    return m;
}

QVariantList Shortcuts::groups() const
{
    QVariantList groups;
    QVariantList actions;
    for (qsizetype i = 0; i < m_actions.size(); ++i) {
        const Action &a = m_actions[i];
        QVariantList keys;
        for (const QString &k : a.keys)
            keys << QVariantMap{{QStringLiteral("keys"), k}, {QStringLiteral("label"), label(k)}};
        actions << QVariantMap{{QStringLiteral("id"), a.id},
                               {QStringLiteral("name"), a.name},
                               {QStringLiteral("keys"), keys},
                               {QStringLiteral("changed"), a.keys != a.defaults}};
        if (i + 1 == m_actions.size() || m_actions[i + 1].group != a.group) {
            groups << QVariantMap{{QStringLiteral("title"), a.group}, {QStringLiteral("actions"), actions}};
            actions.clear();
        }
    }
    return groups;
}

QString Shortcuts::name(const QString &id) const
{
    const Action *a = find(id);
    return a ? a->name : QString();
}

QString Shortcuts::ownerOf(const QString &keys) const
{
    const auto it = m_byKey.constFind(parse(keys));
    return it == m_byKey.cend() ? QString() : m_actions[*it].id;
}

QString Shortcuts::problemWith(const QString &keys) const
{
    const int c = parse(keys);
    const int key = c & ~kModifiers;
    if (!c)
        return QStringLiteral("That key can't be used");
    if (c & (int(Qt::ControlModifier) | int(Qt::AltModifier) | int(Qt::MetaModifier)))
        return {};
    if (key >= Qt::Key_F1 && key <= Qt::Key_F35)
        return {};
    // Shift with a key that types nothing is free; Enter, Tab and such are needed for typing
    if ((c & int(Qt::ShiftModifier)) && key >= Qt::Key_Insert && key <= Qt::Key_PageDown)
        return {};
    if (key >= 0x1000000 && key > Qt::Key_ScrollLock && key != Qt::Key_Menu)
        return {}; // media keys and such
    return QStringLiteral("Add Ctrl, Alt or Super, or you couldn't type it any more");
}

QString Shortcuts::warningAbout(const QString &keys) const
{
    const int c = parse(keys);
    const int mods = c & kModifiers, key = c & ~kModifiers;
    if ((mods == int(Qt::ControlModifier) && key >= Qt::Key_A && key <= Qt::Key_Z)
        || (mods == int(Qt::AltModifier) && isLetter(key))
        || (mods == 0 && key >= Qt::Key_F1 && key <= Qt::Key_F12))
        return QStringLiteral("Programs in the terminal won't get %1 any more").arg(label(keys));
    return {};
}

void Shortcuts::assign(const QString &id, const QString &keys, const QString &replacing)
{
    Action *a = find(id);
    const int c = parse(keys);
    if (!a || !c || !problemWith(keys).isEmpty())
        return;
    const QString k = text(c);
    for (Action &other : m_actions)
        if (other.id != id && other.keys.removeAll(k))
            store(other);
    const qsizetype at = a->keys.indexOf(replacing);
    const bool had = a->keys.contains(k);
    if (at >= 0 && a->keys[at] != k) {
        if (had)
            a->keys.removeAt(at);
        else
            a->keys[at] = k;
    } else if (!had) {
        a->keys << k;
    }
    store(*a);
    index();
    emit changed();
}

void Shortcuts::remove(const QString &id, const QString &keys)
{
    Action *a = find(id);
    if (!a || !a->keys.removeAll(keys))
        return;
    store(*a);
    index();
    emit changed();
}

void Shortcuts::reset(const QString &id)
{
    Action *a = find(id);
    if (!a)
        return;
    a->keys = a->defaults;
    // A default that another action was given meanwhile comes back here
    for (Action &other : m_actions)
        for (const QString &k : a->defaults)
            if (other.id != id && other.keys.removeAll(k))
                store(other);
    store(*a);
    index();
    emit changed();
}

void Shortcuts::resetAll()
{
    for (Action &a : m_actions) {
        a.keys = a.defaults;
        store(a);
    }
    index();
    emit changed();
}

void Shortcuts::attach(QObject *window)
{
    window->installEventFilter(this);
}

bool Shortcuts::eventFilter(QObject *object, QEvent *event)
{
    if (event->type() == QEvent::KeyPress || (m_recording && event->type() == QEvent::KeyRelease)) {
        const auto *e = static_cast<QKeyEvent *>(event);
        if (m_recording) {
            const int c = event->type() == QEvent::KeyPress ? combined(e) : 0;
            if (c) {
                if (!e->isAutoRepeat())
                    emit recorded(text(c), label(text(c)));
                return true;
            }
            if (!isModifier(e->key()))
                return true;
            // Only modifiers so far: which ones are down, counting the one in this event
            int mods = int(e->modifiers()) & kModifiers;
            const int own = e->key() == Qt::Key_Shift ? int(Qt::ShiftModifier)
                          : e->key() == Qt::Key_Control ? int(Qt::ControlModifier)
                          : e->key() == Qt::Key_Alt ? int(Qt::AltModifier)
                          : e->key() == Qt::Key_Meta || e->key() == Qt::Key_Super_L || e->key() == Qt::Key_Super_R
                              ? int(Qt::MetaModifier) : 0;
            mods = event->type() == QEvent::KeyPress ? mods | own : mods & ~own;
            QString held;
            if (mods & int(Qt::MetaModifier)) held += QLatin1String("Super+");
            if (mods & int(Qt::ControlModifier)) held += QLatin1String("Ctrl+");
            if (mods & int(Qt::AltModifier)) held += QLatin1String("Alt+");
            if (mods & int(Qt::ShiftModifier)) held += QLatin1String("Shift+");
            emit modifiersHeld(held, event->type() == QEvent::KeyPress);
            return true;
        }
        const QString id = match(e, Window);
        if (!id.isEmpty()) {
            emit activated(object, id);
            return true;
        }
    }
    return QObject::eventFilter(object, event);
}
