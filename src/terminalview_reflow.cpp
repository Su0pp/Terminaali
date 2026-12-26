// Changing the size of the grid, with long lines rewrapped to the new width.
//
// libvterm can rewrap by itself, but only what's on the screen, and as of 0.3.3 it leaves
// cells unset (they show up black), cuts off lines coming back from the scrollback, damages
// the normal screen while a full-screen program is up, and in rare cases aborts. So its own
// rewrapping is off, and everything is laid out here: the scrollback and the screen become
// one list of lines, those are wrapped anew, and libvterm is given the screen's rows ready
// made, through the callback it uses to take lines back from the scrollback.

#include "graphics.h"
#include "ptyprocess.h"
#include "terminalview.h"

#include <QTimer>

#include <algorithm>

namespace {
constexpr uint32_t kFiller = 0xffffffffu; // right half of a wide character

// A line while it's being rewrapped. Most only move, so they stay packed unless looked into.
struct Row
{
    Row() = default;
    Row(PackedLine &&p) : wraps(p.wraps), m_packed(std::move(p)), m_isPacked(true) {}
    Row(Line &&l) : wraps(l.wraps), m_line(std::move(l)) {}

    int size() const { return m_isPacked ? m_packed.size() : int(m_line.cells.size()); }
    bool empty() const { return size() == 0; }
    std::vector<LineCell> &cells()
    {
        if (m_isPacked) {
            m_line = m_packed.unpack();
            m_packed = PackedLine();
            m_isPacked = false;
        }
        return m_line.cells;
    }
    PackedLine packed()
    {
        m_line.wraps = wraps;
        PackedLine p = m_isPacked ? std::move(m_packed) : PackedLine(m_line);
        p.wraps = wraps;
        return p;
    }
    Line line()
    {
        cells();
        m_line.wraps = wraps;
        return std::move(m_line);
    }

    bool wraps = false;

private:
    Line m_line;
    PackedLine m_packed;
    bool m_isPacked = false;
};

bool hasText(const TerminalView::SbCell &c) { return c.ch != 0 && !graphics::isMarker(c.ch); }
} // namespace

TerminalView::SbLine TerminalView::packLine(const VTermScreenCell *cells, int cols)
{
    SbLine line;
    // Drop blank cells at the end; most lines are much shorter than the window.
    int used = cols;
    while (used > 0 && cells[used - 1].chars[0] == 0 && VTERM_COLOR_IS_DEFAULT_BG(&cells[used - 1].bg)
           && !cells[used - 1].attrs.reverse)
        --used;
    line.cells.resize(size_t(used));
    for (int i = 0; i < used; ++i) {
        SbCell &c = line.cells[size_t(i)];
        c.ch = cells[i].chars[0];
        c.combining = c.ch && c.ch != kFiller ? cells[i].chars[1] : 0;
        c.fg = cells[i].fg;
        c.bg = cells[i].bg;
        c.attrs = cells[i].attrs;
        c.width = cells[i].width;
        if (c.ch == kFiller && i > 0) { // libvterm doesn't always colour these
            c.fg = line.cells[size_t(i - 1)].fg;
            c.bg = line.cells[size_t(i - 1)].bg;
            c.attrs = line.cells[size_t(i - 1)].attrs;
        }
    }
    return line;
}

void TerminalView::unpackLine(const SbLine &line, VTermScreenCell *cells, int cols) const
{
    VTermColor fg, bg;
    vterm_state_get_default_colors(m_state, &fg, &bg);
    fg.type |= VTERM_COLOR_DEFAULT_FG;
    bg.type |= VTERM_COLOR_DEFAULT_BG;
    for (int i = 0; i < cols; ++i) {
        VTermScreenCell &c = cells[i];
        std::memset(&c, 0, sizeof c);
        if (i < int(line.cells.size())) {
            const SbCell &s = line.cells[size_t(i)];
            c.chars[0] = s.ch;
            c.chars[1] = s.combining;
            c.width = s.width;
            c.attrs = s.attrs;
            c.fg = s.fg;
            c.bg = s.bg;
        } else {
            c.width = 1;
            c.fg = fg;
            c.bg = bg;
        }
    }
}

// The rows libvterm shows now
std::vector<TerminalView::SbLine> TerminalView::screenLines() const
{
    int rows, cols;
    vterm_get_size(m_vt, &rows, &cols);
    std::vector<SbLine> lines(static_cast<size_t>(rows));
    std::vector<VTermScreenCell> cells(static_cast<size_t>(cols));
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            std::memset(&cells[size_t(c)], 0, sizeof(VTermScreenCell));
            vterm_screen_get_cell(m_screen, VTermPos{r, c}, &cells[size_t(c)]);
        }
        lines[size_t(r)] = packLine(cells.data(), cols);
        if (r + 1 < rows) {
            const VTermLineInfo *next = vterm_state_get_lineinfo(m_state, r + 1);
            lines[size_t(r)].wraps = next && next->continuation;
        }
    }
    return lines;
}

// A full-screen program is about to take over: keep the normal screen as it is, for when
// it's back. libvterm would cut it to size if the window changes meanwhile.
void TerminalView::enteringAltScreen()
{
    if (m_altScreen)
        return;
    m_normalScreen = screenLines();
    vterm_state_get_cursorpos(m_state, &m_normalCursor);
    m_normalStale = false;
}

void TerminalView::leftAltScreen()
{
    if (m_altScreen)
        return;
    if (m_normalStale && !m_normalScreen.empty())
        relayout(std::move(m_normalScreen), m_normalCursor, m_rows, m_cols);
    m_normalScreen.clear();
    m_normalStale = false;
}

void TerminalView::resizeScreen(int rows, int cols)
{
    if (m_altScreen) { // the program draws it anew; the normal screen waits its turn
        m_resizing = true;
        vterm_set_size(m_vt, rows, cols);
        m_resizing = false;
        m_normalStale = true;
        return;
    }
    VTermPos cursor;
    vterm_state_get_cursorpos(m_state, &cursor);
    relayout(screenLines(), cursor, rows, cols);
}

void TerminalView::relayout(std::vector<SbLine> &&screen, VTermPos cursor, int rows, int cols)
{
    const int oldCols = m_layoutCols;
    const size_t oldTop = m_sb.size();
    const size_t oldCount = oldTop + screen.size();
    std::vector<Row> old;
    old.reserve(oldCount);
    std::move(m_sb.begin(), m_sb.end(), std::back_inserter(old));
    std::move(screen.begin(), screen.end(), std::back_inserter(old));
    m_sb.clear();

    const size_t cursorRow = qMin(oldTop + size_t(qMax(0, cursor.row)), oldCount - 1);
    size_t oldLast = cursorRow; // the last row in use
    for (size_t r = oldCount; r-- > cursorRow;)
        if (!old[r].empty()) {
            oldLast = r;
            break;
        }
    const bool roomLeft = oldLast + 1 < oldCount; // blank rows under it
    // With the last column just written the cursor stays on it, and only the next character
    // goes to a new row. libvterm doesn't say when that's so, but it looks like this:
    // (on its first half, if it's a wide one)
    if (old[cursorRow].size() == oldCols && hasText(old[cursorRow].cells().back()) && !old[cursorRow].wraps
        && cursor.col == oldCols - (oldCols > 1 && old[cursorRow].cells().back().ch == kFiller ? 2 : 1))
        cursor.col = oldCols;

    // Lines rewrapped, and where the start of each old row went
    std::vector<Row> now;
    std::vector<std::pair<int, int>> startOf(oldCount); // row, column
    now.reserve(oldCount);
    std::pair<int, int> cursorAt(-1, 0);
    if (cols == oldCols) {
        for (size_t r = 0; r < oldCount; ++r)
            startOf[r] = {int(r), 0};
        now = std::move(old);
        cursorAt = {int(cursorRow), cursor.col};
    } else {
        for (size_t first = 0; first < oldCount;) {
            size_t last = first;
            while (last + 1 < oldCount && old[last].wraps)
                ++last;
            const bool hasCursor = cursorRow >= first && cursorRow <= last;
            if (first == last && old[first].size() <= cols) { // most lines
                startOf[first] = {int(now.size()), 0};
                if (hasCursor)
                    cursorAt = {int(now.size()), cursor.col};
                old[first].wraps = false;
                now.push_back(std::move(old[first]));
                ++first;
                continue;
            }
            now.emplace_back();
            auto put = [&](const SbCell *cells, int width) {
                if (now.back().size() + width > cols) {
                    now.back().wraps = true;
                    now.emplace_back();
                }
                now.back().cells().insert(now.back().cells().end(), cells, cells + width);
            };
            for (size_t r = first; r <= last; ++r) {
                std::vector<SbCell> &cells = old[r].cells();
                if (r < last && int(cells.size()) == oldCols && cells.back().ch == 0 && !old[r + 1].empty()
                    && old[r + 1].cells().front().width == 2)
                    cells.pop_back(); // the same cell, with a background colour
                if (r < last && int(cells.size()) < oldCols) {
                    // A row that wraps is full, except for a cell at its end that a wide
                    // character didn't fit in
                    const std::vector<SbCell> &next = old[r + 1].cells();
                    if (next.empty() || next.front().width != 2) {
                        SbCell blank;
                        blank.fg.type = VTERM_COLOR_DEFAULT_FG;
                        blank.bg.type = VTERM_COLOR_DEFAULT_BG;
                        std::memset(&blank.attrs, 0, sizeof blank.attrs);
                        cells.resize(size_t(oldCols), blank);
                    }
                }
                // What's after the text in the last row (a coloured background, the blank
                // cells under a picture) only fills up its row and never wraps
                size_t text = cells.size();
                if (r == last)
                    while (text > 0 && !hasText(cells[text - 1]))
                        --text;
                bool started = false;
                auto start = [&](int width) {
                    if (started)
                        return;
                    started = true;
                    const bool fits = now.back().size() + width <= cols;
                    startOf[r] = {int(now.size()) - (fits ? 1 : 0), fits ? now.back().size() : 0};
                };
                for (size_t i = 0; i < text;) {
                    const int width = i + 1 < cells.size() && cells[i + 1].ch == kFiller ? 2 : 1;
                    start(width);
                    put(&cells[i], qMin(width, cols));
                    if (r == cursorRow && cursor.col >= int(i) && cursor.col < int(i) + width)
                        cursorAt = {int(now.size()) - 1, now.back().size() - width + cursor.col - int(i)};
                    i += size_t(width);
                }
                start(1);
                const int end = now.back().size(); // of the text, in this row
                for (size_t i = text; i < cells.size() && now.back().size() < cols; ++i)
                    now.back().cells().push_back(cells[i]);
                if (r == cursorRow && cursorAt.first < 0) // past the text
                    cursorAt = {int(now.size()) - 1, end + cursor.col - int(text)};
            }
            first = last + 1;
        }
    }
    const std::vector<SbCell> &cursorCells = now[size_t(cursorAt.first)].cells();
    const bool atEnd = cursorAt.second == cols && int(cursorCells.size()) == cols
                       && hasText(cursorCells.back());
    cursorAt.second = qMin(cursorAt.second, cols - 1);
    // Right after a full row: writing its last character again puts it in that state
    QByteArray again;
    if (atEnd) {
        const std::vector<SbCell> &cells = cursorCells;
        const size_t at = cells.size() - (cells.size() > 1 && cells.back().ch == kFiller ? 2 : 1);
        const char32_t ch[2] = {cells[at].ch, cells[at].combining};
        again = "\x1b[" + QByteArray::number(at + 1) + "G\x1b[" + cellSgr(cells[at].attrs, cells[at].fg, cells[at].bg) + 'm'
                + QString::fromUcs4(ch, ch[1] ? 2 : 1).toUtf8() + penSgr();
    }

    // Which rows the screen shows. A full one stays filled to the bottom; one with room
    // left (after clear, say) keeps its first line at the top for as long as it all fits.
    int newLast = cursorAt.first;
    for (int r = int(now.size()) - 1; r > newLast; --r)
        if (!now[size_t(r)].empty())
            newLast = r;
    int top = roomLeft ? startOf[oldTop].first : newLast - rows + 1;
    top = qMax(top, newLast - rows + 1);
    top = qMax(0, qMin(top, cursorAt.first));

    // Everything that points at a line moves along with it
    const qreal oldTopVisible = qreal(oldTop) - m_scrollPos;
    if (cols != oldCols) {
        auto moved = [&](qint64 &line, int *col) {
            const qint64 r = line - m_dropped;
            if (line < 0 || r < 0)
                return;
            if (r >= qint64(oldCount)) {
                line += qint64(now.size()) - qint64(oldCount);
                return;
            }
            const auto [row, at] = startOf[size_t(r)];
            const int to = at + (col ? *col : 0);
            line = m_dropped + row + to / cols;
            if (col)
                *col = to % cols;
        };
        for (Command &c : m_commands) {
            moved(c.promptLine, nullptr);
            moved(c.inputStart.line, &c.inputStart.col);
            moved(c.outputStart, nullptr);
            moved(c.outputEnd.line, &c.outputEnd.col);
        }
        for (Hyperlink &h : m_hyperlinks) {
            moved(h.start.line, &h.start.col);
            moved(h.end.line, &h.end.col);
        }
        moved(m_hyperlinkStart.line, &m_hyperlinkStart.col);
        for (Image &i : m_images)
            if (!i.alt)
                moved(i.line, nullptr);
    }
    if (m_scrollPos > 0) {
        const size_t r = qMin(size_t(qMax<qreal>(0, oldTopVisible)), oldCount - 1);
        m_scrollPos = qMax(0, top - startOf[r].first);
    }

    // The scrollback gets what's above
    for (int r = 0; r < top; ++r)
        m_sb.push_back(now[size_t(r)].packed());
    m_layoutCols = cols;
    trimScrollback();

    // And libvterm the rest. It only asks for lines when growing at the top, so it's made one
    // row high, cleared, and grown again one row too many; that last blank one then goes.
    m_resizing = true;
    m_handOver.clear();
    for (int i = 0; i < rows; ++i)
        m_handOver.push_back(size_t(top + i) < now.size() ? now[size_t(top + i)].line() : SbLine());
    auto feed = [this](const QByteArray &bytes) { vterm_input_write(m_vt, bytes.constData(), size_t(bytes.size())); };
    std::vector<bool> continued(size_t(rows), false);
    for (int i = 0; i < rows; ++i)
        continued[size_t(i)] = i > 0 ? m_handOver[size_t(i - 1)].wraps : !m_sb.empty() && m_sb.back().wraps;
    vterm_set_size(m_vt, 1, cols);
    feed("\x1b[r\x1b[H\x1b[2K"); // (a scrolling region would have shrunk with it)
    vterm_set_size(m_vt, rows + 1, cols);
    feed("\x1b[" + QByteArray::number(cursorAt.first - top + 1) + ';' + QByteArray::number(cursorAt.second + 1) + 'H');
    vterm_set_size(m_vt, rows, cols);
    if (atEnd)
        feed(again);
    for (int i = 0; i < rows; ++i)
        if (const VTermLineInfo *info = vterm_state_get_lineinfo(m_state, i))
            const_cast<VTermLineInfo *>(info)->continuation = continued[size_t(i)];
    m_handOver.clear();
    m_resizing = false;
    vterm_state_get_cursorpos(m_state, &m_cursor);
    searchOutdated();
    m_screenTouched = true;
    emit scrollChanged();
}

void TerminalView::trimScrollback()
{
    while (int(m_sb.size()) > qMax(0, m_sbLimit)) {
        m_sb.pop_front();
        ++m_dropped;
    }
    while (!m_commands.empty() && m_commands.front().promptLine < m_dropped)
        m_commands.erase(m_commands.begin());
    while (!m_hyperlinks.empty() && m_hyperlinks.front().start.line < m_dropped)
        m_hyperlinks.erase(m_hyperlinks.begin());
    m_scrollPos = qMin(m_scrollPos, qreal(m_sb.size()));
    m_scrollTarget = qMin(m_scrollTarget, qreal(m_sb.size()));
}

int TerminalView::cbPushLine(int cols, const VTermScreenCell *cells, void *user)
{
    auto *self = static_cast<TerminalView *>(user);
    if (self->m_resizing)
        return 1; // relayout() has it already
    PackedLine line(packLine(cells, cols));
    // libvterm has moved the rows' flags up by now, so the first row is the one after this
    const VTermLineInfo *next = vterm_state_get_lineinfo(self->m_state, 0);
    line.wraps = next && next->continuation;
    self->m_screenTouched = true;
    self->m_sb.push_back(std::move(line));
    if (self->m_scrollPos > 0) {
        // Scrolled back: keep what's on screen still while new output arrives.
        self->m_scrollPos += 1;
        self->m_scrollTarget += 1;
    }
    self->trimScrollback();
    self->m_scrolled = true; // said once, when all that came in has been read
    return 1;
}

int TerminalView::cbPopLine(int cols, VTermScreenCell *cells, void *user)
{
    // Only relayout() makes it ask, from the bottom row up
    auto *self = static_cast<TerminalView *>(user);
    if (!self->m_resizing || self->m_handOver.empty())
        return 0;
    self->unpackLine(self->m_handOver.back(), cells, cols);
    self->m_handOver.pop_back();
    return 1;
}
