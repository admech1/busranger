#include "fatimage.h"
#include "bootcode.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <ctime>
namespace fs = std::filesystem;

namespace {
uint32_t g16(const uint8_t *p) { return p[0] | p[1] << 8; }
uint32_t g32(const uint8_t *p) { return g16(p) | g16(p + 2) << 16; }
void p16(uint8_t *p, uint32_t v) { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); }
void p32(uint8_t *p, uint32_t v) { p16(p, v); p16(p + 2, v >> 16); }

uint32_t stampOf(const std::tm &t)                                // date << 16 | time
{
    const int y = std::clamp(t.tm_year - 80, 0, 127);
    return uint32_t(y << 9 | (t.tm_mon + 1) << 5 | t.tm_mday) << 16 | uint32_t(t.tm_hour << 11 | t.tm_min << 5 | t.tm_sec / 2);
}
uint32_t stampFrom(std::time_t t)
{
    std::tm r{};
#ifdef _WIN32
    if (localtime_s(&r, &t)) return 0x00210000;
#else
    if (!localtime_r(&t, &r)) return 0x00210000;
#endif
    return stampOf(r);
}
uint32_t stampOfFile(const fs::path &p)
{
    std::error_code ec;
    const auto w = fs::last_write_time(p, ec);
    if (ec) return stampFrom(std::time(nullptr));
    const auto s = std::chrono::duration_cast<std::chrono::seconds>(w - fs::file_time_type::clock::now()).count();
    return stampFrom(std::time(nullptr) + std::time_t(s));
}

std::vector<uint32_t> utf32(const std::string &s)
{
    std::vector<uint32_t> o;
    for (size_t i = 0; i < s.size();) {
        const uint8_t c = uint8_t(s[i]);
        int n = c < 0x80 ? 1 : c >> 5 == 6 ? 2 : c >> 4 == 14 ? 3 : c >> 3 == 30 ? 4 : 0;
        if (!n || i + size_t(n) > s.size()) { o.push_back('_'); i++; continue; }
        uint32_t v = n == 1 ? c : c & (0xFFu >> (n + 1));
        for (int k = 1; k < n; k++) v = v << 6 | (uint8_t(s[i + size_t(k)]) & 0x3Fu);
        o.push_back(v); i += size_t(n);
    }
    return o;
}
void put8(std::string &s, uint32_t c)
{
    if (c < 0x80) s += char(c);
    else if (c < 0x800) { s += char(0xC0 | c >> 6); s += char(0x80 | (c & 63)); }
    else if (c < 0x10000) { s += char(0xE0 | c >> 12); s += char(0x80 | (c >> 6 & 63)); s += char(0x80 | (c & 63)); }
    else { s += char(0xF0 | c >> 18); s += char(0x80 | (c >> 12 & 63)); s += char(0x80 | (c >> 6 & 63)); s += char(0x80 | (c & 63)); }
}
// Code page 437, upper half: what the names on old disks mean
const uint16_t cp437[128] = {
    0xC7,0xFC,0xE9,0xE2,0xE4,0xE0,0xE5,0xE7,0xEA,0xEB,0xE8,0xEF,0xEE,0xEC,0xC4,0xC5,0xC9,0xE6,0xC6,0xF4,0xF6,0xF2,0xFB,0xF9,0xFF,0xD6,0xDC,0xA2,0xA3,0xA5,0x20A7,0x192,
    0xE1,0xED,0xF3,0xFA,0xF1,0xD1,0xAA,0xBA,0xBF,0x2310,0xAC,0xBD,0xBC,0xA1,0xAB,0xBB,0x2591,0x2592,0x2593,0x2502,0x2524,0x2561,0x2562,0x2556,0x2555,0x2563,0x2551,0x2557,0x255D,0x255C,0x255B,0x2510,
    0x2514,0x2534,0x252C,0x251C,0x2500,0x253C,0x255E,0x255F,0x255A,0x2554,0x2569,0x2566,0x2560,0x2550,0x256C,0x2567,0x2568,0x2564,0x2565,0x2559,0x2558,0x2552,0x2553,0x256B,0x256A,0x2518,0x250C,0x2588,0x2584,0x258C,0x2590,0x2580,
    0x3B1,0xDF,0x393,0x3C0,0x3A3,0x3C3,0xB5,0x3C4,0x3A6,0x398,0x3A9,0x3B4,0x221E,0x3C6,0x3B5,0x2229,0x2261,0xB1,0x2265,0x2264,0x2320,0x2321,0xF7,0x2248,0xB0,0x2219,0xB7,0x221A,0x207F,0xB2,0x25A0,0xA0};

uint8_t dosChar(uint32_t c)                                       // 0 = not possible in a DOS name
{
    if (c >= 'a' && c <= 'z') c -= 32;
    if (c < 0x80) return (c > 32 && c != 127 && !std::strchr("\"*+,./:;<=>?[\\]|", int(c))) ? uint8_t(c) : 0;
    if (c == 0xE4) c = 0xC4; else if (c == 0xF6) c = 0xD6; else if (c == 0xFC) c = 0xDC;          // umlauts in capitals
    for (int i = 0; i < 128; i++) if (cp437[i] == c) return uint8_t(128 + i);
    return 0;
}
// 8.3 name with spaces; exact = the name itself fits (apart from small letters)
bool dosName(const std::string &name, uint8_t out[11])
{
    std::memset(out, ' ', 11);
    const auto u = utf32(name);
    size_t dot = u.size();
    for (size_t i = u.size(); i-- > 1;) if (u[i] == '.') { dot = i; break; }
    bool exact = true;
    int n = 0;
    for (size_t i = 0; i < dot; i++) {
        const uint8_t c = dosChar(u[i]);
        if (u[i] == ' ' || u[i] == '.') { exact = false; continue; }
        if (n == 8) { exact = false; break; }
        out[n++] = c ? c : '_';
        if (!c) exact = false;
    }
    if (!n) { out[n++] = '_'; exact = false; }
    int e = 0;
    for (size_t i = dot + 1; i < u.size(); i++) {
        const uint8_t c = dosChar(u[i]);
        if (u[i] == ' ') { exact = false; continue; }
        if (e == 3) { exact = false; break; }
        out[8 + e++] = c ? c : '_';
        if (!c) exact = false;
    }
    if (dot + 1 == u.size()) exact = false;
    return exact;
}
std::string shown(const uint8_t *n)
{
    std::string s;
    const auto part = [&s](const uint8_t *p, int len) {
        while (len && p[len - 1] == ' ') len--;
        for (int i = 0; i < len; i++) put8(s, p[i] < 128 ? (p[i] < 32 ? '_' : p[i]) : cp437[p[i] - 128]);
    };
    uint8_t b[11];
    std::memcpy(b, n, 11);
    if (b[0] == 5) b[0] = 0xE5;
    part(b, 8);
    if (b[8] != ' ' || b[9] != ' ' || b[10] != ' ') { s += '.'; part(b + 8, 3); }
    return s;
}
uint8_t lfnSum(const uint8_t *n) { uint8_t s = 0; for (int i = 0; i < 11; i++) s = uint8_t((s << 7 | s >> 1) + n[i]); return s; }
const int kLfn[13] = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};
bool same(const std::string &a, const std::string &b)             // without regard to capitals (ASCII)
{
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return (x >= 'a' && x <= 'z' ? x - 32 : x) == (y >= 'a' && y <= 'z' ? y - 32 : y); });
}
std::string u8name(const fs::path &p) { const auto s = p.filename().u8string(); return std::string(s.begin(), s.end()); }
fs::path fromU8(const std::string &s) { return fs::u8path(s); }
}

bool FatFormat::floppy(uint32_t kb, FatFormat &f)
{
    static const uint32_t t[][4] = {{160, 40, 1, 8}, {180, 40, 1, 9}, {320, 40, 2, 8}, {360, 40, 2, 9}, {720, 80, 2, 9}, {1200, 80, 2, 15}, {1440, 80, 2, 18}, {2880, 80, 2, 36}};
    for (const auto &g : t) if (g[0] == kb) { f.hard = false; f.cyls = g[1]; f.heads = g[2]; f.spt = g[3]; return true; }
    return false;
}
FatFormat FatFormat::disk(uint32_t mb)
{
    FatFormat f;
    f.hard = true; f.heads = 16; f.spt = 63;
    f.cyls = std::clamp<uint32_t>(uint32_t((uint64_t(mb) * 1048576 + 516095) / 516096), 10, 1024);
    return f;
}

// ---------------------------------------------------------------- making an empty image
bool FatImage::create(const fs::path &file, const FatFormat &g, std::string &err)
{
    const uint32_t total = uint32_t(g.bytes() / 512), part = g.hard ? g.spt : 0, n = total - part;
    uint32_t spc, ents, media, fatSec;
    bool f16 = false;
    if (g.hard) {
        media = 0xF8; ents = 512;
        spc = n < 32680 ? 8 : 4;                                  // under 16 MB: FAT12 with 4 KB, as DOS makes it
        f16 = n >= 32680;
        while (f16 && n / spc > 65500) spc *= 2;
    } else {
        const uint32_t kb = total / 2;
        spc = kb == 1200 || kb == 1440 || kb == 160 || kb == 180 ? 1 : 2;
        ents = kb <= 180 ? 64 : kb <= 720 ? 112 : kb == 2880 ? 240 : 224;
        media = kb == 160 ? 0xFE : kb == 180 ? 0xFC : kb == 320 ? 0xFF : kb == 360 ? 0xFD : kb == 1440 || kb == 2880 ? 0xF0 : 0xF9;
    }
    fatSec = 1;
    for (;;) {                                                    // the size of the FAT depends on the clusters it leaves
        const uint32_t cl = (n - 1 - 2 * fatSec - ents / 16) / spc, need = ((f16 ? (cl + 2) * 2 : ((cl + 2) * 3 + 1) / 2) + 511) / 512;
        if (need <= fatSec) break;
        fatSec = need;
    }
    std::error_code ec;
    {
        std::ofstream o(file, std::ios::binary | std::ios::trunc);
        if (!o) { err = "the file cannot be written"; return false; }
    }
    fs::resize_file(file, g.bytes(), ec);                         // zeros
    if (ec) { err = "not enough room on this computer's disk for the image"; return false; }
    std::fstream o(file, std::ios::binary | std::ios::in | std::ios::out);
    const auto put = [&o](uint32_t lba, const std::vector<uint8_t> &d) { o.seekp(std::streamoff(lba) * 512); o.write(reinterpret_cast<const char *>(d.data()), std::streamsize(d.size())); };
    uint32_t serial = uint32_t(std::time(nullptr)) * 2654435761u;
    std::vector<uint8_t> b(512);
    // Start code for both: print the text behind it, wait for a key, start again (INT 19h)
    const auto code = [](std::vector<uint8_t> &s, size_t at, const char *text) {
        const uint8_t c[] = {0xFA, 0x31, 0xC0, 0x8E, 0xD8, 0x8E, 0xD0, 0xBC, 0x00, 0x7C, 0xFB, 0xBE, 0, 0, 0xFC, 0xAC, 0x08, 0xC0, 0x74, 0x09, 0xB4, 0x0E, 0xBB, 0x07, 0x00, 0xCD, 0x10, 0xEB, 0xF2,
                             0x31, 0xC0, 0xCD, 0x16, 0xCD, 0x19};
        std::memcpy(&s[at], c, sizeof c);
        p16(&s[at + 12], uint32_t(0x7C00 + at + sizeof c));
        std::memcpy(&s[at + sizeof c], text, std::strlen(text) + 1);
    };
    if (g.hard) {
        code(b, 0, "This hard disk image has no operating system yet.\r\nStart from a DOS floppy, then SYS C: and FDISK /MBR. Press a key.\r\n");
        p32(&b[440], serial);
        uint8_t *e = &b[446];
        const auto chs = [&g](uint8_t *p, uint32_t lba) {
            const uint32_t c = std::min(lba / (g.heads * g.spt), 1023u);
            p[0] = uint8_t(lba / g.spt % g.heads); p[1] = uint8_t(lba % g.spt + 1) | uint8_t(c >> 2 & 0xC0); p[2] = uint8_t(c);
        };
        e[0] = 0x80; chs(e + 1, part); e[4] = !f16 ? 1 : n < 65536 ? 4 : 6; chs(e + 5, total - 1);
        p32(e + 8, part); p32(e + 12, n);
        b[510] = 0x55; b[511] = 0xAA;
        put(0, b);
    }
    uint8_t label[11];
    std::memset(label, ' ', 11);
    int ln = 0;
    for (uint32_t c : utf32(g.label)) { if (ln == 11) break; const uint8_t d = c == ' ' ? ' ' : dosChar(c); label[ln++] = d ? d : '_'; }
    std::fill(b.begin(), b.end(), uint8_t(0));
    b[0] = 0xEB; b[1] = 0x3C; b[2] = 0x90;
    std::memcpy(&b[3], "MSDOS5.0", 8);                            // DOS trusts the values below only with a name it knows
    p16(&b[11], 512); b[13] = uint8_t(spc); p16(&b[14], 1); b[16] = 2; p16(&b[17], ents); p16(&b[19], n < 65536 ? n : 0); b[21] = uint8_t(media); p16(&b[22], fatSec);
    p16(&b[24], g.spt); p16(&b[26], g.heads); p32(&b[28], part); p32(&b[32], n < 65536 ? 0 : n);
    b[36] = g.hard ? 0x80 : 0; b[38] = 0x29; p32(&b[39], serial);
    std::memcpy(&b[43], ln ? reinterpret_cast<const char *>(label) : "NO NAME    ", 11);
    std::memcpy(&b[54], f16 ? "FAT16   " : "FAT12   ", 8);
    code(b, 62, "Not a system disk. Put in a system disk and press a key.\r\n");
    b[510] = 0x55; b[511] = 0xAA;
    put(part, b);
    std::fill(b.begin(), b.end(), uint8_t(0));
    b[0] = uint8_t(media); b[1] = b[2] = 0xFF;
    if (f16) b[3] = 0xFF;
    put(part + 1, b); put(part + 1 + fatSec, b);
    if (ln) {
        std::fill(b.begin(), b.end(), uint8_t(0));
        std::memcpy(&b[0], label, 11);
        b[11] = 8;
        const uint32_t s = stampFrom(std::time(nullptr));
        p16(&b[22], s); p16(&b[24], s >> 16);
        put(part + 1 + 2 * fatSec, b);
    }
    o.flush();
    if (!o) { err = "the image could not be written"; return false; }
    return true;
}

// ---------------------------------------------------------------- opening
bool FatImage::rd(uint32_t lba, void *d, uint32_t n) { f_.clear(); f_.seekg(std::streamoff(lba) * 512); f_.read(static_cast<char *>(d), std::streamsize(n) * 512); return bool(f_); }
bool FatImage::wr(uint32_t lba, const void *d, uint32_t n) { f_.clear(); f_.seekp(std::streamoff(lba) * 512); f_.write(static_cast<const char *>(d), std::streamsize(n) * 512); return bool(f_); }
void FatImage::close() { if (f_.is_open()) f_.close(); part_ = 0; clusters_ = 0; fat_.clear(); dirty_.clear(); write_ = false; }

bool FatImage::open(const fs::path &file, bool write, std::string &err)
{
    close();
    std::error_code ec;
    const uint64_t size = fs::file_size(file, ec);
    if (ec) { err = "the file cannot be read"; return false; }
    f_.open(file, write ? std::ios::binary | std::ios::in | std::ios::out : std::ios::binary | std::ios::in);
    if (!f_.is_open()) { err = write ? "the file cannot be opened for writing" : "the file cannot be opened"; return false; }
    write_ = write;
    const auto bad = [&](const char *t) { err = t; close(); return false; };
    uint8_t b[512];
    if (size < 512 * 64 || !rd(0, b)) return bad("this is not a disk image");
    const auto isBoot = [](const uint8_t *s) {
        return (s[0] == 0xEB || s[0] == 0xE9) && g16(s + 11) == 512 && s[13] && !(s[13] & (s[13] - 1)) && g16(s + 14) && (s[16] == 1 || s[16] == 2) && g16(s + 22) && g16(s + 17) && s[21] >= 0xF0;
    };
    uint8_t med[3] = {0, 0, 0};
    if (!isBoot(b)) {
        if (b[510] == 0x55 && b[511] == 0xAA) {
            bool known = false, fat32 = false;
            for (int i = 0; i < 4 && !known; i++) {
                const uint8_t *e = b + 446 + 16 * i;
                if (e[4] == 1 || e[4] == 4 || e[4] == 6 || e[4] == 14) { known = true; part_ = g32(e + 8); }
                else if (e[4] == 11 || e[4] == 12) fat32 = true;
            }
            if (!known) return bad(fat32 ? "this image uses FAT32 (Windows 95 B and later), which this window cannot read" : "no DOS partition was found in this image");
            if (!part_ || uint64_t(part_) * 512 >= size || !rd(part_, b) || !isBoot(b)) return bad("the DOS partition in this image is not formatted, or damaged");
        } else {                                                  // DOS 1.x floppies have no table: the first FAT byte tells
            uint8_t f1[512];
            FatFormat g;
            if (size > 2949120 || !rd(1, f1) || f1[1] != 0xFF || f1[2] != 0xFF || f1[0] < 0xF0 || !FatFormat::floppy(uint32_t(size / 1024), g) || size > 368640)
                return bad("this image has no DOS file system");
            std::memcpy(med, f1, 3);
        }
    }
    uint32_t total;
    if (med[0]) {
        const uint32_t kb = uint32_t(size / 1024);
        spc_ = kb >= 320 ? 2 : 1; fatStart_ = 1; fats_ = 2; rootEnts_ = kb >= 320 ? 112 : 64; fatSize_ = kb == 160 || kb == 320 ? 1 : 2; total = uint32_t(size / 512);
    } else {
        spc_ = b[13]; fatStart_ = part_ + g16(b + 14); fats_ = b[16]; rootEnts_ = g16(b + 17); fatSize_ = g16(b + 22);
        total = g16(b + 19) ? g16(b + 19) : g32(b + 32);
    }
    root_ = fatStart_ + fats_ * fatSize_;
    data_ = root_ + (rootEnts_ + 15) / 16;
    if (!total || uint64_t(part_) + total > size / 512 || part_ + total <= data_) return bad("the image is shorter than its file system says: it is incomplete");
    clusters_ = (part_ + total - data_) / spc_;
    bits_ = clusters_ < 4085 ? 12 : 16;
    clusters_ = std::min(clusters_, uint32_t(uint64_t(fatSize_) * 512 * 8 / uint32_t(bits_)) - 2);
    if (clusters_ > 65524) return bad("this image uses FAT32, which this window cannot read");
    fat_.resize(size_t(fatSize_) * 512);
    dirty_.assign(fatSize_, false);
    if (!rd(fatStart_, fat_.data(), fatSize_)) return bad("the image cannot be read");
    return true;
}

// ---------------------------------------------------------------- the FAT
uint32_t FatImage::fat(uint32_t c) const
{
    if (bits_ == 16) return g16(&fat_[c * 2]);
    const uint32_t v = g16(&fat_[c * 3 / 2]);
    return c & 1 ? v >> 4 : v & 0xFFF;
}
void FatImage::setFat(uint32_t c, uint32_t v)
{
    const uint32_t o = bits_ == 16 ? c * 2 : c * 3 / 2;
    if (bits_ == 16) p16(&fat_[o], v);
    else p16(&fat_[o], c & 1 ? (g16(&fat_[o]) & 15) | (v & 0xFFF) << 4 : (g16(&fat_[o]) & 0xF000) | (v & 0xFFF));
    dirty_[o / 512] = dirty_[(o + 1) / 512] = true;
}
uint64_t FatImage::freeBytes() const
{
    uint64_t n = 0;
    for (uint32_t c = 2; c < clusters_ + 2; c++) n += !fat(c);
    return n * spc_ * 512;
}
bool FatImage::chain(uint32_t c, std::vector<uint32_t> &out) const
{
    out.clear();
    while (c >= 2 && c < clusters_ + 2) {
        if (out.size() > clusters_) return false;                 // a loop
        out.push_back(c);
        c = fat(c);
        if (last(c)) return true;
    }
    return false;
}
bool FatImage::alloc(uint32_t n, std::vector<uint32_t> &out)
{
    out.clear();
    for (uint32_t c = 2; c < clusters_ + 2 && out.size() < n; c++) if (!fat(c)) out.push_back(c);
    if (out.size() < n) return false;
    for (uint32_t i = 0; i < n; i++) setFat(out[i], i + 1 < n ? out[i + 1] : 0xFFFF);
    return true;
}
void FatImage::release(uint32_t c)
{
    for (uint32_t k = 0; k <= clusters_ && c >= 2 && c < clusters_ + 2; k++) { const uint32_t nx = fat(c); setFat(c, 0); if (last(nx)) break; c = nx; }
}
bool FatImage::flush(std::string &err)
{
    for (uint32_t i = 0; i < fatSize_; i++) {
        if (!dirty_[i]) continue;
        for (uint32_t k = 0; k < fats_; k++) if (!wr(fatStart_ + k * fatSize_ + i, &fat_[size_t(i) * 512])) { err = "writing the image failed"; return false; }
        dirty_[i] = false;
    }
    f_.flush();
    if (!f_) { err = "writing the image failed"; return false; }
    return true;
}

// ---------------------------------------------------------------- folders
bool FatImage::folderSectors(uint32_t folder, std::vector<uint32_t> &out) const
{
    out.clear();
    if (folder == Root) { for (uint32_t i = root_; i < data_; i++) out.push_back(i); return true; }
    std::vector<uint32_t> cl;
    if (!chain(folder, cl)) return false;
    for (uint32_t c : cl) for (uint32_t i = 0; i < spc_; i++) out.push_back(sectorOf(c) + i);
    return true;
}
bool FatImage::load(uint32_t folder, std::vector<uint8_t> &raw, std::vector<uint32_t> &secs, std::string &err)
{
    if (!folderSectors(folder, secs)) { err = "a folder in this image is damaged"; return false; }
    raw.resize(secs.size() * 512);
    for (size_t i = 0; i < secs.size(); i++) if (!rd(secs[i], &raw[i * 512])) { err = "the image cannot be read"; return false; }
    return true;
}
bool FatImage::store(const std::vector<uint8_t> &raw, const std::vector<uint32_t> &secs, uint32_t first, uint32_t count)
{
    for (uint32_t i = first / 16; i <= (first + count - 1) / 16; i++) if (!wr(secs[i], &raw[size_t(i) * 512])) return false;
    return true;
}
bool FatImage::list(uint32_t folder, std::vector<FatEntry> &out, std::string &err)
{
    out.clear();
    std::vector<uint8_t> raw;
    std::vector<uint32_t> secs;
    if (!load(folder, raw, secs, err)) return false;
    uint16_t lfn[260];
    int left = 0, parts = 0;
    uint8_t sum = 0;
    for (uint32_t i = 0; i < raw.size() / 32; i++) {
        const uint8_t *e = &raw[size_t(i) * 32];
        if (!e[0]) break;
        if (e[0] == 0xE5) { left = parts = 0; continue; }
        if ((e[11] & 63) == 15) {
            const int n = e[0] & 31;
            if (e[0] & 0x40 && n && n <= 20) { left = parts = n; sum = e[13]; std::fill(std::begin(lfn), std::end(lfn), uint16_t(0)); }
            else if (n != left || e[13] != sum) { left = parts = 0; continue; }
            if (left) { for (int k = 0; k < 13; k++) lfn[(left - 1) * 13 + k] = uint16_t(g16(e + kLfn[k])); left--; }
            continue;
        }
        const bool haveLong = parts && !left && lfnSum(e) == sum;
        const int np = haveLong ? parts : 0;
        left = parts = 0;
        if (e[11] & 8 || e[0] == '.') continue;
        FatEntry x;
        x.dosName = shown(e);
        if (haveLong) {
            for (int k = 0; k < np * 13 && lfn[k] && lfn[k] != 0xFFFF; k++) {
                uint32_t c = lfn[k];
                if (c >> 10 == 0x36 && k + 1 < np * 13 && lfn[k + 1] >> 10 == 0x37) c = 0x10000 + ((c & 1023) << 10 | (lfn[++k] & 1023));
                else if (c >> 11 == 0x1B) c = '_';
                put8(x.name, c);
            }
        }
        if (x.name.empty()) x.name = x.dosName;
        x.attr = e[11]; x.dir = e[11] & 16; x.cluster = g16(e + 26); x.size = x.dir ? 0 : g32(e + 28); x.time = uint16_t(g16(e + 22)); x.date = uint16_t(g16(e + 24));
        x.slots = uint32_t(np) + 1; x.slot = i - uint32_t(np);
        out.push_back(x);
    }
    return true;
}
std::string FatImage::label()
{
    std::vector<uint8_t> raw;
    std::vector<uint32_t> secs;
    std::string e;
    if (!isOpen() || !load(Root, raw, secs, e)) return {};
    for (size_t i = 0; i + 32 <= raw.size() && raw[i]; i += 32)
        if (raw[i] != 0xE5 && (raw[i + 11] & 0x18) == 8 && (raw[i + 11] & 63) != 15) {
            std::string s;
            for (int k = 0; k < 11; k++) put8(s, raw[i + size_t(k)] < 128 ? raw[i + size_t(k)] : cp437[raw[i + size_t(k)] - 128]);
            while (!s.empty() && s.back() == ' ') s.pop_back();
            return s;
        }
    return {};
}
bool FatImage::find(uint32_t folder, const std::string &name, FatEntry &e, bool &found, std::string &err)
{
    std::vector<FatEntry> l;
    found = false;
    if (!list(folder, l, err)) return false;
    for (const auto &x : l) if (same(x.name, name)) { e = x; found = true; return true; }
    uint8_t d[11];
    if (dosName(name, d)) { const std::string s = shown(d); for (const auto &x : l) if (same(x.dosName, s)) { e = x; found = true; return true; } }
    return true;
}

bool FatImage::addEntry(uint32_t folder, const std::string &name, bool longNames, uint8_t attr, uint32_t cluster, uint32_t size, uint32_t stamp, std::string &err)
{
    std::vector<uint8_t> raw;
    std::vector<uint32_t> secs;
    if (!load(folder, raw, secs, err)) return false;
    uint8_t d[11];
    const bool exact = dosName(name, d);
    const auto taken = [&raw](const uint8_t *n) {
        for (size_t i = 0; i + 32 <= raw.size() && raw[i]; i += 32) if (raw[i] != 0xE5 && !(raw[i + 11] & 8) && !std::memcmp(&raw[i], n, 11)) return true;
        return false;
    };
    if (!exact || taken(d)) {                                     // LONGNA~1.TXT
        uint8_t base[11];
        std::memcpy(base, d, 11);
        int n = 1;
        for (; n < 100000; n++) {
            const std::string t = "~" + std::to_string(n);
            int len = 8;
            while (len > 1 && base[len - 1] == ' ') len--;
            const int at = std::min(len, 8 - int(t.size()));
            std::memcpy(d, base, 11);
            for (int k = at; k < 8; k++) d[k] = ' ';
            std::memcpy(d + at, t.data(), t.size());
            if (!taken(d)) break;
        }
        if (n == 100000) { err = "too many names of this kind in one folder"; return false; }
    }
    if (d[0] == 0xE5) d[0] = 5;
    std::vector<uint16_t> w;
    if (longNames && shown(d) != name) for (uint32_t c : utf32(name)) { if (c >= 0x10000) { w.push_back(uint16_t(0xD7C0 + (c >> 10))); w.push_back(uint16_t(0xDC00 | (c & 1023))); } else w.push_back(uint16_t(c)); }
    if (w.size() > 255) w.clear();
    const uint32_t parts = uint32_t((w.size() + 12) / 13), need = parts + 1;
    uint32_t at = 0, run = 0;
    bool end = false;
    const auto search = [&] {
        for (; at + run < raw.size() / 32 && run < need;) {
            const uint8_t c = raw[size_t(at + run) * 32];
            if (!c) end = true;
            if (end || c == 0xE5) run++; else { at += run + 1; run = 0; }
        }
    };
    search();
    if (run < need && folder == Root) { err = "the main folder of this disk is full (" + std::to_string(rootEnts_) + " entries). Put the files into a folder"; return false; }
    while (run < need) {                                          // one more cluster for this folder
        std::vector<uint32_t> cl, more;
        if (!chain(folder, cl)) { err = "a folder in this image is damaged"; return false; }
        if (!alloc(1, more)) { err = "the disk is full"; return false; }
        setFat(cl.back(), more[0]);
        const std::vector<uint8_t> z(size_t(spc_) * 512);
        if (!wr(sectorOf(more[0]), z.data(), spc_)) { err = "writing the image failed"; return false; }
        for (uint32_t i = 0; i < spc_; i++) secs.push_back(sectorOf(more[0]) + i);
        raw.resize(raw.size() + z.size());
        search();
    }
    for (uint32_t k = 0; k < parts; k++) {
        uint8_t *e = &raw[size_t(at + k) * 32];
        const uint32_t n = parts - k;
        std::memset(e, 0, 32);
        e[0] = uint8_t(n | (k ? 0 : 0x40)); e[11] = 15; e[13] = lfnSum(d);
        for (uint32_t c = 0; c < 13; c++) { const size_t i = (n - 1) * 13 + c; p16(e + kLfn[c], i < w.size() ? w[i] : i == w.size() ? 0 : 0xFFFF); }
    }
    uint8_t *e = &raw[size_t(at + parts) * 32];
    std::memset(e, 0, 32);
    std::memcpy(e, d, 11);
    e[11] = attr; p16(e + 22, stamp); p16(e + 24, stamp >> 16); p16(e + 26, cluster); p32(e + 28, size);
    if (!store(raw, secs, at, need)) { err = "writing the image failed"; return false; }
    return true;
}

// ---------------------------------------------------------------- files in
bool FatImage::add(uint32_t folder, const fs::path &from, const std::string &name, bool longNames, std::string &err)
{
    if (!write_) { err = "the image is write protected"; return false; }
    std::error_code ec;
    const uint64_t size = fs::file_size(from, ec);
    std::ifstream in(from, std::ios::binary);
    if (ec || !in) { err = u8name(from) + ": cannot be read"; return false; }
    FatEntry old;
    bool have;
    if (!find(folder, name, old, have, err)) return false;
    if (have && old.dir) { err = name + ": a folder with this name is already there"; return false; }
    const uint32_t cb = spc_ * 512;
    std::vector<uint32_t> oc;
    if (have && old.cluster) chain(old.cluster, oc);
    if (size > freeBytes() + uint64_t(oc.size()) * cb || size > 0x7FFFFFFF) { err = name + ": does not fit, the disk is full"; return false; }
    if (have && !remove(folder, old, err)) return false;
    std::vector<uint32_t> cl;
    if (!alloc(uint32_t((size + cb - 1) / cb), cl)) { err = name + ": does not fit, the disk is full"; return false; }
    std::vector<uint8_t> buf(cb);
    uint64_t left = size;
    for (uint32_t c : cl) {
        const uint32_t n = uint32_t(std::min<uint64_t>(left, cb));
        std::fill(buf.begin(), buf.end(), uint8_t(0));
        in.read(reinterpret_cast<char *>(buf.data()), n);
        if (uint32_t(in.gcount()) != n || !wr(sectorOf(c), buf.data(), spc_)) { release(cl[0]); std::string e; flush(e); err = name + ": copying failed"; return false; }
        left -= n;
    }
    if (!addEntry(folder, name, longNames, 0x20, cl.empty() ? 0 : cl[0], uint32_t(size), stampOfFile(from), err)) { if (!cl.empty()) release(cl[0]); std::string e; flush(e); return false; }
    return flush(err);
}
bool FatImage::makeFolder(uint32_t folder, const std::string &name, bool longNames, uint32_t &made, std::string &err)
{
    if (!write_) { err = "the image is write protected"; return false; }
    FatEntry old;
    bool have;
    if (!find(folder, name, old, have, err)) return false;
    if (have) { if (!old.dir) { err = name + ": a file with this name is already there"; return false; } made = old.cluster; return true; }
    std::vector<uint32_t> cl;
    if (!alloc(1, cl)) { err = "the disk is full"; return false; }
    made = cl[0];
    std::vector<uint8_t> b(size_t(spc_) * 512);
    const uint32_t st = stampFrom(std::time(nullptr));
    for (int i = 0; i < 2; i++) {
        uint8_t *e = &b[size_t(i) * 32];
        std::memset(e, ' ', 11);
        e[0] = '.'; if (i) e[1] = '.';
        e[11] = 16; p16(e + 22, st); p16(e + 24, st >> 16); p16(e + 26, i ? folder : made);
    }
    if (!wr(sectorOf(made), b.data(), spc_)) { err = "writing the image failed"; return false; }
    if (!addEntry(folder, name, longNames, 16, made, 0, st, err)) { release(made); std::string e; flush(e); return false; }
    return flush(err);
}
uint64_t FatImage::needs(const fs::path &from) const
{
    std::error_code ec;
    const uint64_t cb = uint64_t(spc_) * 512;
    if (!fs::is_directory(from, ec)) { const uint64_t s = fs::file_size(from, ec); return ec ? 0 : (s + cb - 1) / cb * cb; }
    uint64_t n = cb, k = 0;
    for (fs::directory_iterator i(from, fs::directory_options::skip_permission_denied, ec), end; !ec && i != end; i.increment(ec)) { std::error_code e2; if (!fs::is_symlink(i->path(), e2)) n += needs(i->path()); k++; }
    return n + k * 32 / cb * cb;
}
bool FatImage::addTree(uint32_t folder, const fs::path &from, const std::string &name, bool longNames, std::string &err)
{
    std::error_code ec;
    if (fs::is_symlink(from, ec)) return true;                    // links are left out: they could lead round in a circle
    if (!fs::is_directory(from, ec)) return add(folder, from, name, longNames, err);
    uint32_t sub = folder;
    if (!name.empty() && !makeFolder(folder, name, longNames, sub, err)) return false;       // no name: the contents go straight into the folder
    std::vector<fs::path> l;
    for (fs::directory_iterator i(from, ec), end; !ec && i != end; i.increment(ec)) l.push_back(i->path());
    if (ec) { err = u8name(from) + ": cannot be read"; return false; }
    std::sort(l.begin(), l.end());
    for (const auto &p : l) if (!addTree(sub, p, u8name(p), longNames, err)) return false;
    return true;
}
bool FatImage::walkRemove(uint32_t folder, const FatEntry &e, int depth, std::string &err)
{
    if (e.dir && e.cluster) {
        if (depth > 40) { err = "a folder in this image is damaged"; return false; }
        std::vector<FatEntry> l;
        if (!list(e.cluster, l, err)) return false;
        for (const auto &x : l) if (!walkRemove(e.cluster, x, depth + 1, err)) return false;
    }
    std::vector<uint8_t> raw;
    std::vector<uint32_t> secs;
    if (!load(folder, raw, secs, err)) return false;
    for (uint32_t i = 0; i < e.slots; i++) raw[size_t(e.slot + i) * 32] = 0xE5;
    if (!store(raw, secs, e.slot, e.slots)) { err = "writing the image failed"; return false; }
    release(e.cluster);
    return true;
}
bool FatImage::remove(uint32_t folder, const FatEntry &e, std::string &err)
{
    if (!write_) { err = "the image is write protected"; return false; }
    const bool ok = walkRemove(folder, e, 0, err);
    std::string e2;
    return flush(ok ? err : e2) && ok;
}

// ---------------------------------------------------------------- files out
bool FatImage::read(const FatEntry &e, std::vector<uint8_t> &out, std::string &err)
{
    out.clear();
    if (!e.size) return true;
    std::vector<uint32_t> cl;
    const uint32_t cb = spc_ * 512;
    if (!chain(e.cluster, cl) || uint64_t(cl.size()) * cb < e.size) { err = e.name + ": damaged in this image"; return false; }
    out.resize(size_t((e.size + cb - 1) / cb) * cb);
    for (size_t i = 0; i * cb < e.size; i++) if (!rd(sectorOf(cl[i]), &out[i * cb], spc_)) { err = "the image cannot be read"; return false; }
    out.resize(e.size);
    return true;
}
bool FatImage::read(const FatEntry &e, const fs::path &to, std::string &err)
{
    std::vector<uint8_t> d;
    if (!read(e, d, err)) return false;
    std::ofstream o(to, std::ios::binary | std::ios::trunc);
    o.write(reinterpret_cast<const char *>(d.data()), std::streamsize(d.size()));
    o.close();
    if (!o) { err = e.name + ": cannot be written here"; return false; }
    return true;
}
std::string FatImage::safeName(const std::string &name)
{
    std::string s;
    for (char c : name) s += uint8_t(c) < 32 || std::strchr("/\\:*?\"<>|", c) ? '_' : c;
    while (!s.empty() && (s.back() == '.' || s.back() == ' ')) s.pop_back();
    if (s.empty()) return "_";
    const std::string b = s.substr(0, s.find('.'));
    for (const char *r : {"CON", "PRN", "AUX", "NUL", "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7", "COM8", "COM9", "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"})
        if (same(b, r)) return "_" + s;                           // names Windows keeps for itself
    return s;
}
bool FatImage::walkOut(const FatEntry &e, const fs::path &folder, int depth, std::string &err)
{
    const fs::path to = folder / fromU8(safeName(e.name));
    std::error_code ec;
    if (!e.dir) {
        if (fs::exists(to, ec)) { err = e.name + ": is already there and was not replaced"; return false; }
        return read(e, to, err);
    }
    if (depth > 40) { err = "a folder in this image is damaged"; return false; }
    fs::create_directory(to, ec);
    if (!fs::is_directory(to, ec)) { err = e.name + ": the folder cannot be made here"; return false; }
    std::vector<FatEntry> l;
    if (!list(e.cluster, l, err)) return false;
    for (const auto &x : l) if (!walkOut(x, to, depth + 1, err)) return false;
    return true;
}
bool FatImage::extractTree(const FatEntry &e, const fs::path &toFolder, std::string &err) { return walkOut(e, toFolder, 0, err); }

// ---------------------------------------------------------------- starting from it
bool FatImage::makeBootable(std::string &err)
{
    if (!write_) { err = "the image is not open for writing"; return false; }
    FatEntry e;
    bool found = false;
    if (!find(Root, "KERNEL.SYS", e, found, err)) return false;
    if (!found || e.dir || !e.size) {
        FatEntry ms;
        bool dos = false;
        std::string x;
        if ((find(Root, "IO.SYS", ms, dos, x) && dos) || (find(Root, "IBMBIO.COM", ms, dos, x) && dos))
            err = "this disk has MS-DOS or PC DOS on it. Its own SYS command has to make it start: run SYS on a PC started from a DOS disk";
        else err = "put FreeDOS on the disk first: KERNEL.SYS and COMMAND.COM, not in a folder";
        return false;
    }
    if (e.size > 130 * 1024) { err = "KERNEL.SYS is too big"; return false; }
    uint8_t b[512];
    if (!rd(part_, b) || (b[0] != 0xEB && b[0] != 0xE9) || g16(b + 11) != 512) { err = "this disk has no start sector that can be changed"; return false; }
    std::vector<uint32_t> c;
    if (!chain(e.cluster, c)) { err = "KERNEL.SYS is damaged"; return false; }
    bool whole = true;
    for (size_t i = 1; i < c.size(); i++) whole = whole && c[i] == c[0] + i;
    if (!whole) {                                                 // copy it to a free place in one piece
        const uint32_t n = uint32_t(c.size());
        uint32_t at = 0, run = 0;
        for (uint32_t k = 2; k < clusters_ + 2 && !at; k++) { run = fat(k) ? 0 : run + 1; if (run == n) at = k - n + 1; }
        if (!at) { err = "KERNEL.SYS is in pieces and there is no free place big enough. Make a new image with the same files"; return false; }
        std::vector<uint8_t> d(size_t(spc_) * 512);
        for (uint32_t i = 0; i < n; i++) if (!rd(sectorOf(c[i]), d.data(), spc_) || !wr(sectorOf(at + i), d.data(), spc_)) { err = "the image could not be written"; return false; }
        for (uint32_t i = 0; i < n; i++) setFat(at + i, i + 1 < n ? at + i + 1 : 0xFFFF);
        std::vector<uint8_t> raw;
        std::vector<uint32_t> secs;
        if (!load(Root, raw, secs, err)) return false;
        size_t o = 0;
        for (; o + 32 <= raw.size(); o += 32) if (raw[o] != 0xE5 && !(raw[o + 11] & 8) && !std::memcmp(&raw[o], "KERNEL  SYS", 11)) break;
        if (o + 32 > raw.size()) { err = "KERNEL.SYS was not found"; return false; }
        p16(&raw[o + 26], at);
        if (!flush(err) || !store(raw, secs, uint32_t(o / 32), 1)) { if (err.empty()) err = "the image could not be written"; return false; }
        release(e.cluster);
        if (!flush(err)) { if (err.empty()) err = "the image could not be written"; return false; }
    }
    std::memcpy(b, kBootCode + 512, 3);
    std::memcpy(b + 62, kBootCode + 512 + 62, 450);
    if (!wr(part_, b)) { err = "the image could not be written"; return false; }
    if (part_) {
        if (!rd(0, b)) { err = "the image cannot be read"; return false; }
        std::memcpy(b, kBootCode, 440);
        for (int i = 0; i < 4; i++) b[446 + 16 * i] = g32(b + 454 + 16 * i) == part_ && b[450 + 16 * i] ? 0x80 : 0;   // the partition to start from
        if (!wr(0, b)) { err = "the image could not be written"; return false; }
    }
    f_.flush();
    return bool(f_);
}
bool FatImage::plainStart()
{
    uint8_t b[512];
    return rd(part_, b) && (!std::memcmp(b + 62, kBootCode + 512 + 62, 440) || !std::memcmp(b + 62 + 35, "Not a system disk. Put in", 25));
}
