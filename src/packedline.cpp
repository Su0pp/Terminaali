#include "packedline.h"

#include <algorithm>
#include <cstring>

static constexpr uint32_t kFiller = 0xffffffffu;
static constexpr uint32_t kDouble = 0x40000000u; // set on a character two cells wide

static bool sameStyle(const LineCell &a, const LineCell &b)
{
    return vterm_color_is_equal(&a.fg, &b.fg) && vterm_color_is_equal(&a.bg, &b.bg)
           && a.fg.type == b.fg.type && a.bg.type == b.bg.type && std::memcmp(&a.attrs, &b.attrs, sizeof a.attrs) == 0;
}

PackedLine::PackedLine(const Line &line)
    : wraps(line.wraps)
{
    const std::vector<LineCell> &cells = line.cells;
    const size_t n = std::min<size_t>(cells.size(), 0xffff);
    m_size = uint16_t(n);
    if (n == 0)
        return;
    size_t styles = 1;
    for (size_t i = 0; i < n; ++i) {
        const LineCell &c = cells[i];
        if (c.combining)
            m_kind = Combining;
        else if (m_kind == Bytes && (c.ch > 0xff || c.width != 1))
            m_kind = Wide;
        if (i > 0 && !sameStyle(c, cells[i - 1]))
            ++styles;
    }
    m_styles = uint16_t(styles);
    const size_t each = m_kind == Bytes ? 1 : m_kind == Wide ? 4 : 8;
    m_data.reset(new char[styles * sizeof(Style) + n * each]);

    char *style = m_data.get(), *text = style + styles * sizeof(Style);
    for (size_t i = 0; i < n; ++i) {
        const LineCell &c = cells[i];
        if (i + 1 == n || !sameStyle(c, cells[i + 1])) {
            Style s;
            std::memset(&s, 0, sizeof s);
            s.end = uint16_t(i + 1);
            s.fg = c.fg;
            s.bg = c.bg;
            s.attrs = c.attrs;
            std::memcpy(style, &s, sizeof s);
            style += sizeof s;
        }
        if (m_kind == Bytes) {
            text[i] = char(c.ch);
            continue;
        }
        const uint32_t both[2] = {c.ch != kFiller && c.width == 2 ? c.ch | kDouble : c.ch, c.combining};
        std::memcpy(text + i * each, both, each);
    }
}

void PackedLine::character(int i, LineCell &c) const
{
    const char *text = m_data.get() + m_styles * sizeof(Style);
    if (m_kind == Bytes) {
        c.ch = uint8_t(text[i]);
        return;
    }
    const size_t each = m_kind == Wide ? 4 : 8;
    std::memcpy(&c.ch, text + size_t(i) * each, 4);
    if (m_kind == Combining)
        std::memcpy(&c.combining, text + size_t(i) * each + 4, 4);
    if (c.ch != kFiller && (c.ch & kDouble)) {
        c.ch &= ~kDouble;
        c.width = 2;
    }
}

LineCell PackedLine::at(int i) const
{
    LineCell c;
    const Style *s = std::upper_bound(styles(), styles() + m_styles, i, [](int at, const Style &x) { return at < x.end; });
    c.fg = s->fg;
    c.bg = s->bg;
    c.attrs = s->attrs;
    character(i, c);
    return c;
}

Line PackedLine::unpack() const
{
    Line line;
    line.wraps = wraps;
    line.cells.resize(m_size);
    const Style *s = styles();
    for (int i = 0; i < m_size; ++i) {
        if (i >= s->end)
            ++s;
        LineCell &c = line.cells[size_t(i)];
        c.fg = s->fg;
        c.bg = s->bg;
        c.attrs = s->attrs;
        character(i, c);
    }
    return line;
}
