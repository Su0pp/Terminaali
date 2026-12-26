#pragma once

#include <vterm.h>

#include <cstdint>
#include <memory>
#include <vector>

// A cell taken from the screen, smaller than libvterm's own
struct LineCell
{
    uint32_t ch = 0; // 0 = blank, 0xffffffff = the right half of a wide character
    uint32_t combining = 0;
    VTermColor fg, bg;
    VTermScreenCellAttrs attrs;
    int8_t width = 1;
};

struct Line
{
    std::vector<LineCell> cells;
    bool wraps = false; // text carries on in the next line
};

// A line as the scrollback keeps it. Nearly all of them are plain characters in a few
// colours, so it stores the characters by themselves (a byte each, if that's enough for the
// whole line) and the colours once for each stretch that shares them.
class PackedLine
{
public:
    PackedLine() = default;
    explicit PackedLine(const Line &line);

    int size() const { return m_size; }
    LineCell at(int i) const;
    Line unpack() const;

    bool wraps = false;

private:
    struct Style
    {
        uint16_t end; // the cell after the last one that has it
        VTermColor fg, bg;
        VTermScreenCellAttrs attrs;
    };
    enum Kind : uint8_t { Bytes, Wide, Combining }; // 1, 4 or 8 bytes a cell

    const Style *styles() const { return reinterpret_cast<const Style *>(m_data.get()); }
    void character(int i, LineCell &c) const;

    std::unique_ptr<char[]> m_data; // the styles, then the characters
    uint16_t m_size = 0;
    uint16_t m_styles = 0;
    Kind m_kind = Bytes;
};
