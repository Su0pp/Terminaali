// What programs can ask the terminal for beyond drawing: the kitty keyboard protocol, the
// clipboard (OSC 52), colours (OSC 4, 10, 11, 12) and terminfo entries (XTGETTCAP).

#include "keyencoder.h"
#include "ptyprocess.h"
#include "terminalview.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QKeyEvent>

#include <cctype>

namespace {
constexpr qsizetype kMaxClipboard = 8 * 1024 * 1024;
constexpr size_t kMaxKeyModes = 16;

// Hardware key numbers (as X11 and Wayland's keymaps count them) on a US keyboard
uint32_t usCharacter(quint32 scan)
{
    static const char digits[] = "1234567890-=", top[] = "qwertyuiop[]", home[] = "asdfghjkl;'`", bottom[] = "zxcvbnm,./";
    if (scan >= 10 && scan <= 21) return uint32_t(digits[scan - 10]);
    if (scan >= 24 && scan <= 35) return uint32_t(top[scan - 24]);
    if (scan >= 38 && scan <= 49) return uint32_t(home[scan - 38]);
    if (scan == 51) return '\\';
    if (scan >= 52 && scan <= 61) return uint32_t(bottom[scan - 52]);
    return 0;
}

uint32_t specialKey(const QKeyEvent *e)
{
    using namespace keys;
    const int k = e->key();
    if (e->modifiers() & Qt::KeypadModifier) {
        if (k >= Qt::Key_0 && k <= Qt::Key_9)
            return Kp0 + uint32_t(k - Qt::Key_0);
        switch (k) {
        case Qt::Key_Period:
        case Qt::Key_Comma: return KpDecimal;
        case Qt::Key_Slash: return KpDivide;
        case Qt::Key_Asterisk: return KpMultiply;
        case Qt::Key_Minus: return KpSubtract;
        case Qt::Key_Plus: return KpAdd;
        case Qt::Key_Enter: return KpEnter;
        case Qt::Key_Equal: return KpEqual;
        case Qt::Key_Left: return KpLeft;
        case Qt::Key_Right: return KpRight;
        case Qt::Key_Up: return KpUp;
        case Qt::Key_Down: return KpDown;
        case Qt::Key_PageUp: return KpPageUp;
        case Qt::Key_PageDown: return KpPageDown;
        case Qt::Key_Home: return KpHome;
        case Qt::Key_End: return KpEnd;
        case Qt::Key_Insert: return KpInsert;
        case Qt::Key_Delete: return KpDelete;
        case Qt::Key_Clear: return KpBegin;
        default: break;
        }
    }
    if (k >= Qt::Key_F1 && k <= Qt::Key_F35)
        return F1 + uint32_t(k - Qt::Key_F1);
    const quint32 scan = e->nativeScanCode();
    switch (k) {
    case Qt::Key_Escape: return Escape;
    case Qt::Key_Return:
    case Qt::Key_Enter: return Enter;
    case Qt::Key_Tab:
    case Qt::Key_Backtab: return Tab;
    case Qt::Key_Backspace: return Backspace;
    case Qt::Key_Insert: return Insert;
    case Qt::Key_Delete: return Delete;
    case Qt::Key_Left: return Left;
    case Qt::Key_Right: return Right;
    case Qt::Key_Up: return Up;
    case Qt::Key_Down: return Down;
    case Qt::Key_PageUp: return PageUp;
    case Qt::Key_PageDown: return PageDown;
    case Qt::Key_Home: return Home;
    case Qt::Key_End: return End;
    case Qt::Key_CapsLock: return CapsLockKey;
    case Qt::Key_ScrollLock: return ScrollLockKey;
    case Qt::Key_NumLock: return NumLockKey;
    case Qt::Key_Print: return PrintScreen;
    case Qt::Key_Pause: return Pause;
    case Qt::Key_Menu: return Menu;
    case Qt::Key_Shift: return scan == 62 ? RightShift : LeftShift;
    case Qt::Key_Control: return scan == 105 ? RightCtrl : LeftCtrl;
    case Qt::Key_Alt: return scan == 108 ? RightAlt : LeftAlt;
    case Qt::Key_Super_L: return LeftSuper;
    case Qt::Key_Super_R: return RightSuper;
    case Qt::Key_Meta: return scan == 134 ? RightSuper : LeftSuper;
    case Qt::Key_AltGr: return IsoLevel3;
    default: return 0;
    }
}

// "#rrggbb", "rgb:rrrr/gggg/bbbb" (one to four digits each) or a name
QColor parseColor(const QByteArray &spec)
{
    if (!spec.startsWith("rgb:"))
        return QColor(QString::fromLatin1(spec));
    const QList<QByteArray> parts = spec.mid(4).split('/');
    if (parts.size() != 3)
        return {};
    float c[3];
    for (int i = 0; i < 3; ++i) {
        bool ok = false;
        const int digits = int(parts[i].size());
        const int v = parts[i].toInt(&ok, 16);
        if (!ok || digits < 1 || digits > 4)
            return {};
        c[i] = float(v) / float((1 << (4 * digits)) - 1);
    }
    return QColor::fromRgbF(c[0], c[1], c[2]);
}

QByteArray colorReply(const QColor &c)
{
    auto part = [](int v) { return QByteArray::number(v * 257, 16).rightJustified(4, '0'); };
    return "rgb:" + part(c.red()) + '/' + part(c.green()) + '/' + part(c.blue());
}
} // namespace

// ---------------------------------------------------------------- keyboard protocol

// CSI < … and CSI = … , which libvterm drops without telling anyone. Returns how much of s
// it was, 0 if the end hasn't arrived yet.
size_t TerminalView::interceptCsi(const char *s, size_t n)
{
    size_t end = 3;
    while (end < n && uchar(s[end]) >= 0x20 && uchar(s[end]) < 0x40)
        ++end;
    if (end == n)
        return n > 64 ? n : 0; // nothing this long is real
    if (uchar(s[end]) < 0x20)
        return end; // broken off by a control character, which still counts
    if (s[end] == 'u') {
        const QList<QByteArray> args = QByteArray(s + 3, qsizetype(end - 3)).split(';');
        const char leader = s[2];
        bool ok = false;
        const int first = args.value(0).toInt(&ok);
        keyModeCommand(leader, ok ? first : leader == '<' ? 1 : 0, args.value(1).toInt());
    }
    return end + 1;
}

void TerminalView::keyModeCommand(char leader, int first, int second)
{
    std::vector<int> &modes = m_keyModes[m_altScreen];
    if (leader == '>') { // push
        if (modes.size() >= kMaxKeyModes)
            modes.erase(modes.begin());
        modes.push_back(first & keys::kAllFlags);
    } else if (leader == '<') { // pop
        modes.resize(modes.size() - qMin(modes.size(), size_t(qMax(1, first))));
    } else if (leader == '=') { // change the one in effect
        if (modes.empty())
            modes.push_back(0);
        int &now = modes.back();
        first &= keys::kAllFlags;
        now = second == 2 ? now | first : second == 3 ? now & ~first : first;
    }
}

bool TerminalView::sendKittyKey(QKeyEvent *e, bool release)
{
    const quint32 scan = e->nativeScanCode();
    if (release && !m_keysDown.remove(scan))
        return false; // its press went to a shortcut, or to another program

    // Lock states only come as raw keymap bits: Lock is 2, Num Lock is Mod2 (16) and AltGr is
    // Mod5 (128) on every usual keymap
    const quint32 raw = e->nativeModifiers();
    const Qt::KeyboardModifiers qt = e->modifiers();

    keys::Event ev;
    ev.action = release ? keys::Release : e->isAutoRepeat() ? keys::Repeat : keys::Press;
    if (qt & Qt::ShiftModifier) ev.mods |= keys::Shift;
    if (qt & Qt::AltModifier) ev.mods |= keys::Alt;
    if (qt & Qt::ControlModifier) ev.mods |= keys::Ctrl;
    if (qt & Qt::MetaModifier) ev.mods |= keys::Super;

    ev.key = specialKey(e);
    if (keys::isModifierKey(ev.key)) {
        // The modifier's own bit is on while it's pressed and off once released, whichever
        // way Qt counts it
        const int own = ev.key == keys::LeftShift || ev.key == keys::RightShift ? keys::Shift
                      : ev.key == keys::LeftCtrl || ev.key == keys::RightCtrl ? keys::Ctrl
                      : ev.key == keys::LeftAlt || ev.key == keys::RightAlt ? keys::Alt
                      : ev.key == keys::LeftSuper || ev.key == keys::RightSuper ? keys::Super : 0;
        ev.mods = release ? ev.mods & ~own : ev.mods | own;
    } else if (!ev.key && e->key() >= 0x20 && e->key() <= 0x10ffff) {
        // Qt gives the character with Shift applied; the protocol wants the key without it.
        // Letters are easy. For the rest, remember what each key gave without Shift.
        static QHash<quint32, uint32_t> plain;
        const uint32_t ch = QChar::toLower(uint32_t(e->key()));
        const bool shift = qt & Qt::ShiftModifier, altGr = raw & 128;
        ev.key = ch;
        if (!shift && !altGr && scan) {
            plain.insert(scan, ch);
        } else if (shift && QChar::toUpper(ch) != ch) {
            ev.shifted = QChar::toUpper(ch);
        } else if (shift && !altGr) {
            uint32_t without = plain.value(scan);
            if (!without && scan >= 10 && scan <= 19 && !(ch >= '0' && ch <= '9'))
                without = usCharacter(scan); // the digits are the same nearly everywhere
            if (without && without != ch) {
                ev.key = without;
                ev.shifted = ch;
            }
        }
        const uint32_t us = usCharacter(scan);
        if (us && us != ev.key)
            ev.base = us;
    }
    if (!(ev.mods & (keys::Alt | keys::Ctrl | keys::Super)))
        ev.text = e->text();
    if (raw & 2) ev.mods |= keys::CapsLock;
    if (raw & 16) ev.mods |= keys::NumLock;

    const QByteArray bytes = keys::encode(ev, keyFlags());
    if (bytes.isEmpty())
        return false;
    if (!release) {
        m_keysDown.insert(scan);
        if (!keys::isModifierKey(ev.key)) {
            snapToBottom();
            clearSelection();
        }
        restartBlink();
    }
    m_pty->write(bytes.constData(), size_t(bytes.size()));
    return true;
}

void TerminalView::keyReleaseEvent(QKeyEvent *e)
{
    if (e->isAutoRepeat()) { // the key is still down
        e->accept();
        return;
    }
    if (e->key() == Qt::Key_Control)
        m_ctrlHeld = false;
    if (e->key() == Qt::Key_Control && m_hovered)
        updateLink(m_lastMouse);
    if ((keyFlags() & keys::ReportEvents) && sendKittyKey(e, true)) {
        e->accept();
        return;
    }
    m_keysDown.remove(e->nativeScanCode());
    QQuickPaintedItem::keyReleaseEvent(e);
}

// ---------------------------------------------------------------- clipboard

int TerminalView::cbSetClipboard(VTermSelectionMask mask, VTermStringFragment frag, void *user)
{
    auto *self = static_cast<TerminalView *>(user);
    if (!self->m_clipboardWrite)
        return 1;
    if (frag.initial)
        self->m_clipboardIn.clear();
    if (self->m_clipboardIn.size() + qsizetype(frag.len) <= kMaxClipboard)
        self->m_clipboardIn.append(frag.str, qsizetype(frag.len));
    if (frag.final) {
        const QString text = QString::fromUtf8(std::exchange(self->m_clipboardIn, QByteArray()));
        QClipboard *clip = QGuiApplication::clipboard();
        if ((mask & VTERM_SELECTION_PRIMARY) && clip->supportsSelection())
            clip->setText(text, QClipboard::Selection);
        if (mask & ~VTERM_SELECTION_PRIMARY)
            clip->setText(text, QClipboard::Clipboard);
    }
    return 1;
}

int TerminalView::cbQueryClipboard(VTermSelectionMask mask, void *user)
{
    auto *self = static_cast<TerminalView *>(user);
    if (!self->m_pty)
        return 1;
    // Not allowed: answer with nothing, so the program doesn't sit waiting
    QByteArray text;
    const bool primary = mask == VTERM_SELECTION_PRIMARY;
    if (self->m_clipboardRead)
        text = QGuiApplication::clipboard()->text(primary ? QClipboard::Selection : QClipboard::Clipboard).toUtf8();
    const QByteArray reply = QByteArray("\x1b]52;") + (primary ? 'p' : 'c') + ';' + text.toBase64() + "\x1b\\";
    self->m_pty->write(reply.constData(), size_t(reply.size()));
    return 1;
}

// ---------------------------------------------------------------- colours

QColor TerminalView::currentColor(int which) const
{
    const auto set = m_programColors.constFind(which);
    if (set != m_programColors.cend())
        return *set;
    if (which == 256) return m_fg;
    if (which == 257) return m_bg;
    if (which == 258) return m_cursorColor;
    if (which >= 0 && which < m_ansi.size()) return m_ansi[which];
    if (which >= 0 && which < 256) {
        VTermColor c;
        vterm_state_get_palette_color(m_state, which, &c);
        return toQColor(c);
    }
    return {};
}

void TerminalView::colorCommand(int command, const QByteArray &data)
{
    bool changed = false;
    // One colour: '?' asks for it, anything else sets it
    auto one = [&](int which, const QByteArray &spec, const QByteArray &name) {
        if (spec == "?") {
            const QColor c = which == 259 ? m_selColor : currentColor(which);
            if (c.isValid() && m_pty) {
                const QByteArray reply = "\x1b]" + name + ';' + colorReply(c) + "\x1b\\";
                m_pty->write(reply.constData(), size_t(reply.size()));
            }
            return;
        }
        // libvterm only lets the first sixteen palette colours change
        if (which >= 259 || (which >= 16 && which < 256))
            return;
        const QColor c = parseColor(spec);
        if (c.isValid()) {
            m_programColors.insert(which, c);
            changed = true;
        }
    };
    const QList<QByteArray> parts = data.split(';');
    if (command == 4) { // number;colour, any number of times
        for (qsizetype i = 0; i + 1 < parts.size(); i += 2) {
            bool ok = false;
            const int n = parts[i].toInt(&ok);
            if (ok && n >= 0 && n < 256)
                one(n, parts[i + 1], "4;" + QByteArray::number(n));
        }
    } else if (command >= 10 && command <= 19) { // each further colour is for the next number
        for (qsizetype i = 0; i < parts.size() && command + i <= 19; ++i) {
            const int n = command + int(i);
            if (n <= 12)
                one(256 + n - 10, parts[i], QByteArray::number(n));
            else if (n == 17)
                one(259, parts[i], "17"); // selection
        }
    } else if (command == 104) { // back to the theme's
        if (data.isEmpty()) {
            for (int n = 0; n < 16; ++n)
                changed |= m_programColors.remove(n);
        }
        for (const QByteArray &p : parts) {
            bool ok = false;
            const int n = p.toInt(&ok);
            if (ok && n < 256)
                changed |= m_programColors.remove(n);
        }
    } else if (command >= 110 && command <= 112) {
        changed = m_programColors.remove(256 + command - 110);
    }
    if (changed) {
        applyColors();
        emit colorsChanged();
    }
}

// ---------------------------------------------------------------- terminfo

void TerminalView::termcapReply(const QByteArray &names)
{
    static const QHash<QByteArray, QByteArray> known = {
        {"TN", "xterm-256color"},
        {"Co", "256"},
        {"colors", "256"},
        {"RGB", "8/8/8"},
        {"Tc", ""},
        {"Ms", "\x1b]52;%p1%s;%p2%s\x1b\\"},
    };
    for (const QByteArray &hex : names.split(';')) {
        if (hex.isEmpty() || !m_pty)
            continue;
        for (char c : hex)
            if (!std::isxdigit(uchar(c)))
                return;
        const QByteArray name = QByteArray::fromHex(hex);
        const auto it = known.constFind(name);
        QByteArray reply;
        if (it == known.cend() || (name == "Ms" && !m_clipboardWrite))
            reply = "\x1bP0+r" + hex + "\x1b\\";
        else
            reply = "\x1bP1+r" + hex + (it->isEmpty() ? QByteArray() : '=' + it->toHex().toUpper()) + "\x1b\\";
        m_pty->write(reply.constData(), size_t(reply.size()));
    }
}
