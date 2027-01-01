#include "cardbiossim.h"
#include <QFile>
#include <algorithm>

namespace {
enum Do { Value, DoNet, DoCheck, DoPage, DoSave, DoLeave };
struct Line { const char *text; Do what; const char *page = nullptr; };
const Line kLines[] = {
    {"Video BIOS", Value}, {"Start from", Value}, {"Card's hard disk", Value}, {"Serial port", Value}, {"Floppy drives", Value}, {"Start-up screens", Value},
    {"Network, Wi-Fi, Bluetooth", DoNet}, {"Check the card", DoCheck},
    {"Save and restart", DoSave}, {"Leave without saving", DoLeave}};
const int kN = int(sizeof kLines / sizeof *kLines);
const QStringList kBoot{"A:, then the card's disk", "The card's disk, then A:", "As the PC's BIOS decides"}, kHdd{"Off", "On, as drive C:", "On, after the PC's own"},
    kSer{"Off", "Host's mouse on COM1", "COM1", "COM2", "Host's mouse on COM2"}, kFdd{"Off", "On, instead of the PC's"}, kScr{"Both", "Video BIOS only", "Card BIOS only", "None"};
const QRgb kGreen = qRgb(0, 60, 24), kGold = qRgb(215, 170, 56), kYellow = qRgb(255, 255, 85), kWhite = qRgb(255, 255, 255), kBlack = qRgb(0, 0, 0);

void text(QImage &i, int col, int row, const QByteArray &s, QRgb c, int wide = 9)       // 9 dots wide, code page 437
{
    static const QByteArray font = [] { QFile f(":/cardbios/font16.bin"); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(4096, 0); }();
    for (int n = 0; n < s.size() && col + n < 80; n++)
        for (int y = 0; y < 16; y++)
            for (int x = 0, b = uint8_t(font[uint8_t(s[n]) * 16 + y]); x < 8; x++) if (b >> (7 - x) & 1) i.setPixel((col + n) * wide + x, row * 16 + y, c);
}
void bar(QImage &i, int col, int row, int cols) { for (int y = 0; y < 16; y++) for (int x = 0; x < cols * 9; x++) i.setPixel(col * 9 + x, row * 16 + y, kGold); }
}

QString CardBiosSim::value(int l, const Set &s, const QStringList &names)
{
    switch (l) {
    case 0: return names.value(s.video);
    case 1: return kBoot.value(s.boot);
    case 2: return kHdd.value(s.hdd);
    case 3: return kSer.value(s.serial);
    case 4: return kFdd.value(s.floppy);
    case 5: return kScr.value(s.screens);
    default: return {};
    }
}

void CardBiosSim::start(uint64_t t, const Set &s, bool first, bool video)
{
    s_ = s; video_ = video; asked_ = save_ = false;
    if (first) go(First, t, 5000); else if (video) go(Video, t, 4000); else stage_ = None;
}
void CardBiosSim::late(uint64_t t, const Set &s) { if (!asked_) { s_ = s; video_ = false; go(Late, t, 2000); } }

void CardBiosSim::leave(uint64_t t) { if (video_) { video_ = false; go(Video, t, 4000); } else stage_ = None; }

CardBiosSim::Did CardBiosSim::tick(uint64_t t)
{
    if (save_) { save_ = false; stage_ = None; return Saved; }
    if (stage_ == None) return Nothing;
    if (until_ && t >= until_) { if (stage_ == First) leave(t); else stage_ = None; }
    return Shown;
}

void CardBiosSim::change(int by)
{
    int *v[6] = {&s_.video, &s_.boot, &s_.hdd, &s_.serial, &s_.floppy, &s_.screens};
    const int n[6] = {int(std::max<qsizetype>(1, names.size())), 3, 3, 5, 2, 4};
    if (line_ < 6) *v[line_] = (*v[line_] + by + n[line_]) % n[line_];
}

void CardBiosSim::key(uint8_t k, uint64_t t)
{
    switch (stage_) {
    case First: case Video: case Late:
        if (k != X) return;
        if (stage_ == Video) video_ = false;           // seen already
        asked_ = true;
        line_ = 0;
        go(Menu, t, 0);
        return;
    case Menu:
        if (k == Up) line_ = (line_ + kN - 1) % kN;
        else if (k == Down) line_ = (line_ + 1) % kN;
        else if (k == Left) change(-1);
        else if (k == Right) change(1);
        else if (k == Esc) leave(t);
        else if (k == Enter) {
            switch (kLines[line_].what) {
            case Value: change(1); break;
            case DoNet: go(Net, t, 0); break;
            case DoCheck: go(Check, t, 0); break;
            case DoPage: page_ = line_; go(Page, t, 0); break;
            case DoSave: save_ = true; break;
            case DoLeave: leave(t); break;
            }
        }
        return;
    case Check: case Page: case Net:
        if (k == Enter || k == Esc) go(Menu, t, 0);
        return;
    default: return;
    }
}

QImage CardBiosSim::picture() const
{
    static const QImage first(":/cardbios/first.png"), video(":/cardbios/video.png");
    switch (stage_) {
    case First: case Video: {                          // with the short address line of the card
        QImage p = (stage_ == First ? first : video).convertToFormat(QImage::Format_RGB32);
        const QByteArray e = "Ethernet " + ether.toLatin1(), w = wifi.isEmpty() ? QByteArray() : "Wi-Fi " + wifi.toLatin1() + " (DHCP)";
        if (stage_ == Video) { text(p, 43, 27, e, kGold, 8); text(p, 43, 28, w, kGold, 8); }
        else { const QByteArray l = w.isEmpty() ? e : e + "   " + w; text(p, 1 + int(78 - l.size()) / 2, 29, l, kGold, 8); }
        return p;
    }
    case Page: return QImage(kLines[page_].page);
    case Menu: case Check: case Net: break;
    default: return {};
    }
    QImage i(720, 400, QImage::Format_RGB32);
    i.fill(kGreen);
    bar(i, 0, 0, 80);
    text(i, 2, 0, "BUSRANGER card BIOS 1.0", kBlack);
    bar(i, 0, 24, 80);
    text(i, 2, 24, "\x18\x19 choose   \x1B\x1A change   Enter do it   Esc leave", kBlack);
    text(i, 4, 22, foot.toLatin1(), kYellow);
    if (stage_ == Check) {
        text(i, 4, 3, "Check the card", kYellow);
        const QPair<QByteArray, QByteArray> l[] = {{"Data path to the card", "OK"}, {"Card BIOS", "OK"}, {"Video BIOS", "OK"}, {"Ethernet", network ? "connected" : "none"}, {"Hard disk image", diskMb ? QByteArray::number(diskMb) + " MB" : QByteArray("none")}};
        for (int n = 0; n < 5; n++) { text(i, 4, 5 + n, l[n].first, kYellow); text(i, 29, 5 + n, l[n].second, kWhite); }
        text(i, 4, 11, "Enter goes back", kYellow);
        return i;
    }
    if (stage_ == Net) {                               // the card's own page, to look at; the set-up in this program is the Network panel's box
        const QPair<QByteArray, QByteArray> l[] = {{"Ethernet", ether.toLatin1()}, {"Wi-Fi", wifi.isEmpty() ? QByteArray("not joined") : wifi.toLatin1()}, {"Bluetooth keyboard", bluetooth.isEmpty() ? QByteArray("none") : bluetooth.toLatin1()}};
        for (int n = 0; n < 3; n++) { text(i, 4, 3 + 2 * n, l[n].first, kYellow); text(i, 28, 3 + 2 * n, l[n].second, kWhite); }
        text(i, 4, 10, "Simulated: on a real card everything is set up on this page too.", kYellow);
        text(i, 4, 11, "Here use the Network panel, Set up.", kYellow);
        text(i, 4, 13, "Enter goes back", kYellow);
        return i;
    }
    for (int n = 0; n < kN; n++) {
        const int row = n < 6 ? 3 + n : 5 + n;
        const bool here = n == line_;
        if (here) { bar(i, 2, row, 60); text(i, 2, row, ">", kBlack); }
        text(i, 4, row, kLines[n].text, here ? kBlack : kYellow);
        text(i, 28, row, value(n, s_, names).toLatin1(), here ? kBlack : kWhite);
    }
    return i;
}
