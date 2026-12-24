#include "keyencoder.h"

#include <QList>

namespace keys {

namespace {
QByteArray num(uint32_t n) { return QByteArray::number(n); }

// Old-style codes the protocol keeps for the common keys: a number and a final character
bool legacyForm(uint32_t key, uint32_t &number, char &final)
{
    auto set = [&](uint32_t n, char f) { number = n; final = f; return true; };
    switch (key) {
    case Escape: return set(27, 'u');
    case Enter: return set(13, 'u');
    case Tab: return set(9, 'u');
    case Backspace: return set(127, 'u');
    case Insert: return set(2, '~');
    case Delete: return set(3, '~');
    case Left: return set(1, 'D');
    case Right: return set(1, 'C');
    case Up: return set(1, 'A');
    case Down: return set(1, 'B');
    case PageUp: return set(5, '~');
    case PageDown: return set(6, '~');
    case Home: return set(1, 'H');
    case End: return set(1, 'F');
    case KpBegin: return set(1, 'E');
    case F1: return set(1, 'P');
    case F1 + 1: return set(1, 'Q');
    case F1 + 2: return set(13, '~');
    case F1 + 3: return set(1, 'S');
    case F1 + 4: return set(15, '~');
    case F1 + 5: return set(17, '~');
    case F1 + 6: return set(18, '~');
    case F1 + 7: return set(19, '~');
    case F1 + 8: return set(20, '~');
    case F1 + 9: return set(21, '~');
    case F1 + 10: return set(23, '~');
    case F1 + 11: return set(24, '~');
    default: return false;
    }
}

// What Ctrl makes of an ASCII key in the old codes
char controlled(char c)
{
    if (c >= 'a' && c <= 'z')
        return char(c - 'a' + 1);
    switch (c) {
    case ' ': case '2': case '@': return 0;
    case '3': case '[': return 27;
    case '4': case '\\': return 28;
    case '5': case ']': return 29;
    case '6': case '^': case '~': return 30;
    case '7': case '/': case '_': return 31;
    case '8': case '?': return 127;
    default: return c;
    }
}

// The old code for a key with Ctrl, Alt or Shift, or nothing if it never had one
bool oldCode(const Event &e, QByteArray &out)
{
    auto ascii = [](uint32_t c) { return c >= 32 && c < 127 && !(c >= 'A' && c <= 'Z'); };
    uint32_t key = e.key;
    if (!ascii(key) && ascii(e.base) && !(e.shifted && ascii(e.shifted))
        && (e.mods == Ctrl || e.mods == Alt || e.mods == (Ctrl | Alt)))
        key = e.base; // another alphabet: the key's US letter
    else if (!ascii(key) && !(e.shifted && ascii(e.shifted)))
        return false;
    int mods = e.mods;
    if ((mods & Shift) && e.shifted && e.shifted != key && (!(mods & Ctrl) || key < 'a' || key > 'z')) {
        key = e.shifted;
        mods &= ~Shift;
    }
    const char c = char(key);
    if (e.mods == Shift || mods == 0)
        out = QByteArray(1, c);
    else if (mods == Alt || (c == ' ' && mods == (Alt | Shift)))
        out = QByteArray("\x1b") + c;
    else if (mods == Ctrl || (c == ' ' && mods == (Ctrl | Shift)))
        out = QByteArray(1, controlled(c));
    else if (mods == (Ctrl | Alt))
        out = QByteArray("\x1b") + controlled(c);
    else
        return false;
    return true;
}

bool isControl(uint32_t c) { return c < 32 || c == 127; }
} // namespace

QByteArray encode(const Event &e, int flags)
{
    const bool all = flags & ReportAll;
    const bool events = flags & ReportEvents;
    if (!all && isModifierKey(e.key))
        return {};
    const QList<uint> text = e.text.toUcs4();
    const bool types = !text.isEmpty() && !isControl(text.first());
    if (!e.key && !types)
        return {};
    // Typing stays plain text unless the program wants every key as a code
    if (!all && types && e.action != Release)
        return e.text.toUtf8();
    if (!events && e.action == Release)
        return {};

    const bool special = e.key >= kFirst && e.key <= kLast;
    uint32_t key = e.key;
    if (!(flags & (Disambiguate | ReportAll)) && key >= Kp0 && key <= KpBegin) {
        // Not told apart from the main keys
        static const uint32_t plain[] = {'0', '1', '2', '3', '4', '5', '6', '7', '8', '9', '.', '/', '*', '-', '+',
                                         Enter, '=', KpSeparator, Left, Right, Up, Down, PageUp, PageDown, Home, End,
                                         Insert, Delete, KpBegin};
        key = plain[key - Kp0];
    }

    // Enter, Tab and Backspace stay as they were, so "reset" can still be typed after a
    // program that asked for codes crashed
    if (special && !all && !(e.mods & ~(CapsLock | NumLock)) && (key == Enter || key == Tab || key == Backspace)) {
        if (e.action == Release)
            return {};
        return key == Enter ? "\r" : key == Tab ? "\t" : "\x7f";
    }

    const bool old = !(flags & (Disambiguate | ReportAll));
    if (old && key == Escape && !e.mods && e.action == Press)
        return "\x1b";

    uint32_t number = key;
    char final = 'u';
    const bool character = !(key >= kFirst && key <= kLast);
    if (!character)
        legacyForm(key, number, final);
    const bool addAction = events && e.action != Press;
    const uint32_t shifted = (flags & ReportAlternates) && character && (e.mods & Shift) ? e.shifted : 0;
    const uint32_t base = (flags & ReportAlternates) && character ? e.base : 0;
    const bool addText = (flags & ReportText) && types;

    // A character with nothing to add is itself
    if (character && !all && !e.mods && !addAction && !shifted && !base && !addText) {
        const char32_t c = key;
        return QString::fromUcs4(&c, 1).toUtf8();
    }

    QByteArray s;
    if (character && old && e.mods && !addAction && !shifted && !base && !addText) {
        Event asKey = e;
        asKey.key = key;
        if (oldCode(asKey, s))
            return s;
    }

    s = "\x1b[";
    if (number != 1 || e.mods || addAction || addText)
        s += num(number);
    if (shifted || base) {
        s += ':';
        if (shifted)
            s += num(shifted);
        if (base)
            s += ':' + num(base);
    }
    if (e.mods || addAction || addText) {
        s += ';';
        if (e.mods || addAction)
            s += num(uint32_t(e.mods) + 1);
        if (addAction)
            s += ':' + num(e.action);
    }
    if (addText) {
        char before = ';';
        for (uint c : text) {
            s += before + num(c);
            before = ':';
        }
    }
    return s + final;
}

} // namespace keys
