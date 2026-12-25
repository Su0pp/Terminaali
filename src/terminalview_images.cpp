// Inline images: the kitty graphics protocol (APC G … ST) and sixel (DCS … q … ST).
//
// A picture is placed at the cursor and kept at an absolute line, the same coordinates the
// scrollback, selection and hyperlinks use, so it scrolls with the text around it. Into the
// blank cells it covers goes a hidden character of its own (graphics::kMarkerFirst…), which
// libvterm moves and erases along with everything else. After each chunk of output,
// checkImages() looks for those characters: a picture whose cells were cleared goes away
// (clear, Ctrl+L, a TUI redrawing), and one whose cells moved (scroll regions, rewrapping)
// follows them.

#include "graphics.h"
#include "ptyprocess.h"
#include "terminalview.h"

#include <QGuiApplication>
#include <QPainter>
#include <QQuickWindow>
#include <QSet>
#include <QTimer>
#include <QtMath>

#include <cctype>
#include <cmath>
#include <malloc.h>

namespace {
QByteArray num(qint64 n) { return QByteArray::number(n); }

QByteArray utf8(uint32_t cp)
{
    const char32_t c = cp;
    return QString::fromUcs4(&c, 1).toUtf8();
}

QByteArray sgrColor(const VTermColor &c, bool fg)
{
    if (fg ? VTERM_COLOR_IS_DEFAULT_FG(&c) : VTERM_COLOR_IS_DEFAULT_BG(&c))
        return {};
    if (VTERM_COLOR_IS_INDEXED(&c))
        return (fg ? ";38;5;" : ";48;5;") + num(c.indexed.idx);
    return (fg ? ";38;2;" : ";48;2;") + num(c.rgb.red) + ';' + num(c.rgb.green) + ';' + num(c.rgb.blue);
}

} // namespace

// The program's pen as SGR, to put back after writing the hidden characters with a plain one
QByteArray TerminalView::penSgr() const
{
    VTermState *state = m_state;
    QByteArray s = "\x1b[0";
    VTermValue v;
    auto flag = [&](VTermAttr attr, const char *code) {
        if (vterm_state_get_penattr(state, attr, &v) && v.boolean)
            s += code;
    };
    flag(VTERM_ATTR_BOLD, ";1");
    flag(VTERM_ATTR_ITALIC, ";3");
    flag(VTERM_ATTR_BLINK, ";5");
    flag(VTERM_ATTR_REVERSE, ";7");
    flag(VTERM_ATTR_CONCEAL, ";8");
    flag(VTERM_ATTR_STRIKE, ";9");
    if (vterm_state_get_penattr(state, VTERM_ATTR_UNDERLINE, &v)) {
        if (v.number == VTERM_UNDERLINE_SINGLE) s += ";4";
        else if (v.number == VTERM_UNDERLINE_DOUBLE) s += ";21";
        else if (v.number == VTERM_UNDERLINE_CURLY) s += ";4:3";
    }
    if (vterm_state_get_penattr(state, VTERM_ATTR_FONT, &v) && v.number > 0 && v.number < 10)
        s += ';' + num(10 + v.number);
    if (vterm_state_get_penattr(state, VTERM_ATTR_FOREGROUND, &v))
        s += sgrColor(v.color, true);
    if (vterm_state_get_penattr(state, VTERM_ATTR_BACKGROUND, &v))
        s += sgrColor(v.color, false);
    return s + 'm';
}

qreal TerminalView::deviceRatio() const
{
    if (window())
        return window()->effectiveDevicePixelRatio();
    return qApp ? qApp->devicePixelRatio() : 1.0;
}

// Output goes to libvterm a sequence at a time where pictures are concerned: a picture
// moves the cursor when it ends, and that has to happen before the text that follows it.
void TerminalView::feedInput(const char *s, size_t n)
{
    QByteArray joined;
    if (!m_heldCsi.isEmpty()) { // the last read ended inside a sequence
        joined = std::exchange(m_heldCsi, QByteArray());
        joined.append(s, qsizetype(n));
        s = joined.constData();
        n = size_t(joined.size());
    }
    // Does it end in the middle of a string (OSC, DCS, APC, PM, SOS)? The last ESC tells, or
    // the one before if that's the last byte: it may only be the start of the string's end.
    if (n > 0) {
        size_t e = uchar(s[n - 1]) == 0x1b ? n - 1 : n;
        while (e > 0 && uchar(s[e - 1]) != 0x1b)
            --e;
        if (e > 0 && e < n)
            m_inString = std::memchr("]P_^X", s[e], 5) != nullptr;
        if (m_inString && std::memchr(s + e, 0x07, n - e))
            m_inString = false;
    }
    auto write = [this](const char *p, size_t len) {
        if (len)
            vterm_input_write(m_vt, p, len);
        if (!m_afterSequence.isEmpty()) {
            const QByteArray after = std::exchange(m_afterSequence, QByteArray());
            vterm_input_write(m_vt, after.constData(), size_t(after.size()));
        }
    };
    size_t from = 0; // written up to here
    size_t at = 0;
    while (at < n) {
        const auto *hit = static_cast<const char *>(std::memchr(s + at, 0x1b, n - at));
        if (!hit)
            break;
        const size_t esc = size_t(hit - s);
        if (esc + 1 == n || (s[esc + 1] == '[' && esc + 2 == n)) {
            // Not enough yet to tell what it is
            write(s + from, esc - from);
            m_heldCsi = QByteArray(s + esc, qsizetype(n - esc));
            return;
        }
        const char next = s[esc + 1];
        if (next == '\\') { // the end of a string, maybe a picture
            write(s + from, esc + 2 - from);
            from = at = esc + 2;
        } else if (next == 'c') { // reset
            write(s + from, esc + 2 - from);
            from = at = esc + 2;
            m_keyModes[0].clear();
            m_keyModes[1].clear();
            if (!m_programColors.isEmpty()) {
                m_programColors.clear();
                applyColors();
                emit colorsChanged();
            }
        } else if (next == '[' && (s[esc + 2] == '<' || s[esc + 2] == '=')) {
            write(s + from, esc - from);
            const size_t used = interceptCsi(s + esc, n - esc);
            if (!used) {
                m_heldCsi = QByteArray(s + esc, qsizetype(n - esc));
                return;
            }
            from = at = esc + used;
        } else if (next == '[' && s[esc + 2] == '?') { // private modes: is it the other screen?
            size_t end = esc + 3;
            while (end < n && uchar(s[end]) >= 0x20 && uchar(s[end]) < 0x40)
                ++end;
            if (end == n)
                break; // held back below
            const char final = s[end];
            const QList<QByteArray> modes = QByteArray(s + esc + 3, qsizetype(end - esc - 3)).split(';');
            if ((final == 'h' || final == 'l') && (modes.contains("1049") || modes.contains("1047"))) {
                write(s + from, esc - from);
                if (final == 'h')
                    enteringAltScreen();
                write(s + esc, end + 1 - esc);
                if (final == 'l')
                    leftAltScreen();
                from = end + 1;
            }
            at = end + 1;
        } else {
            at = esc + 1;
        }
    }
    // The end may be the start of a sequence. Keep it for next time, so that nothing of ours
    // can come in between.
    size_t last = n;
    while (last > from && uchar(s[last - 1]) != 0x1b && n - last < 64)
        --last;
    if (last > from && uchar(s[last - 1]) == 0x1b && last < n && s[last] == '[') {
        size_t end = last + 1;
        while (end < n && uchar(s[end]) >= 0x20 && uchar(s[end]) < 0x40)
            ++end;
        if (end == n) {
            m_heldCsi = QByteArray(s + last - 1, qsizetype(n - last + 1));
            n = last - 1;
        }
    }
    // Same for a character that's only partly here
    for (size_t back = 1; back <= 3 && n >= from + back; ++back) {
        const uchar c = uchar(s[n - back]);
        if ((c & 0xc0) == 0x80)
            continue; // one of its later bytes
        const size_t length = c >= 0xf0 ? 4 : c >= 0xe0 ? 3 : c >= 0xc0 ? 2 : 1;
        if (length > back && m_heldCsi.isEmpty()) {
            m_heldCsi = QByteArray(s + n - back, qsizetype(back));
            n -= back;
        }
        break;
    }
    write(s + from, n - from);
}

// ---------------------------------------------------------------- escape sequences

int TerminalView::cbApc(VTermStringFragment frag, void *user)
{
    auto *self = static_cast<TerminalView *>(user);
    if (frag.initial) {
        self->m_apcBuf.clear();
        self->m_apcTooBig = false;
    }
    // Base64 is 4/3 of the data, plus the keys
    if (self->m_apcBuf.size() + qsizetype(frag.len) > graphics::kMaxImageBytes / 3 * 4 + 4096)
        self->m_apcTooBig = true;
    else if (!self->m_apcTooBig)
        self->m_apcBuf.append(frag.str, qsizetype(frag.len));
    if (frag.final) {
        const QByteArray apc = std::exchange(self->m_apcBuf, QByteArray());
        if (self->m_imagesEnabled && !self->m_apcTooBig && apc.startsWith('G'))
            self->handleKitty(apc);
    }
    return 1;
}

int TerminalView::cbDcs(const char *command, size_t commandlen, VTermStringFragment frag, void *user)
{
    auto *self = static_cast<TerminalView *>(user);
    // Sixel: DCS P1;P2;P3 q <data> ST
    const QByteArray cmd(command, qsizetype(commandlen));
    if (cmd == "+q") { // XTGETTCAP: DCS + q names ST
        if (frag.initial)
            self->m_termcapBuf.clear();
        if (self->m_termcapBuf.size() < 4096)
            self->m_termcapBuf.append(frag.str, qsizetype(frag.len));
        if (frag.final)
            self->termcapReply(std::exchange(self->m_termcapBuf, QByteArray()));
        return 1;
    }
    if (!cmd.endsWith('q'))
        return 0;
    for (qsizetype i = 0; i + 1 < cmd.size(); ++i)
        if (!std::isdigit(uchar(cmd[i])) && cmd[i] != ';')
            return 0;
    if (!self->m_imagesEnabled)
        return 1;
    if (frag.initial || !self->m_sixel)
        self->m_sixel = std::make_unique<graphics::SixelDecoder>(cmd.chopped(1));
    self->m_sixel->feed(frag.str, frag.len);
    if (frag.final) {
        const QImage pixels = self->m_sixel->finish();
        self->m_sixel.reset();
        if (pixels.isNull())
            return 1;
        const qreal ratio = self->deviceRatio();
        Image img;
        img.pixels = pixels;
        img.wCells = pixels.width() / (self->m_cellW * ratio);
        img.hCells = pixels.height() / (self->m_cellH * ratio);
        img.cols = qMax(1, int(std::ceil(img.wCells - 1e-6)));
        img.rows = qMax(1, int(std::ceil(img.hCells - 1e-6)));
        img.z = -1; // text written over a sixel picture shows on top of it
        self->placeImage(img, 2);
    }
    return 1;
}

int TerminalView::cbCsi(const char *leader, const long args[], int argc, const char *intermed, char command,
                        void *user)
{
    auto *self = static_cast<TerminalView *>(user);
    if (!self->m_pty || (intermed && *intermed))
        return 0;
    const qreal ratio = self->deviceRatio();
    const int cw = qRound(self->m_cellW * ratio), ch = qRound(self->m_cellH * ratio);
    auto arg = [&](int i, long fallback) { return i < argc ? CSI_ARG_OR(args[i], fallback) : fallback; };
    QByteArray reply;
    if (command == 't' && !(leader && *leader)) {
        // Window ops that ask for sizes: programs use them to size their pictures
        switch (arg(0, 0)) {
        case 14: reply = "\x1b[4;" + num(self->m_rows * ch) + ';' + num(self->m_cols * cw) + 't'; break;
        case 16: reply = "\x1b[6;" + num(ch) + ';' + num(cw) + 't'; break;
        case 18: reply = "\x1b[8;" + num(self->m_rows) + ';' + num(self->m_cols) + 't'; break;
        default: return 0;
        }
    } else if (command == 'u' && leader && *leader) { // kitty keyboard protocol
        if (leader[0] == '?')
            reply = "\x1b[?" + num(self->keyFlags()) + 'u';
        else
            self->keyModeCommand(leader[0], int(arg(0, 0)), 0);
        if (reply.isEmpty())
            return 1;
    } else if (command == 'S' && leader && leader[0] == '?' && self->m_imagesEnabled) {
        // XTSMGRAPHICS: how many sixel colours, how big a sixel picture
        const long item = arg(0, 0);
        if (item == 1)
            reply = "\x1b[?1;0;1024S";
        else if (item == 2)
            reply = "\x1b[?2;0;" + num(qMin(graphics::kMaxImageSide, self->m_cols * cw)) + ';'
                    + num(qMin(graphics::kMaxImageSide, self->m_rows * ch)) + 'S';
        else
            reply = "\x1b[?" + num(item) + ";1;0S"; // not something we have
    } else {
        return 0;
    }
    self->m_pty->write(reply.constData(), size_t(reply.size()));
    return 1;
}

// ---------------------------------------------------------------- kitty graphics protocol

void TerminalView::handleKitty(const QByteArray &apc)
{
    const graphics::KittyCommand cmd = graphics::KittyCommand::parse(apc);
    if (m_uploading) {
        // The later chunks of a transfer carry only m=, and maybe q= and a= again (kitty's
        // own kitten icat repeats those); anything else means the program gave up on it
        // and started something new
        bool chunk = true;
        for (auto it = cmd.keys.cbegin(); it != cmd.keys.cend(); ++it)
            if (it.key() != 'm' && it.key() != 'q' && it.key() != 'a')
                chunk = false;
        if (chunk) {
            m_uploadData += QByteArray::fromBase64(cmd.payload);
            graphics::KittyCommand first;
            first.keys = m_uploadKeys;
            if (m_uploadData.size() > graphics::kMaxImageBytes) {
                m_uploading = false;
                m_uploadData = QByteArray();
                kittyReply(first, quint32(first.num('i')), "EFBIG:Too large");
                return;
            }
            if (cmd.num('m') == 1)
                return;
            m_uploading = false;
            kittyCommand(first, std::exchange(m_uploadData, QByteArray()));
            return;
        }
        m_uploading = false;
        m_uploadData = QByteArray();
    }
    const QByteArray data = QByteArray::fromBase64(cmd.payload);
    if (cmd.num('m') == 1) {
        m_uploading = true;
        m_uploadKeys = cmd.keys;
        m_uploadData = data;
        return;
    }
    kittyCommand(cmd, data);
}

void TerminalView::kittyCommand(const graphics::KittyCommand &cmd, const QByteArray &data)
{
    const char action = cmd.ch('a', 't');
    if (action == 'd') {
        kittyDelete(cmd);
        return;
    }
    if (action == 'p') {
        quint32 id = quint32(cmd.num('i'));
        if (!id && cmd.num('I')) {
            // By number: the newest image the program gave that number
            qint64 newest = -1;
            for (const auto &[key, k] : m_kittyImages)
                if (k.number == quint32(cmd.num('I')) && k.serial > newest) {
                    newest = k.serial;
                    id = key;
                }
        }
        if (!m_kittyImages.count(id)) {
            kittyReply(cmd, id, "ENOENT:No such image");
            return;
        }
        kittyPut(cmd, id);
        return;
    }
    if (action != 't' && action != 'T' && action != 'q') {
        kittyReply(cmd, quint32(cmd.num('i')), "EINVAL:Animation is not supported"); // a=f, a=a, a=c
        return;
    }

    QByteArray error;
    const QImage pixels = graphics::kittyImage(cmd, data, error);
    quint32 id = quint32(cmd.num('i'));
    if (pixels.isNull()) {
        kittyReply(cmd, id, error);
        return;
    }
    if (action == 'q') { // "would this work?": yes, without keeping it
        kittyReply(cmd, id, "OK");
        return;
    }
    if (action == 't' && !id && !cmd.num('I'))
        return; // stored without a name, it could never be shown
    if (!id) {
        do
            id = m_nextImageId++;
        while (!id || m_kittyImages.count(id));
    }
    KittyImage &k = m_kittyImages[id];
    k.pixels = pixels;
    k.number = quint32(cmd.num('I'));
    k.serial = ++m_imageSerial;
    for (VirtualPlacement &v : m_virtual)
        if (v.imageId == id)
            v.scaled = QImage();
    if (action == 'T') {
        kittyPut(cmd, id);
        // Without i= or I= the program can never refer to it again: keep only what's shown
        if (!cmd.num('i') && !cmd.num('I'))
            m_kittyImages.erase(id);
    } else {
        kittyReply(cmd, id, "OK");
    }
    trimImageMemory(id);
    requestPaint();
}

void TerminalView::kittyPut(const graphics::KittyCommand &cmd, quint32 id)
{
    const auto found = m_kittyImages.find(id);
    if (found == m_kittyImages.end()) {
        kittyReply(cmd, id, "ENOENT:No such image");
        return;
    }
    const QImage &src = found->second.pixels;
    QRect part(int(cmd.num('x')), int(cmd.num('y')), int(cmd.num('w')), int(cmd.num('h')));
    if (part.width() <= 0) part.setWidth(src.width() - part.x());
    if (part.height() <= 0) part.setHeight(src.height() - part.y());
    part &= src.rect();
    if (part.isEmpty()) {
        kittyReply(cmd, id, "EINVAL:Empty part of the image");
        return;
    }
    const quint32 placement = quint32(cmd.num('p'));
    const qreal ratio = deviceRatio();
    const qreal cw = m_cellW * ratio, ch = m_cellH * ratio;
    const int cols = int(qBound(qint64(0), cmd.num('c'), qint64(1000))), rows = int(qBound(qint64(0), cmd.num('r'), qint64(1000)));

    if (cmd.num('U') == 1) {
        // A virtual placement: the program writes U+10EEEE placeholders where it should show
        VirtualPlacement v;
        v.imageId = id;
        v.placementId = placement;
        v.cols = cols > 0 ? cols : qMax(1, int(std::ceil(part.width() / cw)));
        v.rows = rows > 0 ? rows : qMax(1, int(std::ceil(part.height() / ch)));
        m_virtual.erase(std::remove_if(m_virtual.begin(), m_virtual.end(),
                                       [&](const VirtualPlacement &o) {
                                           return o.imageId == id && o.placementId == placement;
                                       }),
                        m_virtual.end());
        m_virtual.push_back(v);
        kittyReply(cmd, id, "OK");
        requestPaint();
        return;
    }

    Image img;
    img.imageId = id;
    img.placementId = placement;
    img.pixels = part == src.rect() ? src : src.copy(part);
    img.offX = qBound<qreal>(0, cmd.num('X'), cw - 1) / cw;
    img.offY = qBound<qreal>(0, cmd.num('Y'), ch - 1) / ch;
    if (cols > 0 && rows > 0) { // stretched to fill exactly that many cells
        img.wCells = cols - img.offX;
        img.hCells = rows - img.offY;
    } else if (cols > 0) { // the other side follows the picture's shape
        img.wCells = cols - img.offX;
        img.hCells = img.wCells * cw * part.height() / part.width() / ch;
    } else if (rows > 0) {
        img.hCells = rows - img.offY;
        img.wCells = img.hCells * ch * part.width() / part.height() / cw;
    } else { // its own size in pixels
        img.wCells = part.width() / cw;
        img.hCells = part.height() / ch;
    }
    img.cols = qMax(1, int(std::ceil(img.offX + img.wCells - 1e-6)));
    img.rows = qMax(1, int(std::ceil(img.offY + img.hCells - 1e-6)));
    img.z = int(cmd.num('z'));
    // Shown much smaller than it is: keep a copy at twice the size it's drawn at (room to
    // zoom in) rather than all of it
    const QSize shown(qCeil(img.wCells * cw * 2), qCeil(img.hCells * ch * 2));
    if (qint64(img.pixels.width()) * img.pixels.height() > qint64(shown.width()) * shown.height() * 2)
        img.pixels = img.pixels.scaled(shown, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    if (placement)
        dropImages([&](const Image &o) { return o.imageId == id && o.placementId == placement; });
    placeImage(img, cmd.num('C') == 1 ? 1 : 0);
    kittyReply(cmd, id, "OK");
}

void TerminalView::kittyDelete(const graphics::KittyCommand &cmd)
{
    const char d = cmd.ch('d', 'a');
    const bool freeData = std::isupper(uchar(d));
    const char what = char(std::tolower(uchar(d)));
    const int sb = int(m_sb.size());
    VTermPos cursor;
    vterm_state_get_cursorpos(m_state, &cursor);
    const quint32 i = quint32(cmd.num('i')), p = quint32(cmd.num('p'));
    const qint64 x = cmd.num('x'), y = cmd.num('y'), z = cmd.num('z');
    auto row = [&](const Image &img) { return toVirt(img.line) - sb; }; // on the screen
    auto covers = [&](const Image &img, qint64 cx, qint64 cy) {
        return img.alt == m_altScreen && cy >= row(img) && cy < row(img) + img.rows && cx >= img.col
               && cx < img.col + img.cols;
    };

    quint32 byNumber = 0;
    if (what == 'n') {
        qint64 newest = -1;
        for (const auto &[key, k] : m_kittyImages)
            if (k.number == quint32(cmd.num('I')) && k.serial > newest) {
                newest = k.serial;
                byNumber = key;
            }
        if (!byNumber)
            return;
    }
    std::function<bool(const Image &)> which;
    std::function<bool(quint32)> idMatches; // for virtual placements and freeing by id
    switch (what) {
    case 'a':
        which = [&](const Image &img) {
            return img.alt == m_altScreen && row(img) + img.rows > 0 && row(img) < m_rows;
        };
        idMatches = [](quint32) { return true; };
        break;
    case 'i':
    case 'n': {
        const quint32 id = what == 'i' ? i : byNumber;
        which = [=](const Image &img) { return img.imageId == id && (!p || img.placementId == p); };
        idMatches = [=](quint32 other) { return other == id; };
        break;
    }
    case 'r':
        which = [=](const Image &img) { return img.imageId && img.imageId >= x && img.imageId <= y; };
        idMatches = [=](quint32 id) { return id >= x && id <= y; };
        break;
    case 'c': which = [&](const Image &img) { return covers(img, cursor.col, cursor.row); }; break;
    case 'p': which = [&](const Image &img) { return covers(img, x - 1, y - 1); }; break;
    case 'q': which = [&](const Image &img) { return covers(img, x - 1, y - 1) && img.z == z; }; break;
    case 'x':
        which = [&](const Image &img) { return img.alt == m_altScreen && x - 1 >= img.col && x - 1 < img.col + img.cols; };
        break;
    case 'y':
        which = [&](const Image &img) { return img.alt == m_altScreen && y - 1 >= row(img) && y - 1 < row(img) + img.rows; };
        break;
    case 'z': which = [&](const Image &img) { return img.z == z; }; break;
    default: return;
    }

    QSet<quint32> touched;
    for (const Image &img : m_images)
        if (img.imageId && which(img))
            touched.insert(img.imageId);
    dropImages(which);
    if (idMatches) {
        const bool all = what == 'a';
        m_virtual.erase(std::remove_if(m_virtual.begin(), m_virtual.end(),
                                       [&](const VirtualPlacement &v) {
                                           if (!idMatches(v.imageId) || (!all && p && v.placementId != p))
                                               return false;
                                           touched.insert(v.imageId);
                                           return true;
                                       }),
                        m_virtual.end());
    }
    if (freeData) {
        // Uppercase: also forget the image data, once nothing shows it any more
        for (auto it = m_kittyImages.begin(); it != m_kittyImages.end();) {
            const quint32 id = it->first;
            const bool asked = touched.contains(id) || (idMatches && what != 'a' && idMatches(id));
            bool shown = std::any_of(m_images.begin(), m_images.end(), [&](const Image &img) { return img.imageId == id; })
                         || std::any_of(m_virtual.begin(), m_virtual.end(), [&](const VirtualPlacement &v) { return v.imageId == id; });
            it = asked && !shown ? m_kittyImages.erase(it) : std::next(it);
        }
    }
    requestPaint();
}

void TerminalView::kittyReply(const graphics::KittyCommand &cmd, quint32 id, const QByteArray &message)
{
    const qint64 quiet = cmd.num('q');
    const bool ok = message == "OK";
    if (!m_pty || (ok && quiet >= 1) || (!ok && quiet >= 2))
        return;
    const quint32 number = quint32(cmd.num('I'));
    if (!cmd.num('i') && !number)
        return; // nothing to tell the answer apart by: the protocol says stay quiet
    QByteArrayList keys;
    if (id)
        keys << "i=" + num(id);
    if (number)
        keys << "I=" + num(number);
    if (cmd.num('p'))
        keys << "p=" + num(cmd.num('p'));
    const QByteArray r = "\x1b_G" + keys.join(',') + ';' + message + "\x1b\\";
    m_pty->write(r.constData(), size_t(r.size()));
}

// ---------------------------------------------------------------- on the grid

void TerminalView::placeImage(Image img, int cursorMode)
{
    VTermPos cur;
    vterm_state_get_cursorpos(m_state, &cur);
    img.col = cur.col;
    img.line = toAbs(int(m_sb.size()) + cur.row);
    img.alt = m_altScreen;
    img.serial = ++m_imageSerial;

    // A hidden character of its own, not used by another picture still showing
    uint32_t marker = 0;
    const uint32_t span = graphics::kMarkerEnd - graphics::kMarkerFirst;
    for (int tries = 0; tries < 64 && !marker; ++tries) {
        const uint32_t candidate = graphics::kMarkerFirst + (m_nextMarker++ % span);
        if (std::none_of(m_images.begin(), m_images.end(), [&](const Image &o) { return o.marker == candidate; }))
            marker = candidate;
    }
    const QByteArray mark = utf8(marker);

    // Write it into the blank cells the picture covers, with a plain pen. kitty and sixel
    // move the cursor down through the picture (scrolling if it runs off the bottom);
    // C=1 leaves the cursor where it was.
    QByteArray feed = "\x1b[0m";
    const int c0 = cur.col, c1 = qMin(m_cols, cur.col + img.cols);
    bool any = false;
    int lastRow = 0;
    for (int i = 0; i < img.rows; ++i) {
        const int r = cur.row + i;
        if (cursorMode != 1 && i > 0)
            feed += "\x1b" "D"; // index: down a line, scrolling at the bottom
        if (cursorMode == 1 && r >= m_rows)
            break;
        auto blank = [&](int col) {
            if (r >= m_rows)
                return true; // will scroll in empty
            VTermScreenCell cell;
            vterm_screen_get_cell(m_screen, VTermPos{r, col}, &cell);
            // (an earlier picture's hidden characters count as blank: it was deleted or replaced)
            return cell.chars[0] == 0 || graphics::isMarker(cell.chars[0]) || (cell.chars[0] == ' ' && cell.chars[1] == 0);
        };
        for (int c = c0; c < c1;) {
            if (!marker || !blank(c)) {
                ++c;
                continue;
            }
            int e = c;
            while (e < c1 && blank(e))
                ++e;
            feed += cursorMode == 1 ? "\x1b[" + num(r + 1) + ';' + num(c + 1) + 'H' : "\x1b[" + num(c + 1) + 'G';
            for (int k = c; k < e; ++k)
                feed += mark;
            if (!any) {
                img.markRow = i;
                img.markCol = c - c0;
                any = true;
            }
            lastRow = i;
            c = e;
        }
    }
    if (cursorMode == 0)
        feed += "\x1b[" + num(c0 + img.cols + 1) + 'G'; // just past its right edge, on its last row
    else if (cursorMode == 2)
        feed += "\x1b" "D\x1b[" + num(c0 + 1) + 'G'; // the line below it, at its left edge
    else
        feed += "\x1b[" + num(cur.row + 1) + ';' + num(cur.col + 1) + 'H';
    feed += penSgr();
    m_afterSequence += feed;

    img.marker = any ? marker : 0;
    img.markLastRow = lastRow;
    m_images.push_back(std::move(img));
    trimImageMemory(m_images.back().imageId);
    requestPaint();
}

void TerminalView::checkImages()
{
    m_screenTouched = false;
    const int sb = int(m_sb.size());
    const qint64 screenTop = toAbs(sb);
    // Scrolled out of the scrollback altogether
    dropImages([this](const Image &i) { return i.line + i.rows <= m_dropped; });

    // Where each hidden character is now (the first cell it's in)
    bool look = false;
    for (const Image &i : m_images)
        if (i.alt == m_altScreen && (i.marker == 0 || i.line + i.markLastRow >= screenTop))
            look = true;
    if (!look)
        return;
    QHash<uint32_t, QPoint> found;
    VTermScreenCell cell;
    for (int r = 0; r < m_rows; ++r)
        for (int c = 0; c < m_cols; ++c) {
            vterm_screen_get_cell(m_screen, VTermPos{r, c}, &cell);
            if (graphics::isMarker(cell.chars[0]) && !found.contains(cell.chars[0]))
                found.insert(cell.chars[0], QPoint(c, r));
        }

    bool changed = false;
    for (auto it = m_images.begin(); it != m_images.end();) {
        Image &img = *it;
        bool gone = false;
        if (img.alt != m_altScreen) {
            // the other screen: left alone until it's back
        } else if (img.marker) {
            if (img.line + img.markLastRow >= screenTop) { // its marked cells should be on the screen
                const auto f = found.constFind(img.marker);
                if (f == found.constEnd()) {
                    gone = true; // erased
                } else if (img.line + img.markRow >= screenTop) {
                    const qint64 line = screenTop + f->y() - img.markRow;
                    const int col = f->x() - img.markCol;
                    if (line != img.line || col != img.col) { // moved with the text
                        img.line = line;
                        img.col = col;
                        changed = true;
                    }
                }
            }
        } else if (img.line >= screenTop) {
            // Placed over text: gone once all of that is cleared away
            gone = true;
            for (int r = 0; r < img.rows && gone; ++r)
                for (int c = img.col; c < qMin(m_cols, img.col + img.cols) && gone; ++c) {
                    readCell(toVirt(img.line) + r, c, cell);
                    if (cell.chars[0] && cell.chars[0] != ' ')
                        gone = false;
                }
        }
        if (gone) {
            it = m_images.erase(it);
            changed = true;
        } else {
            ++it;
        }
    }
    if (changed)
        requestPaint();
}

void TerminalView::dropImages(const std::function<bool(const Image &)> &which)
{
    const auto end = std::remove_if(m_images.begin(), m_images.end(), which);
    if (end == m_images.end())
        return;
    m_images.erase(end, m_images.end());
    releaseImageMemory();
    requestPaint();
}

void TerminalView::releaseImageMemory()
{
    // Pictures are big blocks; give them back to the system once they're gone, a moment
    // after the last one goes, rather than keeping them in the allocator's pool
    if (!m_imageTrim) {
        m_imageTrim = new QTimer(this);
        m_imageTrim->setSingleShot(true);
        m_imageTrim->setInterval(1500);
        connect(m_imageTrim, &QTimer::timeout, this, [] { malloc_trim(0); });
    }
    m_imageTrim->start();
}

void TerminalView::trimImageMemory(quint32 keep)
{
    // Count each picture's pixels once (placements share their image's until cropped)
    auto total = [this] {
        QSet<qint64> seen;
        qint64 bytes = 0;
        auto add = [&](const QImage &i) {
            if (!i.isNull() && !seen.contains(i.cacheKey())) {
                seen.insert(i.cacheKey());
                bytes += i.sizeInBytes();
            }
        };
        for (const auto &[id, k] : m_kittyImages)
            add(k.pixels);
        for (const Image &i : m_images)
            add(i.pixels);
        return bytes;
    };
    while (total() > graphics::kMaxStoredBytes) {
        // First image data nothing shows, then the oldest picture, then the oldest data
        auto unused = m_kittyImages.end();
        for (auto it = m_kittyImages.begin(); it != m_kittyImages.end(); ++it) {
            const quint32 id = it->first;
            const bool shown = std::any_of(m_images.begin(), m_images.end(), [&](const Image &i) { return i.imageId == id; })
                               || std::any_of(m_virtual.begin(), m_virtual.end(), [&](const VirtualPlacement &v) { return v.imageId == id; });
            if (!shown && id != keep && (unused == m_kittyImages.end() || it->second.serial < unused->second.serial))
                unused = it;
        }
        if (unused != m_kittyImages.end()) {
            m_kittyImages.erase(unused);
        } else if (m_images.size() > 1) {
            m_images.erase(m_images.begin());
        } else {
            break; // what's left is what's being shown right now
        }
        releaseImageMemory();
    }
}

// ---------------------------------------------------------------- drawing

void TerminalView::drawImages(QPainter *p, qreal y, qint64 abs, bool aboveText)
{
    const qreal top = topVirtual();
    const qreal ratio = p->device() ? p->device()->devicePixelRatioF() : 1.0;
    const QRectF rowRect(0, y, width(), m_cellH);
    const bool smooth = p->testRenderHint(QPainter::SmoothPixmapTransform);
    p->setRenderHint(QPainter::SmoothPixmapTransform, true);
    for (Image &img : m_images) {
        if (img.alt != m_altScreen || (img.z >= 0) != aboveText || abs < img.line || abs >= img.line + img.rows)
            continue;
        const QRectF rect((img.col + img.offX) * m_cellW, (toVirt(img.line) - top + img.offY) * m_cellH,
                          img.wCells * m_cellW, img.hCells * m_cellH);
        const QRectF slice = rect & rowRect;
        if (slice.isEmpty())
            continue;
        // Scaled once to the size it's drawn at (font size, screen scale), then copied 1:1
        const QSize want = (rect.size() * ratio).toSize().expandedTo(QSize(1, 1));
        const QImage *src = &img.pixels;
        if (img.pixels.size() != want) {
            if (img.scaled.size() != want)
                img.scaled = img.pixels.scaled(want, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            src = &img.scaled;
        }
        const qreal sx = src->width() / rect.width(), sy = src->height() / rect.height();
        p->drawImage(slice, *src,
                     QRectF((slice.x() - rect.x()) * sx, (slice.y() - rect.y()) * sy, slice.width() * sx,
                            slice.height() * sy));
    }
    p->setRenderHint(QPainter::SmoothPixmapTransform, smooth);
}

void TerminalView::drawPlaceholder(QPainter *p, const QRectF &cell, quint32 imageId, int row, int col)
{
    const auto k = m_kittyImages.find(imageId);
    if (k == m_kittyImages.end())
        return;
    VirtualPlacement *v = nullptr;
    for (VirtualPlacement &o : m_virtual)
        if (o.imageId == imageId) {
            v = &o;
            break;
        }
    if (!v)
        return;
    const QImage &src = k->second.pixels;
    // The picture fits the placement's box of cells, keeping its shape, centred
    const QSizeF box(v->cols * m_cellW, v->rows * m_cellH);
    const qreal s = qMin(box.width() / src.width(), box.height() / src.height());
    const QRectF picture(QPointF((box.width() - src.width() * s) / 2, (box.height() - src.height() * s) / 2),
                         QSizeF(src.width() * s, src.height() * s));
    const QRectF here(col * m_cellW, row * m_cellH, m_cellW, m_cellH);
    const QRectF part = picture & here;
    if (part.isEmpty())
        return;
    const qreal ratio = p->device() ? p->device()->devicePixelRatioF() : 1.0;
    const QSize want = (picture.size() * ratio).toSize().expandedTo(QSize(1, 1));
    if (v->scaled.size() != want)
        v->scaled = src.scaled(want, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const qreal sx = v->scaled.width() / picture.width(), sy = v->scaled.height() / picture.height();
    p->drawImage(part.translated(cell.topLeft() - here.topLeft()), v->scaled,
                 QRectF((part.x() - picture.x()) * sx, (part.y() - picture.y()) * sy, part.width() * sx,
                        part.height() * sy));
}
