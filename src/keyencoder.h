#pragma once

// The kitty keyboard protocol (https://sw.kovidgoyal.net/kitty/keyboard-protocol/): what to
// send for a key once a program has asked for more than the old codes, which can't tell
// Ctrl+I from Tab or Esc from the start of a sequence. Follows kitty's key_encoding.c.

#include <QByteArray>
#include <QString>

#include <cstdint>

namespace keys {

// What a program can ask for (CSI = flags u, CSI > flags u)
enum Flag { Disambiguate = 1, ReportEvents = 2, ReportAlternates = 4, ReportAll = 8, ReportText = 16 };
constexpr int kAllFlags = 31;

enum Mod { Shift = 1, Alt = 2, Ctrl = 4, Super = 8, CapsLock = 64, NumLock = 128 };
enum Action { Press = 1, Repeat = 2, Release = 3 };

// Keys that aren't characters, by the protocol's own numbers
enum Special : uint32_t {
    // These five are ours: the protocol writes them with their old numbers
    kFirst = 57344,
    Escape = 57344, Enter, Tab, Backspace, Insert, Delete, Left, Right, Up, Down, PageUp, PageDown, Home, End,
    CapsLockKey = 57358, ScrollLockKey, NumLockKey, PrintScreen, Pause, Menu,
    F1 = 57364, // to F35
    F35 = 57398,
    Kp0 = 57399, // to Kp9
    KpDecimal = 57409, KpDivide, KpMultiply, KpSubtract, KpAdd, KpEnter, KpEqual, KpSeparator,
    KpLeft, KpRight, KpUp, KpDown, KpPageUp, KpPageDown, KpHome, KpEnd, KpInsert, KpDelete, KpBegin,
    MediaPlay = 57428, MediaPause, MediaPlayPause, MediaReverse, MediaStop, MediaFastForward, MediaRewind,
    MediaNext, MediaPrevious, MediaRecord, VolumeDown, VolumeUp, VolumeMute,
    LeftShift = 57441, LeftCtrl, LeftAlt, LeftSuper, LeftHyper, LeftMeta,
    RightShift, RightCtrl, RightAlt, RightSuper, RightHyper, RightMeta, IsoLevel3, IsoLevel5,
    kLast = IsoLevel5,
};
inline bool isModifierKey(uint32_t key)
{
    return key == CapsLockKey || key == ScrollLockKey || key == NumLockKey || (key >= LeftShift && key <= IsoLevel5);
}

struct Event
{
    uint32_t key = 0;     // the character without Shift, or a Special
    uint32_t shifted = 0; // the character with Shift, if known
    uint32_t base = 0;    // the character on a US keyboard, if it's another one
    int mods = 0;         // Mod bits
    Action action = Press;
    QString text;         // what it types; empty if nothing
};

// The bytes to send, or nothing. For flags that include Disambiguate, ReportEvents or
// ReportAll; without any of those the old codes apply and this isn't used.
QByteArray encode(const Event &event, int flags);

} // namespace keys
