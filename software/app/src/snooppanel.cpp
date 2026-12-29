#include "snooppanel.h"
#include "trigbox.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QSplitter>
#include <QStandardPaths>
#include <QTableWidget>
#include <QTimeZone>
#include <QVBoxLayout>
#include <cstdlib>
#include <cstring>

namespace {
// defaults = firmware defaults: CMOS 70/71 r+w, LPT1 378 w, KBC 60/64 w, LPT2 278 w
const uint16_t kAddr[AOP_IOW_MATCHERS] = {0x070, 0x378, 0x060, 0x278};
const uint16_t kMask[AOP_IOW_MATCHERS] = {0x3FE, 0x3FF, 0x3FB, 0x3FF};
const int kRw[AOP_IOW_MATCHERS] = {3, 2, 2, 2};
QString romPath(int win)
{
    const QString d = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/rom";
    QDir().mkpath(d);
    return d + "/rom_" + QString::number(win, 16).toUpper() + "0000";
}
bool hexField(const QLineEdit *e, uint16_t &v)
{
    bool ok = false;
    const uint v2 = e->text().trimmed().remove("h", Qt::CaseInsensitive).toUInt(&ok, 16);
    if (ok && v2 <= 0x3FF) v = uint16_t(v2);
    return ok && v2 <= 0x3FF;
}
}

SnoopPanel::SnoopPanel(QWidget *parent) : QWidget(parent)
{
    std::fill(std::begin(cmos_), std::end(cmos_), -1);
    QSettings st;
    auto *v = new QVBoxLayout(this);

    // ---- settings row
    auto *cfgBox = new QGroupBox(tr("Ports watched by the card (monitor v8+; phase filter needs v9; sent on Apply and on connect)"));
    auto *g = new QGridLayout(cfgBox);
    g->addWidget(new QLabel(tr("POST ports (hex)")), 0, 0);
    post0_ = new QLineEdit(st.value("snoop/post0", "80").toString());
    post1_ = new QLineEdit(st.value("snoop/post1", "80").toString());
    post0_->setToolTip(tr("80h = most PCs; 84h = Compaq; 300h / 378h on some boards"));
    for (auto *e : {post0_, post1_}) e->setMaximumWidth(60);
    g->addWidget(post0_, 0, 1);
    g->addWidget(post1_, 0, 2);
    static const char *kName[AOP_IOW_MATCHERS] = {"Watch 1 (CMOS)", "Watch 2 (LPT1)", "Watch 3 (KBC)", "Watch 4 (LPT2)"};
    for (int k = 0; k < AOP_IOW_MATCHERS; k++) {
        const int r = 1 + k / 2, c = (k % 2) * 4;
        g->addWidget(new QLabel(tr(kName[k])), r, c);
        mAddr_[k] = new QLineEdit(st.value(QString("snoop/a%1").arg(k), QString::number(kAddr[k], 16).toUpper()).toString());
        mMask_[k] = new QLineEdit(st.value(QString("snoop/m%1").arg(k), QString::number(kMask[k], 16).toUpper()).toString());
        mAddr_[k]->setToolTip(tr("Port address (hex, 10 bits)"));
        mMask_[k]->setToolTip(tr("Compare mask (hex): 1 bits are compared, 3FF = exact port, 3FE = a pair, 0 = off"));
        for (auto *e : {mAddr_[k], mMask_[k]}) e->setMaximumWidth(60);
        mRw_[k] = new QComboBox;
        mRw_[k]->addItems({tr("off"), tr("reads"), tr("writes"), tr("reads + writes")});
        mRw_[k]->setCurrentIndex(st.value(QString("snoop/rw%1").arg(k), kRw[k]).toInt());
        g->addWidget(mAddr_[k], r, c + 1);
        g->addWidget(mMask_[k], r, c + 2);
        g->addWidget(mRw_[k], r, c + 3);
    }
    g->addWidget(new QLabel(tr("ROM snoop window")), 3, 0);
    romWin_ = new QComboBox;
    for (int w : {0xF, 0xE, 0xC, 0xD}) romWin_->addItem(QString("%1 0000 - %1 FFFF").arg(w, 1, 16).toUpper(), w);
    romWin_->setCurrentIndex(std::max(0, romWin_->findData(st.value("snoop/romwin", 0xF).toInt())));
    romOn_ = new QCheckBox(tr("on"));
    romOn_->setChecked(st.value("snoop/romon", false).toBool());
    romOn_->setToolTip(tr("Send the first read of each address in the window (a BIOS dump without a programmer). Only "
                          "works where the ROM data reaches the slot's SD lines - TO CHECK per board."));
    g->addWidget(romWin_, 3, 1, 1, 2);
    g->addWidget(romOn_, 3, 3);
    romPhase_ = new QComboBox;
    romPhase_->addItem(tr("all addresses"), -1);
    for (int p = 0; p < 8; p++) romPhase_->addItem(tr("A mod 8 = %1").arg(p), p);
    romPhase_->setCurrentIndex(std::max(0, romPhase_->findData(st.value("snoop/romphase", -1).toInt())));
    romPhase_->setToolTip(tr("Monitor v9: a BIOS shadow copy reads the ROM faster than the card can send, so only part "
                             "is caught per boot. Pick 0, reset the PC, then 1 ... 7 (one boot each) for a full image."));
    g->addWidget(romPhase_, 3, 4, 1, 2);
    auto *apply = new QPushButton(tr("Apply"));
    auto *defs = new QPushButton(tr("Defaults"));
    g->addWidget(defs, 3, 6);
    g->addWidget(apply, 3, 7);
    connect(apply, &QPushButton::clicked, this, [this] { sendConfig(false); });
    connect(defs, &QPushButton::clicked, this, [this] {
        post0_->setText("80"); post1_->setText("80");
        for (int k = 0; k < AOP_IOW_MATCHERS; k++) {
            mAddr_[k]->setText(QString::number(kAddr[k], 16).toUpper());
            mMask_[k]->setText(QString::number(kMask[k], 16).toUpper());
            mRw_[k]->setCurrentIndex(kRw[k]);
        }
        sendConfig(false);
    });
    connect(romWin_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { refreshRom(); });
    v->addWidget(cfgBox);
    trig_ = new TrigBox;                              // has a panel of its own; the watches it uses are set here

    // ---- views
    auto *split = new QSplitter(Qt::Horizontal);
    auto *left = new QWidget;
    auto *lv = new QVBoxLayout(left);
    lv->setContentsMargins(0, 0, 0, 0);
    lv->addWidget(new QLabel(tr("<b>CMOS / RTC</b> (70h index, 71h data) - values as the BIOS reads / writes them")));
    cmosTbl_ = new QTableWidget(8, 16);
    QStringList cols, rows;
    for (int c = 0; c < 16; c++) cols << QString::number(c, 16).toUpper();
    for (int r = 0; r < 8; r++) rows << QString("%1").arg(r * 16, 2, 16, QChar('0')).toUpper();
    cmosTbl_->setHorizontalHeaderLabels(cols);
    cmosTbl_->setVerticalHeaderLabels(rows);
    cmosTbl_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    cmosTbl_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    cmosTbl_->setFont(QFont("Consolas", 9));
    lv->addWidget(cmosTbl_, 1);
    cmosInfo_ = new QLabel(" ");
    cmosInfo_->setWordWrap(true);
    lv->addWidget(cmosInfo_);
    lv->addWidget(new QLabel(tr("<b>ROM snoop</b>")));
    romInfo_ = new QLabel(" ");
    romInfo_->setWordWrap(true);
    lv->addWidget(romInfo_);
    auto *rb = new QHBoxLayout;
    auto *saveRom = new QPushButton(tr("Save ROM image..."));
    auto *clrMap = new QPushButton(tr("Re-read all (clear card map)"));
    auto *forget = new QPushButton(tr("Forget image"));
    clrMap->setToolTip(tr("Clear the card's seen-map, so every address is sent again on the next boot"));
    for (auto *b : {saveRom, clrMap, forget}) rb->addWidget(b);
    lv->addLayout(rb);
    connect(saveRom, &QPushButton::clicked, this, [this] {
        const int w = romWin_->currentData().toInt();
        const QString fn = QFileDialog::getSaveFileName(this, tr("Save ROM image"),
                                                        QString("rom_%10000.bin").arg(w, 1, 16).toUpper(), "Binary (*.bin)");
        if (fn.isEmpty()) return;
        QFile f(fn);
        if (f.open(QIODevice::WriteOnly)) f.write(rom_);
    });
    connect(clrMap, &QPushButton::clicked, this, [this] { sendConfig(true); });
    connect(forget, &QPushButton::clicked, this, [this] {
        rom_.fill(0); cov_.fill(0); romConflicts_ = 0;
        merge_.begin(false);
        forgetBios();
        const QString p = romPath(romWinShown_);
        QFile::remove(p + ".bin"); QFile::remove(p + ".cov");
        refreshRom();
    });
    split->addWidget(left);

    auto *right = new QWidget;
    auto *rv = new QVBoxLayout(right);
    rv->setContentsMargins(0, 0, 0, 0);
    rv->addWidget(new QLabel(tr("<b>Printer ports</b> (text written to 378h / 278h)")));
    lpt_ = new QPlainTextEdit;
    lpt_->setReadOnly(true);
    rv->addWidget(lpt_, 1);
    rv->addWidget(new QLabel(tr("<b>Keyboard controller writes</b> (C = 64h command, D = 60h data; replies are not "
                                "visible on X-bus boards)")));
    kbc_ = new QPlainTextEdit;
    kbc_->setReadOnly(true);
    kbc_->setFont(QFont("Consolas", 9));
    rv->addWidget(kbc_, 1);
    rv->addWidget(new QLabel(tr("<b>All watched cycles</b>")));
    raw_ = new QPlainTextEdit;
    raw_->setReadOnly(true);
    raw_->setFont(QFont("Consolas", 9));
    raw_->setMaximumBlockCount(5000);
    rv->addWidget(raw_, 1);
    auto *clr = new QPushButton(tr("Clear views"));
    connect(clr, &QPushButton::clicked, this, &SnoopPanel::clearAll);
    rv->addWidget(clr);
    split->addWidget(right);
    v->addWidget(split, 1);

    refreshRom();
    refreshCmos();
}

void SnoopPanel::setLink(Link *l)
{
    link_ = l;
    merge_.begin(cov_.count(char(0)) != cov_.size());
    forgetBios();
    trig_->setLink(l);
    if (l) sendConfig(true);   // have every address sent again: that is what the stored image is checked against
    refreshRom();
}

void SnoopPanel::sendConfig(bool clearRom)
{
    aop_io_watch_cfg_t c{};
    QSettings st;
    bool ok = true;
    for (int k = 0; k < AOP_IOW_MATCHERS; k++) {
        ok &= hexField(mAddr_[k], c.addr[k]);
        ok &= hexField(mMask_[k], c.mask[k]);
        c.rw[k] = uint8_t(mRw_[k]->currentIndex());
        st.setValue(QString("snoop/a%1").arg(k), mAddr_[k]->text());
        st.setValue(QString("snoop/m%1").arg(k), mMask_[k]->text());
        st.setValue(QString("snoop/rw%1").arg(k), mRw_[k]->currentIndex());
    }
    ok &= hexField(post0_, c.post_port[0]);
    ok &= hexField(post1_, c.post_port[1]);
    st.setValue("snoop/post0", post0_->text());
    st.setValue("snoop/post1", post1_->text());
    c.rom_window = uint8_t(romWin_->currentData().toInt());
    c.rom_flags = uint8_t((romOn_->isChecked() ? 1 : 0) | (clearRom ? 2 : 0));
    const int ph = romPhase_->currentData().toInt();
    c.rom_lmask = ph < 0 ? 0 : 7;
    c.rom_lval = ph < 0 ? 0 : uint8_t(ph);
    st.setValue("snoop/romphase", ph);
    st.setValue("snoop/romwin", int(c.rom_window));
    st.setValue("snoop/romon", romOn_->isChecked());
    if (!ok) { raw_->appendPlainText(tr("Settings not sent: a port / mask is not a hex number up to 3FF")); return; }
    if (link_) link_->send(AOP_NODE_ISA, AOP_IO_WATCH_CFG, &c, sizeof c);
}

void SnoopPanel::clearAll()
{
    std::fill(std::begin(cmos_), std::end(cmos_), -1);
    cmosIdx_ = -1;
    nCmos_ = 0;
    vrtSet_ = vrtClr_ = 0;
    lpt_->clear();
    kbc_->clear();
    raw_->clear();
    refreshCmos();
}

void SnoopPanel::onFrame(const Frame &f)
{
    if (f.hdr.type == AOP_IO_WATCH && f.payload.size() >= int(sizeof(aop_io_watch_t))) {
        aop_io_watch_t e;
        std::memcpy(&e, f.payload.constData(), sizeof e);
        const bool rd = e.flags & 1;
        raw_->appendPlainText(QString("%1  %2 %3h = %4h").arg(e.ts_us / 1e6, 11, 'f', 6).arg(rd ? "RD" : "WR")
                                  .arg(e.addr, 3, 16, QChar('0')).arg(e.data, 2, 16, QChar('0')).toUpper());
        if (e.addr == 0x70 && !rd) { cmosIdx_ = e.data & 0x7F; nCmos_++; }          // bit 7 = NMI mask
        else if (e.addr == 0x71 && cmosIdx_ >= 0) {
            nCmos_++;
            // 0Ah-0Dh are RTC status registers: a write does not store the value (C, D are read-only), so only reads
            // show what the RTC holds. Reg D bit 7 (VRT) is counted over every read: on the 486 (2026-12-05) POST read 80h
            // twice, then a later poll loop read 00h. The board has NO RTC battery (user 2026-12-05): any 0 read wins.
            if (rd && cmosIdx_ == 0x0D) { if (e.data & 0x80) vrtSet_++; else vrtClr_++; }
            // Evaluate on a read of any time / date register: the BIOS does not read seconds last (0.7.5 waited for ever).
            const bool secRead = rd && (cmosIdx_ <= 0x04 || (cmosIdx_ >= 0x07 && cmosIdx_ <= 0x09));
            if (rd || cmosIdx_ < 0x0C || cmosIdx_ > 0x0D) { cmos_[cmosIdx_] = e.data; if (secRead) rtcRead(); refreshCmos(); }
        }
        else if ((e.addr == 0x378 || e.addr == 0x278) && !rd) {
            const QChar ch = (e.data >= 32 && e.data < 127) || e.data == '\n' ? QChar(e.data) : QChar();
            if (!ch.isNull()) lpt_->insertPlainText(ch);
            else if (e.data != '\r') lpt_->insertPlainText(QString("<%1>").arg(e.data, 2, 16, QChar('0')).toUpper());
        } else if ((e.addr == 0x60 || e.addr == 0x64) && !rd)
            kbc_->appendPlainText(QString("%1  %2:%3").arg(e.ts_us / 1e6, 11, 'f', 6).arg(e.addr == 0x64 ? "C" : "D")
                                      .arg(e.data, 2, 16, QChar('0')).toUpper());
        return;
    }
    if (f.hdr.type == AOP_ROM_DATA && f.payload.size() >= int(sizeof(aop_rom_hdr_t))) {
        aop_rom_hdr_t h;
        std::memcpy(&h, f.payload.constData(), sizeof h);
        if (h.window != romWinShown_) { romWin_->setCurrentIndex(std::max(0, romWin_->findData(int(h.window)))); }
        const auto *p = reinterpret_cast<const uint8_t *>(f.payload.constData()) + sizeof h;
        const int n = std::min<int>(h.count, (f.payload.size() - int(sizeof h)) / 3);
        for (int i = 0; i < n; i++) {
            const int a = p[3 * i] | (p[3 * i + 1] << 8);
            const char d = char(p[3 * i + 2]);
            if (merge_.confirmed()) { romByte(a, d); continue; }
            const RomMerge::Event e = merge_.check(uint16_t(a), uint8_t(d), cov_[a] != 0, uint8_t(rom_[a]));
            if (e == RomMerge::None) continue;
            if (e == RomMerge::NewImage) newRomImage();
            for (const auto &b : merge_.takePending()) romByte(b.first, char(b.second));
        }
        static qint64 lastSave = 0;
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (merge_.confirmed() && now - lastSave > 2000) {   // keep the image across sessions (merged over boots)
            lastSave = now;
            const QString pth = romPath(romWinShown_);
            QFile b(pth + ".bin"), c(pth + ".cov");
            if (b.open(QIODevice::WriteOnly)) b.write(rom_);
            if (c.open(QIODevice::WriteOnly)) c.write(cov_);
        }
        refreshRom();
    }
}

void SnoopPanel::romByte(int a, char d)
{
    if (cov_[a] && rom_[a] != d) romConflicts_++;
    rom_[a] = d;
    if (uint8_t(cov_[a]) < 255) cov_[a] = char(uint8_t(cov_[a]) + 1);
}

void SnoopPanel::newRomImage()
{
    const QString p = romPath(romWinShown_), old = p + QDateTime::currentDateTime().toString("'_until_'yyyyMMdd_HHmmss");
    QFile b(old + ".bin"), c(old + ".cov");   // written from memory: it may be newer than the last save
    if (b.open(QIODevice::WriteOnly)) b.write(rom_);
    if (c.open(QIODevice::WriteOnly)) c.write(cov_);
    rom_.fill(0);
    cov_.fill(0);
    romConflicts_ = 0;
    forgetBios();
    raw_->appendPlainText(tr("Another BIOS than the stored image: new image started, the old one kept as %1").arg(old + ".bin"));
}

void SnoopPanel::forgetBios()
{
    if (biosVendor_.isEmpty()) return;
    biosVendor_.clear();
    emit biosIdentified(QString(), QString());
}

static int bcd(int v, bool binary) { return binary ? v : (v >> 4) * 10 + (v & 15); }

void SnoopPanel::rtcRead()
{
    for (int i : {0, 2, 4, 7, 8, 9}) if (cmos_[i] < 0) return;
    const bool bin = cmos_[0x0B] >= 0 && (cmos_[0x0B] & 0x04);   // reg B bit 2 = binary mode
    const int cen = cmos_[0x32] >= 0 ? bcd(cmos_[0x32], bin) : 19;
    const QDate d(cen * 100 + bcd(cmos_[9], bin), bcd(cmos_[8], bin), bcd(cmos_[7], bin));
    const QTime t(bcd(cmos_[4] & 0x7F, bin), bcd(cmos_[2], bin), bcd(cmos_[0], bin));   // 24 h mode assumed (PC BIOSes)
    if (!d.isValid() || !t.isValid()) {
        if (awaitRtc_) { awaitRtc_ = false; battVerdict_ = tr("RTC BATTERY LOW / ABSENT (time not valid after power-on)"); }
        return;
    }
    lastRtc_ = QDateTime(d, t, Qt::UTC);
    lastRtcHost_ = QDateTime::currentDateTimeUtc();
    if (!awaitRtc_) return;
    awaitRtc_ = false;
    const qint64 off = offRtcHost_.secsTo(lastRtcHost_);
    const qint64 err = offRtc_.secsTo(lastRtc_) - off;   // RTC advance minus real time passed
    // 120 s window: the RTC copy can be up to one BIOS read sequence old, and the RTC itself may drift (TO CHECK).
    battVerdict_ = std::llabs(err) <= 120
        ? (off >= 600 ? tr("RTC battery OK: the RTC kept counting through a %1 s switch-off (off by %2 s)").arg(off).arg(err)
                      // a hold-up electrolytic near the coin cell bridged ~30 s on the 486 (user 2026-12-05); 10 min = TO CHECK
                      : tr("RTC kept counting through a %1 s switch-off (off by %2 s) - too short to prove a battery: a "
                           "hold-up capacitor can bridge it. Leave the PC off 10 min and test again").arg(off).arg(err))
        : tr("RTC BATTERY LOW / ABSENT: the RTC lost its time over a %1 s switch-off (off by %2 s)").arg(off).arg(err);
}

void SnoopPanel::slotPower(bool on)
{
    if (!on && powered_ == 1) {
        offRtc_ = lastRtc_; offRtcHost_ = lastRtcHost_;
        merge_.begin(cov_.count(char(0)) != cov_.size());   // the next boot may be another PC: check again
        forgetBios();
        sendConfig(true);
        refreshRom();
        emit slotOff();
    }
    if (on && powered_ == 0) {   // a full switch-off and on: fresh CMOS map, then test the RTC at its first read
        std::fill(std::begin(cmos_), std::end(cmos_), -1);
        cmosIdx_ = -1;
        vrtSet_ = vrtClr_ = 0;
        awaitRtc_ = offRtc_.isValid();
        if (awaitRtc_) battVerdict_ = tr("RTC battery: testing at the first RTC read after power-on...");
        else battVerdict_ = tr("RTC battery: not tested - no RTC time was seen before the switch-off");
        refreshCmos();
    }
    powered_ = on ? 1 : 0;
}

void SnoopPanel::refreshCmos()
{
    for (int i = 0; i < 128; i++) {
        auto *it = cmosTbl_->item(i / 16, i % 16);
        if (!it) { it = new QTableWidgetItem; it->setTextAlignment(Qt::AlignCenter); cmosTbl_->setItem(i / 16, i % 16, it); }
        it->setText(cmos_[i] < 0 ? "--" : QString("%1").arg(cmos_[i], 2, 16, QChar('0')).toUpper());
    }
    QStringList info;
    info << tr("%1 CMOS accesses").arg(nCmos_);
    auto has = [&](std::initializer_list<int> l) { for (int i : l) if (cmos_[i] < 0) return false; return true; };
    if (has({0, 2, 4, 7, 8, 9}))
        info << tr("RTC %1:%2:%3  %4.%5.%6%7 (BCD unless register B bit 2 set)")
                    .arg(cmos_[4], 2, 16, QChar('0')).arg(cmos_[2], 2, 16, QChar('0')).arg(cmos_[0], 2, 16, QChar('0'))
                    .arg(cmos_[7], 2, 16, QChar('0')).arg(cmos_[8], 2, 16, QChar('0')).arg(cmos_[9], 2, 16, QChar('0'))
                    .arg(cmos_[0x32] >= 0 ? QString(" century %1").arg(cmos_[0x32], 2, 16, QChar('0')) : QString());
    if (!battVerdict_.isEmpty()) info << battVerdict_;
    else if (vrtClr_) info << tr("RTC BATTERY LOW / ABSENT (reg D bit 7 = 0 in %1 of %2 reads)").arg(vrtClr_).arg(vrtSet_ + vrtClr_);
    else if (vrtSet_) info << tr("RTC battery: not tested - switch the PC off and on with the app connected");
    if (cmos_[0x0E] >= 0 && cmos_[0x0E])
        info << tr("POST diagnostic status 0Eh = %1h%2").arg(cmos_[0x0E], 2, 16, QChar('0'))
                    .arg((cmos_[0x0E] & 0x80) ? tr(" (RTC lost power)") : (cmos_[0x0E] & 0x40) ? tr(" (CMOS checksum bad)") : QString());
    bool all = true;
    int sum = 0;
    for (int i = 0x10; i <= 0x2D; i++) { if (cmos_[i] < 0) { all = false; break; } sum += cmos_[i]; }
    if (all && cmos_[0x2E] >= 0 && cmos_[0x2F] >= 0) {
        const int stored = (cmos_[0x2E] << 8) | cmos_[0x2F];
        info << (sum == stored ? tr("checksum 10h-2Dh OK (%1h)").arg(sum, 4, 16, QChar('0'))
                               : tr("checksum 10h-2Dh: computed %1h, stored %2h (this BIOS may use another range)")
                                     .arg(sum, 4, 16, QChar('0')).arg(stored, 4, 16, QChar('0')));
    }
    if (cmos_[0x10] >= 0) {
        static const char *fd[] = {"none", "360K", "1.2M", "720K", "1.44M", "2.88M"};
        const int a = cmos_[0x10] >> 4, b = cmos_[0x10] & 15;
        info << tr("floppy A: %1, B: %2").arg(a < 6 ? fd[a] : "?").arg(b < 6 ? fd[b] : "?");
    }
    if (has({0x15, 0x16})) info << tr("base memory %1 KB").arg(cmos_[0x15] | (cmos_[0x16] << 8));
    if (has({0x17, 0x18})) info << tr("extended memory %1 KB").arg(cmos_[0x17] | (cmos_[0x18] << 8));
    cmosInfo_->setText(info.join("  |  "));
}

QByteArray SnoopPanel::romImage(QString *what) const
{
    const QString win = QString("%1 0000").arg(romWinShown_, 1, 16).toUpper();
    int from = 65536, to = -1, known = 0;
    for (int i = 0; i < cov_.size(); i++) if (cov_[i]) { from = std::min(from, i); to = i; known++; }
    if (!known) { *what = tr("Nothing has been seen in %1 yet. Switch the ROM snoop on in the Snoop panel, then restart the test PC.").arg(win); return {}; }
    if (romWinShown_ == 0xF) { from = 0; to = 65535; }
    else {                                            // an option ROM: from its start, as long as it says
        if (cov_[0] && cov_[1] && cov_[2] && uchar(rom_[0]) == 0x55 && uchar(rom_[1]) == 0xAA) { from = 0; to = std::min(65535, uchar(rom_[2]) * 512 - 1); }
        else { from = 0; to = 65535; }
    }
    int missing = 0;
    for (int i = from; i <= to; i++) missing += !cov_[i];
    if (missing) { *what = tr("Only part of %1 has been seen: %2 of %3 bytes are missing. Restart the test PC a few times with the ROM snoop on.").arg(win).arg(missing).arg(to - from + 1); return {}; }
    *what = tr("bus %1, %2 KB").arg(win).arg((to - from + 1) / 1024.0);
    return rom_.mid(from, to - from + 1);
}

void SnoopPanel::refreshRom()
{
    const int w = romWin_->currentData().toInt();
    if (w != romWinShown_ || !rom_.size()) {   // switch window: load the stored image for it
        romWinShown_ = w;
        rom_ = QByteArray(65536, 0);
        cov_ = QByteArray(65536, 0);
        romConflicts_ = 0;
        const QString p = romPath(w);
        QFile b(p + ".bin"), c(p + ".cov");
        if (b.open(QIODevice::ReadOnly) && c.open(QIODevice::ReadOnly) && b.size() == 65536 && c.size() == 65536) {
            rom_ = b.readAll();
            cov_ = c.readAll();
        }
        merge_.begin(cov_.count(char(0)) != cov_.size());
        forgetBios();
    }
    int known = 0;
    for (char c : cov_) if (c) known++;
    QString txt = tr("%1 0000-%1 FFFF: %2 of 65536 bytes seen (%3 %)").arg(w, 1, 16).toUpper().arg(known)
                      .arg(known * 100.0 / 65536, 0, 'f', 1);
    if (romConflicts_) txt += tr(", %1 bytes read differently than before (shadow RAM or SD not driven?)").arg(romConflicts_);
    if (known && !merge_.confirmed()) txt += tr(" - stored image, not checked against this PC yet");
    if (known) {
        QByteArray t(rom_);
        for (char &c : t) if (uchar(c) < 32 || uchar(c) > 126) c = ' ';
        for (const char *key : {"AMIBIOS", "AMI", "Award", "Phoenix", "Copyright", "(C)"}) {
            const int j = t.indexOf(key);
            if (j >= 0) { txt += tr("<br>text at %1%2: %3").arg(w, 1, 16).toUpper().arg(j, 4, 16, QChar('0'))
                                    .arg(QString::fromLatin1(t.mid(j, 60)).simplified().toHtmlEscaped()); break; }
        }
    }
    romInfo_->setText(txt);
    if (w == 0xF && known && merge_.confirmed()) {   // system BIOS window: name the maker, so the POST table can be confirmed
        const QByteArray &r = rom_;
        QString v;
        if (r.contains("AMIBIOS") || r.contains("American Megatrends")) v = "American Megatrends";
        else if (r.contains("Award")) v = "Award";
        else if (r.contains("Phoenix")) v = "Phoenix";
        QString d;
        if (cov_[0xFFF5] && cov_[0xFFFC]) d = QString::fromLatin1(r.mid(0xFFF5, 8)).simplified();   // BIOS date at FFFF5
        if (!v.isEmpty() && v + d != biosVendor_) {
            biosVendor_ = v + d;
            emit biosIdentified(v, d);
        }
    }
}
