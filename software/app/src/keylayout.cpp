#include "keylayout.h"
#include <QSettings>
#include <QString>

namespace kl {
static const uint8_t kShift = 0x02, kAltGr = 0x40;
struct Key { uint8_t usage; char16_t plain, shift, alt; };
static const Key kUs[] = {
    {0x1E, '1', '!', 0}, {0x1F, '2', '@', 0}, {0x20, '3', '#', 0}, {0x21, '4', '$', 0}, {0x22, '5', '%', 0}, {0x23, '6', '^', 0}, {0x24, '7', '&', 0}, {0x25, '8', '*', 0},
    {0x26, '9', '(', 0}, {0x27, '0', ')', 0}, {0x2D, '-', '_', 0}, {0x2E, '=', '+', 0}, {0x2F, '[', '{', 0}, {0x30, ']', '}', 0}, {0x31, '\\', '|', 0}, {0x33, ';', ':', 0},
    {0x34, '\'', '"', 0}, {0x35, '`', '~', 0}, {0x36, ',', '<', 0}, {0x37, '.', '>', 0}, {0x38, '/', '?', 0}};
static const Key kDe[] = {
    {0x1E, '1', '!', 0}, {0x1F, '2', '"', 0xB2}, {0x20, '3', 0xA7, 0xB3}, {0x21, '4', '$', 0}, {0x22, '5', '%', 0}, {0x23, '6', '&', 0}, {0x24, '7', '/', '{'}, {0x25, '8', '(', '['},
    {0x26, '9', ')', ']'}, {0x27, '0', '=', '}'}, {0x2D, 0xDF, '?', '\\'}, {0x2E, 0xB4, '`', 0}, {0x2F, 0xFC, 0xDC, 0}, {0x30, '+', '*', '~'}, {0x31, '#', '\'', 0}, {0x32, '#', '\'', 0},
    {0x33, 0xF6, 0xD6, 0}, {0x34, 0xE4, 0xC4, 0}, {0x35, '^', 0xB0, 0}, {0x36, ',', ';', 0}, {0x37, '.', ':', 0}, {0x38, '-', '_', 0}, {0x64, '<', '>', '|'},
    {0x14, 'q', 'Q', '@'}, {0x08, 'e', 'E', 0x20AC}, {0x10, 'm', 'M', 0xB5}};

static uint8_t swapped(Layout l, uint8_t u) { return l == German && u == 0x1C ? 0x1D : l == German && u == 0x1D ? 0x1C : u; }   // Y and Z

QChar character(Layout l, uint8_t u, bool shift, bool alt)
{
    const auto find = [&](const auto &t) -> char16_t { for (const Key &k : t) if (k.usage == u) return alt ? k.alt : shift ? k.shift : k.plain; return 0; };
    if (const char16_t c = l == German ? find(kDe) : find(kUs)) return QChar(c);
    if (alt || u < 4 || u > 0x1D) return {};
    const char c = char('a' + swapped(l, u) - 4);
    return QChar(shift ? char(c - 32) : c);
}

bool key(Layout l, QChar ch, uint8_t &mods, uint8_t &usage)
{
    const char16_t c = ch.unicode();
    mods = 0;
    static const struct { char16_t c; uint8_t u; } same[] = {{'\n', 0x28}, {'\x1b', 0x29}, {'\b', 0x2A}, {'\t', 0x2B}, {' ', 0x2C}};
    for (const auto &s : same) if (s.c == c) { usage = s.u; return true; }
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
        usage = swapped(l, uint8_t(4 + (c | 32) - 'a'));
        mods = c & 32 ? 0 : kShift;
        return true;
    }
    const auto find = [&](const auto &t) {
        for (const Key &k : t) {
            if (!c || (c != k.plain && c != k.shift && c != k.alt)) continue;
            usage = k.usage;
            mods = c == k.plain ? 0 : c == k.shift ? kShift : kAltGr;
            return true;
        }
        return false;
    };
    return l == German ? find(kDe) : find(kUs);
}

static int mine_ = -1, pc_ = -1;
static void load()
{
    if (mine_ >= 0) return;
    mine_ = QSettings().value("keys/mine").toString() == "de" ? German : US;
    pc_ = QSettings().value("keys/pc").toString() == "de" ? German : US;
}
Layout mine() { load(); return Layout(mine_); }
Layout testPc() { load(); return Layout(pc_); }
void set(Layout m, Layout p)
{
    mine_ = m;
    pc_ = p;
    QSettings().setValue("keys/mine", m == German ? "de" : "us");
    QSettings().setValue("keys/pc", p == German ? "de" : "us");
}
}
