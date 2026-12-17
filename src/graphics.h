#pragma once

// Pictures programs send to the terminal: sixel (DCS … q … ST) and the kitty graphics
// protocol (APC G … ST). Only decoding lives here; TerminalView puts them on the grid.

#include <QByteArray>
#include <QHash>
#include <QImage>

#include <cstdint>
#include <vector>

namespace graphics {

// Anything larger is refused, so a runaway program can't eat all the memory
constexpr qint64 kMaxImageBytes = 256ll * 1024 * 1024;
constexpr int kMaxImageSide = 10000;
// What one pane keeps of them all together; the oldest go first
constexpr qint64 kMaxStoredBytes = 128ll * 1024 * 1024;

// Decodes a sixel picture as it streams in, a fragment at a time.
class SixelDecoder
{
public:
    explicit SixelDecoder(const QByteArray &params); // the DCS parameters, e.g. "0;1;0"
    void feed(const char *s, size_t n);
    QImage finish(); // null if nothing was drawn or the picture was too big

private:
    void command(); // a '"', '#' or '!' whose parameters have all arrived
    void ensure(int w, int h);
    void sixel(int bits);

    char m_cmd = 0;
    std::vector<int> m_params;
    int m_num = -1;

    int m_x = 0, m_y = 0;
    int m_repeat = 1;
    uint32_t m_color = 0;
    uint32_t m_palette[1024];

    std::vector<uint32_t> m_pix; // ARGB32, m_capW × m_capH
    int m_capW = 0, m_capH = 0;
    int m_rasterW = 0, m_rasterH = 0; // from the raster attributes, if given
    int m_usedW = 0, m_usedH = 0;     // as far as anything was drawn
    bool m_tooBig = false;
};

// One kitty graphics command: "Ga=T,f=100,i=3;<base64>" split into its keys and payload
struct KittyCommand
{
    QHash<char, QByteArray> keys;
    QByteArray payload; // still base64

    static KittyCommand parse(const QByteArray &apc); // apc starts with 'G'
    char ch(char key, char fallback) const;
    qint64 num(char key, qint64 fallback = 0) const;
    bool has(char key) const { return keys.contains(key); }
};

// zlib, as used by o=z. Empty if it isn't valid or would grow past the limit.
QByteArray inflate(const QByteArray &data, qint64 expected = -1);

// Reads what a kitty command transmitted (t=d direct, f file, t temporary file,
// s shared memory) and decodes it. On failure, error gets a kitty error code and message.
QImage kittyImage(const KittyCommand &cmd, const QByteArray &data, QByteArray &error);

// Unicode placeholders (U+10EEEE): which row/column a combining mark stands for, or -1
constexpr uint32_t kPlaceholder = 0x10EEEE;

// The hidden characters TerminalView writes into the blank cells under a picture: a
// private-use range no font draws, clear of the placeholder above
constexpr uint32_t kMarkerFirst = 0x100000, kMarkerEnd = 0x10E000;
inline bool isMarker(uint32_t ch) { return ch >= kMarkerFirst && ch < kMarkerEnd; }
int diacriticIndex(uint32_t ch);

} // namespace graphics
