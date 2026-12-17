#include "graphics.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QBuffer>
#include <QColor>

#include <algorithm>
#include <cstring>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

namespace graphics {

// ---------------------------------------------------------------- sixel

namespace {
uint32_t rgbPercent(int r, int g, int b)
{
    auto c = [](int v) { return uint32_t(qBound(0, v, 100) * 255 / 100); };
    return 0xff000000u | (c(r) << 16) | (c(g) << 8) | c(b);
}

// The VT340's sixteen colours, which most programs expect to start from
const int kVt340[16][3] = {{0, 0, 0},    {20, 20, 80}, {80, 13, 13}, {20, 80, 20}, {80, 20, 80}, {20, 80, 80},
                           {80, 80, 20}, {53, 53, 53}, {26, 26, 26}, {33, 33, 60}, {60, 26, 26}, {33, 60, 33},
                           {60, 33, 60}, {33, 60, 60}, {60, 60, 33}, {80, 80, 80}};
} // namespace

SixelDecoder::SixelDecoder(const QByteArray &params)
{
    Q_UNUSED(params) // aspect ratio and background mode: unset pixels stay see-through either way
    for (int i = 0; i < 1024; ++i)
        m_palette[i] = i < 16 ? rgbPercent(kVt340[i][0], kVt340[i][1], kVt340[i][2]) : 0xff000000u;
    m_color = m_palette[0];
}

void SixelDecoder::ensure(int w, int h)
{
    if (w <= m_capW && h <= m_capH)
        return;
    if (w > kMaxImageSide || h > kMaxImageSide || qint64(w) * h * 4 > kMaxImageBytes) {
        m_tooBig = true;
        return;
    }
    const int nw = qMin(kMaxImageSide, qMax(w, m_capW + m_capW / 2));
    const int nh = qMin(kMaxImageSide, qMax(h, m_capH + m_capH / 2));
    if (qint64(nw) * nh * 4 > kMaxImageBytes) {
        m_tooBig = true;
        return;
    }
    std::vector<uint32_t> grown(size_t(nw) * size_t(nh), 0u);
    for (int y = 0; y < m_capH; ++y)
        std::memcpy(&grown[size_t(y) * size_t(nw)], &m_pix[size_t(y) * size_t(m_capW)], size_t(m_capW) * 4);
    m_pix.swap(grown);
    m_capW = nw;
    m_capH = nh;
}

void SixelDecoder::command()
{
    if (m_num >= 0 || !m_params.empty())
        m_params.push_back(qMax(0, m_num));
    m_num = -1;
    auto p = [this](size_t i, int fallback) { return i < m_params.size() ? m_params[i] : fallback; };
    switch (m_cmd) {
    case '"': // raster attributes: Pan;Pad;Ph;Pv
        m_rasterW = qMin(p(2, 0), kMaxImageSide);
        m_rasterH = qMin(p(3, 0), kMaxImageSide);
        if (m_rasterW > 0 && m_rasterH > 0)
            ensure(m_rasterW, m_rasterH);
        break;
    case '#': { // pick a colour, or define one and pick it
        const int reg = qBound(0, p(0, 0), 1023);
        if (m_params.size() >= 5) {
            const int a = p(2, 0), b = p(3, 0), c = p(4, 0);
            if (p(1, 0) == 1) { // HLS, with DEC's hue: 0 is blue
                const QColor hls = QColor::fromHslF(float((a + 240) % 360) / 360.f, qBound(0, c, 100) / 100.f,
                                                    qBound(0, b, 100) / 100.f);
                m_palette[reg] = hls.rgb() | 0xff000000u;
            } else {
                m_palette[reg] = rgbPercent(a, b, c);
            }
        }
        m_color = m_palette[reg];
        break;
    }
    case '!': // repeat the next sixel
        m_repeat = qBound(1, p(0, 1), kMaxImageSide);
        break;
    }
    m_cmd = 0;
    m_params.clear();
}

void SixelDecoder::sixel(int bits)
{
    const int n = m_repeat;
    m_repeat = 1;
    if (bits && !m_tooBig) {
        ensure(m_x + n, m_y + 6);
        if (m_tooBig)
            return;
        for (int b = 0; b < 6; ++b) {
            if (!(bits & (1 << b)))
                continue;
            uint32_t *row = &m_pix[size_t(m_y + b) * size_t(m_capW) + size_t(m_x)];
            std::fill(row, row + n, m_color);
            m_usedH = qMax(m_usedH, m_y + b + 1);
        }
        m_usedW = qMax(m_usedW, m_x + n);
    }
    m_x = qMin(m_x + n, kMaxImageSide);
}

void SixelDecoder::feed(const char *s, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        const char c = s[i];
        if (m_cmd) {
            if (c >= '0' && c <= '9') {
                m_num = qMin(qMax(0, m_num) * 10 + (c - '0'), 1000000);
                continue;
            }
            if (c == ';') {
                m_params.push_back(qMax(0, m_num));
                m_num = -1;
                continue;
            }
            command();
        }
        if (c == '"' || c == '#' || c == '!') {
            m_cmd = c;
        } else if (c >= '?' && c <= '~') {
            sixel(c - '?');
        } else if (c == '$') {
            m_x = 0;
        } else if (c == '-') {
            m_x = 0;
            m_y = qMin(m_y + 6, kMaxImageSide);
        }
    }
}

QImage SixelDecoder::finish()
{
    if (m_cmd)
        command();
    const int w = qMin(qMax(m_rasterW, m_usedW), m_capW), h = qMin(qMax(m_rasterH, m_usedH), m_capH);
    if (m_tooBig || w <= 0 || h <= 0)
        return {};
    QImage img(w, h, QImage::Format_ARGB32_Premultiplied); // opaque or fully clear: already premultiplied
    for (int y = 0; y < h; ++y)
        std::memcpy(img.scanLine(y), &m_pix[size_t(y) * size_t(m_capW)], size_t(w) * 4);
    return img;
}

// ---------------------------------------------------------------- kitty

KittyCommand KittyCommand::parse(const QByteArray &apc)
{
    KittyCommand cmd;
    const qsizetype semi = apc.indexOf(';');
    const QByteArray control = apc.mid(1, semi < 0 ? -1 : semi - 1);
    if (semi >= 0)
        cmd.payload = apc.mid(semi + 1);
    for (const QByteArray &pair : control.split(',')) {
        const qsizetype eq = pair.indexOf('=');
        if (eq == 1)
            cmd.keys.insert(pair[0], pair.mid(2));
    }
    return cmd;
}

char KittyCommand::ch(char key, char fallback) const
{
    const QByteArray v = keys.value(key);
    return v.isEmpty() ? fallback : v[0];
}

qint64 KittyCommand::num(char key, qint64 fallback) const
{
    bool ok = false;
    const qint64 v = keys.value(key).toLongLong(&ok);
    return ok ? v : fallback;
}

QByteArray inflate(const QByteArray &data, qint64 expected)
{
    z_stream zs;
    std::memset(&zs, 0, sizeof zs);
    if (inflateInit(&zs) != Z_OK)
        return {};
    QByteArray out;
    out.resize(expected > 0 && expected <= kMaxImageBytes ? qsizetype(expected) : qMax<qsizetype>(4096, data.size() * 4));
    zs.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(data.constData()));
    zs.avail_in = uInt(data.size());
    int rc = Z_OK;
    while (rc == Z_OK) {
        if (zs.total_out >= uLong(out.size())) {
            if (out.size() >= kMaxImageBytes) { rc = Z_MEM_ERROR; break; }
            out.resize(qMin<qint64>(kMaxImageBytes, qint64(out.size()) * 2));
        }
        zs.next_out = reinterpret_cast<Bytef *>(out.data() + zs.total_out);
        zs.avail_out = uInt(out.size() - qsizetype(zs.total_out));
        rc = ::inflate(&zs, Z_NO_FLUSH);
        if (rc == Z_BUF_ERROR && zs.avail_out == 0)
            rc = Z_OK; // just needs more room
    }
    const uLong total = zs.total_out;
    inflateEnd(&zs);
    if (rc != Z_STREAM_END)
        return {};
    out.truncate(qsizetype(total));
    return out;
}

namespace {
// What t=f and t=t may read: ordinary files, nowhere the system keeps devices or its own state
bool readableFile(const QString &path)
{
    const QFileInfo info(path);
    const QString real = info.canonicalFilePath();
    if (real.isEmpty() || !info.isFile())
        return false;
    for (const char *no : {"/proc/", "/sys/", "/dev/"})
        if (real.startsWith(QLatin1String(no)) && !real.startsWith(QLatin1String("/dev/shm/")))
            return false;
    return true;
}

bool inTempDir(const QString &path)
{
    const QString real = QFileInfo(path).canonicalFilePath();
    for (const QString &dir : {QDir::tempPath(), QStringLiteral("/tmp"), QStringLiteral("/dev/shm")}) {
        const QString d = QFileInfo(dir).canonicalFilePath();
        if (!d.isEmpty() && real.startsWith(d + QLatin1Char('/')))
            return true;
    }
    return false;
}
} // namespace

QImage kittyImage(const KittyCommand &cmd, const QByteArray &data, QByteArray &error)
{
    const char medium = cmd.ch('t', 'd');
    const qint64 offset = qMax<qint64>(0, cmd.num('O'));
    const qint64 size = qMax<qint64>(0, cmd.num('S'));
    QByteArray bytes;
    if (medium == 'd') {
        bytes = data;
    } else if (medium == 'f' || medium == 't') {
        const QString path = QString::fromUtf8(data);
        if (!readableFile(path)) {
            error = "EBADF:Not a readable file";
            return {};
        }
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly) || (offset && !file.seek(offset))) {
            error = "EBADF:Could not read the file";
            return {};
        }
        if (file.size() - offset > kMaxImageBytes) {
            error = "EFBIG:Too large";
            return {};
        }
        bytes = size ? file.read(size) : file.readAll();
        file.close();
        // A temporary file is ours to remove, but only one that says what it's for
        if (medium == 't' && path.contains(QLatin1String("tty-graphics-protocol")) && inTempDir(path))
            QFile::remove(path);
    } else if (medium == 's') {
        const QByteArray name = data.startsWith('/') ? data : '/' + data;
        const int fd = shm_open(name.constData(), O_RDONLY, 0);
        if (fd < 0) {
            error = "EBADF:Could not open the shared memory";
            return {};
        }
        struct stat st;
        if (fstat(fd, &st) == 0 && st.st_size > offset && st.st_size - offset <= kMaxImageBytes) {
            const qint64 len = size ? qMin<qint64>(size, st.st_size - offset) : st.st_size - offset;
            void *map = mmap(nullptr, size_t(st.st_size), PROT_READ, MAP_SHARED, fd, 0);
            if (map != MAP_FAILED) {
                bytes = QByteArray(static_cast<const char *>(map) + offset, qsizetype(len));
                munmap(map, size_t(st.st_size));
            }
        }
        ::close(fd);
        shm_unlink(name.constData());
        if (bytes.isEmpty()) {
            error = "EBADF:Could not read the shared memory";
            return {};
        }
    } else {
        error = "EINVAL:Unknown transmission medium";
        return {};
    }

    const int format = int(cmd.num('f', 32));
    const qint64 w = cmd.num('s'), h = cmd.num('v');
    if (cmd.ch('o', 0) == 'z') {
        const qint64 expected = (format == 24 || format == 32) ? w * h * (format / 8) : -1;
        bytes = inflate(bytes, expected);
        if (bytes.isEmpty()) {
            error = "EINVAL:Could not decompress";
            return {};
        }
    }

    QImage img;
    if (format == 100) {
        img = QImage::fromData(bytes);
        if (img.isNull()) {
            error = "EBADPNG:Could not decode the image";
            return {};
        }
    } else if (format == 24 || format == 32) {
        const int bpp = format / 8;
        if (w <= 0 || h <= 0 || w > kMaxImageSide || h > kMaxImageSide || bytes.size() < w * h * bpp) {
            error = "ENODATA:Not enough data for the size given";
            return {};
        }
        QImage raw(reinterpret_cast<const uchar *>(bytes.constData()), int(w), int(h), int(w * bpp),
                   format == 24 ? QImage::Format_RGB888 : QImage::Format_RGBA8888);
        img = raw.copy(); // detach from bytes
    } else {
        error = "EINVAL:Unknown format";
        return {};
    }
    if (img.width() > kMaxImageSide || img.height() > kMaxImageSide) {
        error = "EFBIG:Too large";
        return {};
    }
    return img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

// ---------------------------------------------------------------- placeholders

namespace {
// kitty's rowcolumn-diacritics.txt: the n-th mark means row or column n
const uint32_t kDiacritics[] = {
    0x0305, 0x030D, 0x030E, 0x0310, 0x0312, 0x033D, 0x033E, 0x033F, 0x0346, 0x034A, 0x034B, 0x034C,
    0x0350, 0x0351, 0x0352, 0x0357, 0x035B, 0x0363, 0x0364, 0x0365, 0x0366, 0x0367, 0x0368, 0x0369,
    0x036A, 0x036B, 0x036C, 0x036D, 0x036E, 0x036F, 0x0483, 0x0484, 0x0485, 0x0486, 0x0487, 0x0592,
    0x0593, 0x0594, 0x0595, 0x0597, 0x0598, 0x0599, 0x059C, 0x059D, 0x059E, 0x059F, 0x05A0, 0x05A1,
    0x05A8, 0x05A9, 0x05AB, 0x05AC, 0x05AF, 0x05C4, 0x0610, 0x0611, 0x0612, 0x0613, 0x0614, 0x0615,
    0x0616, 0x0617, 0x0657, 0x0658, 0x0659, 0x065A, 0x065B, 0x065D, 0x065E, 0x06D6, 0x06D7, 0x06D8,
    0x06D9, 0x06DA, 0x06DB, 0x06DC, 0x06DF, 0x06E0, 0x06E1, 0x06E2, 0x06E4, 0x06E7, 0x06E8, 0x06EB,
    0x06EC, 0x0730, 0x0732, 0x0733, 0x0735, 0x0736, 0x073A, 0x073D, 0x073F, 0x0740, 0x0741, 0x0743,
    0x0745, 0x0747, 0x0749, 0x074A, 0x07EB, 0x07EC, 0x07ED, 0x07EE, 0x07EF, 0x07F0, 0x07F1, 0x07F3,
    0x0816, 0x0817, 0x0818, 0x0819, 0x081B, 0x081C, 0x081D, 0x081E, 0x081F, 0x0820, 0x0821, 0x0822,
    0x0823, 0x0825, 0x0826, 0x0827, 0x0829, 0x082A, 0x082B, 0x082C, 0x082D, 0x0951, 0x0953, 0x0954,
    0x0F82, 0x0F83, 0x0F86, 0x0F87, 0x135D, 0x135E, 0x135F, 0x17DD, 0x193A, 0x1A17, 0x1A75, 0x1A76,
    0x1A77, 0x1A78, 0x1A79, 0x1A7A, 0x1A7B, 0x1A7C, 0x1B6B, 0x1B6D, 0x1B6E, 0x1B6F, 0x1B70, 0x1B71,
    0x1B72, 0x1B73, 0x1CD0, 0x1CD1, 0x1CD2, 0x1CDA, 0x1CDB, 0x1CE0, 0x1DC0, 0x1DC1, 0x1DC3, 0x1DC4,
    0x1DC5, 0x1DC6, 0x1DC7, 0x1DC8, 0x1DC9, 0x1DCB, 0x1DCC, 0x1DD1, 0x1DD2, 0x1DD3, 0x1DD4, 0x1DD5,
    0x1DD6, 0x1DD7, 0x1DD8, 0x1DD9, 0x1DDA, 0x1DDB, 0x1DDC, 0x1DDD, 0x1DDE, 0x1DDF, 0x1DE0, 0x1DE1,
    0x1DE2, 0x1DE3, 0x1DE4, 0x1DE5, 0x1DE6, 0x1DFE, 0x20D0, 0x20D1, 0x20D4, 0x20D5, 0x20D6, 0x20D7,
    0x20DB, 0x20DC, 0x20E1, 0x20E7, 0x20E9, 0x20F0, 0x2CEF, 0x2CF0, 0x2CF1, 0x2DE0, 0x2DE1, 0x2DE2,
    0x2DE3, 0x2DE4, 0x2DE5, 0x2DE6, 0x2DE7, 0x2DE8, 0x2DE9, 0x2DEA, 0x2DEB, 0x2DEC, 0x2DED, 0x2DEE,
    0x2DEF, 0x2DF0, 0x2DF1, 0x2DF2, 0x2DF3, 0x2DF4, 0x2DF5, 0x2DF6, 0x2DF7, 0x2DF8, 0x2DF9, 0x2DFA,
    0x2DFB, 0x2DFC, 0x2DFD, 0x2DFE, 0x2DFF, 0xA66F, 0xA67C, 0xA67D, 0xA6F0, 0xA6F1, 0xA8E0, 0xA8E1,
    0xA8E2, 0xA8E3, 0xA8E4, 0xA8E5, 0xA8E6, 0xA8E7, 0xA8E8, 0xA8E9, 0xA8EA, 0xA8EB, 0xA8EC, 0xA8ED,
    0xA8EE, 0xA8EF, 0xA8F0, 0xA8F1, 0xAAB0, 0xAAB2, 0xAAB3, 0xAAB7, 0xAAB8, 0xAABE, 0xAABF, 0xAAC1,
    0xFE20, 0xFE21, 0xFE22, 0xFE23, 0xFE24, 0xFE25, 0xFE26, 0x10A0F, 0x10A38, 0x1D185, 0x1D186, 0x1D187,
    0x1D188, 0x1D189, 0x1D1AA, 0x1D1AB, 0x1D1AC, 0x1D1AD, 0x1D242, 0x1D243, 0x1D244
};
} // namespace

int diacriticIndex(uint32_t ch)
{
    const auto *end = std::end(kDiacritics);
    const auto *it = std::lower_bound(std::begin(kDiacritics), end, ch);
    return it != end && *it == ch ? int(it - std::begin(kDiacritics)) : -1;
}

} // namespace graphics
