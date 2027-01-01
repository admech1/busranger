#include "boardtest.h"
#include <QApplication>
#include <QCheckBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStyle>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextStream>
#include <QUrl>
#include <QVBoxLayout>
#include <cstring>

namespace {
// Snapshot bit order = input order in fpga/rev217_test/ports.txt (bit 0 = SA0 ... bit 79 = X16_DACK7).
const char *kFpgaLines[80] = {
    "SA0", "SA1", "SA2", "SA3", "SA4", "SA5", "SA6", "SA7", "SA8", "SA9", "SA10", "SA11", "SA12", "SA13", "SA14",
    "SA15", "SA16", "SA17", "SA18", "SA19", "SD0", "SD1", "SD2", "SD3", "SD4", "SD5", "SD6", "SD7", "IOR", "IOW",
    "SMEMR", "SMEMW", "BALE", "AEN", "RESET", "IOCHRDY", "0WS", "REFRESH", "TC", "CLK", "OSC", "DACK1", "DACK2",
    "DACK3", "SPK_A", "SPK_B",
    "LA17", "LA18", "LA19", "LA20", "LA21", "LA22", "LA23", "SD8", "SD9", "SD10", "SD11", "SD12", "SD13", "SD14",
    "SD15", "SBHE", "MEMR16", "MEMW16", "MEMCS16", "IOCS16", "MASTER", "IRQ10", "IRQ11", "IRQ12", "IRQ14", "IRQ15",
    "DRQ0", "DRQ5", "DRQ6", "DRQ7", "DACK0", "DACK5", "DACK6", "DACK7"};
const char *kRpLines[10] = {"IRQ3", "IRQ4", "IRQ5", "IRQ6", "IRQ7", "IRQ9", "DRQ1", "DRQ2", "DRQ3", "IOCHCK"};
enum { kSlotFirst = 0, kSpkFirst = 44, kX16First = 46, kFpgaCount = 80, kRpFirst = 80, kLampCount = 90 };

struct RailSpec { const char *name; int lo, hi; const char *note; };
// Card out of a PC: only P5V_CARD and the card 3V3 have pass limits; the rest are shown for information.
const RailSpec kRails[8] = {
    {"slot +5V", 0, 0, QT_TRANSLATE_NOOP("BoardTest", "0 V out of a PC")},       {"slot +12V", 0, 0, QT_TRANSLATE_NOOP("BoardTest", "0 V out of a PC")},
    {"slot -5V", 0, 0, QT_TRANSLATE_NOOP("BoardTest", "needs card 3V3; ~0 out of a PC")}, {"slot -12V", 0, 0, QT_TRANSLATE_NOOP("BoardTest", "needs card 3V3; ~0 out of a PC")},
    {"P5V_CARD", 4500, 5250, "4.5-5.25 V"},      {"card 3V3", 3200, 3400, "3.20-3.40 V"},
    {"5VSB / Cat6 pin 4", 0, 0, QT_TRANSLATE_NOOP("BoardTest", "card feed from the sense board")}, {"USB VBUS (rear USB-B)", 0, 0, QT_TRANSLATE_NOOP("BoardTest", "~5 V when plugged")}};

const char *fpgaErr(int code)
{
    switch (code) {
    case 0: return "OK";
    case 1: return QT_TRANSLATE_NOOP("BoardTest", "no bitstream stored (or CRC bad)");
    case 2: return QT_TRANSLATE_NOOP("BoardTest", "INIT_B never went high - FPGA not powered? check 1V2 (U_REG12)");
    case 3: return QT_TRANSLATE_NOOP("BoardTest", "INIT_B went low - configuration CRC error");
    case 4: return QT_TRANSLATE_NOOP("BoardTest", "DONE never went high");
    case 5: return QT_TRANSLATE_NOOP("BoardTest", "card 3V3 missing - FPGA commands blocked");
    default: return "?";
    }
}

QTableWidgetItem *item(const QString &t)
{
    auto *i = new QTableWidgetItem(t);
    i->setFlags(i->flags() & ~Qt::ItemIsEditable);
    return i;
}

void setLamp(QLabel *l, const char *state)
{
    l->setProperty("state", state);
    l->style()->unpolish(l);
    l->style()->polish(l);
}

QString mv(int32_t v) { return QString::number(v / 1000.0, 'f', 3) + " V"; }
}   // namespace

QString BoardTest::hwRevText(uint8_t node, uint8_t rev)
{
    if (node == AOP_NODE_ISA) return rev >= 100 ? QString("Rev %1.%2").arg(rev / 100).arg(rev % 100, 2, 10, QChar('0'))
                                                : QString("Rev %1").arg(rev);
    return rev == 1 ? QStringLiteral("Rev A") : rev ? QString("Rev %1").arg(rev) : QStringLiteral("rev ?");
}

QByteArray BoardTest::bitToBin(const QByteArray &f, QString *info)
{
    // .bit: 2-byte length + 9 bytes, 00 01, then fields 'a'..'d' (2-byte length + text) and 'e' (4-byte length + data)
    if (f.size() < 16 || uint8_t(f[0]) != 0x00 || uint8_t(f[1]) != 0x09) return f;
    int p = 2 + 9 + 2;
    QStringList fields;
    while (p + 3 <= f.size()) {
        const char key = f[p++];
        if (key == 'e') {
            if (p + 4 > f.size()) return f;
            const quint32 n = (quint32(uint8_t(f[p])) << 24) | (quint32(uint8_t(f[p + 1])) << 16) |
                              (quint32(uint8_t(f[p + 2])) << 8) | uint8_t(f[p + 3]);
            p += 4;
            if (p + qint64(n) > f.size()) return f;
            if (info) *info = fields.join(", ");
            return f.mid(p, int(n));
        }
        const int n = (uint8_t(f[p]) << 8) | uint8_t(f[p + 1]);
        p += 2;
        if (p + n > f.size()) return f;
        fields << QString::fromLatin1(f.mid(p, n)).remove(QChar('\0'));
        p += n;
    }
    return f;
}

BoardTest::BoardTest(QWidget *parent) : QDialog(parent)
{
    setWindowTitle(tr("Board test - ISA card"));
    setWindowFlag(Qt::WindowMaximizeButtonHint);
    resize(1180, 820);
    setStyleSheet(R"(
        QLabel#lamp { border-radius:4px; padding:2px 4px; background:#2A2D33; color:#8A9099; font-size:11px; }
        QLabel#lamp[state="hi"]   { background:#3A4A66; color:#FFFFFF; }
        QLabel#lamp[state="seen"] { background:#1E5631; color:#E8FFE8; }
        QLabel#lamp[state="seenhi"] { background:#2E8B57; color:#FFFFFF; }
        QLabel#lamp[state="many"] { background:#8B1A1A; color:#FFE8E8; }
    )");
    auto *v = new QVBoxLayout(this);
    header_ = new QLabel(tr("Not connected - connect the ISA card (RP2350B USB-C) in the main window first."));
    header_->setStyleSheet("font-size:14px; font-weight:600; padding:4px;");
    v->addWidget(header_);

    auto *top = new QHBoxLayout;
    auto *bench = new QPushButton(tr("Run bench sequence"));
    bench->setObjectName("primary");
    bench->setToolTip(tr("Rails, FPGA slot info, configure, link walk / echo / PRBS - everything that needs no wiring"));
    connect(bench, &QPushButton::clicked, this, &BoardTest::runBench);
    top->addWidget(bench);
    auto *html = new QPushButton(tr("Export report (HTML)"));
    connect(html, &QPushButton::clicked, this, &BoardTest::exportHtml);
    top->addWidget(html);
    auto *open = new QPushButton(tr("Open reports folder"));
    connect(open, &QPushButton::clicked, this, [this] {
        QDir().mkpath(QFileInfo(reportPath()).absolutePath());
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(reportPath()).absolutePath()));
    });
    top->addWidget(open);
    top->addStretch(1);
    v->addLayout(top);

    auto *tabs = new QTabWidget;
    tabs->addTab(buildPower(), tr("1  Power && rails"));
    tabs->addTab(buildRp(), tr("2  RP2350B"));
    tabs->addTab(buildFpga(), tr("3  FPGA && link"));
    tabs->addTab(buildTouch(), tr("4  Touch test (lines)"));
    v->addWidget(tabs, 3);

    results_ = new QTableWidget(0, 5);
    results_->setHorizontalHeaderLabels({tr("Time"), tr("Plan #"), tr("Test"), tr("Result"), tr("Values")});
    results_->horizontalHeader()->setStretchLastSection(true);
    results_->verticalHeader()->hide();
    results_->setColumnWidth(0, 80);
    results_->setColumnWidth(1, 60);
    results_->setColumnWidth(2, 220);
    results_->setColumnWidth(3, 60);
    v->addWidget(new QLabel(tr("Results (saved per board ID)")));
    v->addWidget(results_, 2);

    timeout_.setSingleShot(true);
    connect(&timeout_, &QTimer::timeout, this, [this] {
        if (uploading_) {
            uploading_ = false;
            upStage_ = 0;
            record("2.1", tr("Bitstream upload"), false, tr("no answer from the card (timeout)"));
            sendNext();
            return;
        }
        if (!busy_) return;
        record(current_.step, current_.name, false, tr("no answer from the card (timeout)"));
        busy_ = false;
        sendNext();
    });
    railsTimer_.setInterval(1000);
    connect(&railsTimer_, &QTimer::timeout, this, [this] {
        if (link_ && !busy_ && queue_.isEmpty()) run(AOP_T_ADC, "", "", 0);   // silent refresh (no step = not logged)
    });
}

// ------------------------------------------------------------------ tabs
QWidget *BoardTest::buildPower()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    auto *h = new QHBoxLayout;
    auto *read = new QPushButton(tr("Read rails (1.2)"));
    connect(read, &QPushButton::clicked, this, [this] { run(AOP_T_ADC, "1.2", tr("Rail ADCs")); });
    h->addWidget(read);
    railsAuto_ = new QCheckBox(tr("Refresh every second"));
    connect(railsAuto_, &QCheckBox::toggled, this, [this](bool on) { on ? railsTimer_.start() : railsTimer_.stop(); });
    h->addWidget(railsAuto_);
    h->addStretch(1);
    v->addLayout(h);
    rails_ = new QTableWidget(8, 4);
    rails_->setHorizontalHeaderLabels({tr("Rail"), tr("Measured"), tr("Expected (bench)"), tr("")});
    rails_->verticalHeader()->hide();
    rails_->horizontalHeader()->setStretchLastSection(true);
    rails_->setColumnWidth(0, 200);
    rails_->setColumnWidth(1, 110);
    rails_->setColumnWidth(2, 260);
    rails_->verticalHeader()->setDefaultSectionSize(26);
    rails_->setMinimumHeight(26 * 9 + 8);
    rails_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    for (int i = 0; i < 8; i++) {
        rails_->setItem(i, 0, item(kRails[i].name));
        rails_->setItem(i, 1, item("-"));
        rails_->setItem(i, 2, item(tr(kRails[i].note)));
    }
    v->addWidget(rails_);
    auto *hint = new QLabel(tr(
        "Stage 0 (meter): 1V2 has no ADC - measure it on C_REG12_OUT (1.14-1.26 V). Power from the rear USB-B, "
        "from RJ45 pin 4 (bench 5 V, 500 mA limit) and both together: the values above must stay stable.\n"
        "Divider values are from the changelog (TO CHECK): compare each reading with a meter once."));
    hint->setWordWrap(true);
    v->addWidget(hint);
    v->addStretch(1);
    return w;
}

QWidget *BoardTest::buildRp()
{
    auto *w = new QWidget;
    auto *g = new QGridLayout(w);
    int r = 0;
    auto toggle = [&](const QString &label, uint8_t test, const QString &step, const QString &hint) {
        g->addWidget(new QLabel(QString("<b>%1</b>  %2").arg(step, label)), r, 0);
        auto *on = new QPushButton(tr("On"));
        auto *off = new QPushButton(tr("Off"));
        connect(on, &QPushButton::clicked, this, [=] { run(test, step, label + " ON", 1); });
        connect(off, &QPushButton::clicked, this, [=] { run(test, step, label + " OFF", 0); });
        g->addWidget(on, r, 1);
        g->addWidget(off, r, 2);
        auto *l = new QLabel(hint);
        l->setWordWrap(true);
        g->addWidget(l, r, 3);
        r++;
    };
    toggle(tr("Link LED (GP1)"), AOP_T_LED, "1.3", tr("RJ45 right LED follows."));
    toggle(tr("Reset pull (GP7)"), AOP_T_RST_PULL, "1.4", tr("Meter on J_RST_MB pads 1-2: < 10 ohm on, open off."));
    toggle(tr("C3_EN (GP6)"), AOP_T_C3_EN, "1.5", tr("Meter on J_C3 pad 3: Off = held low, On = released."));
    g->addWidget(new QLabel(tr("Frames per loop test")), r, 0);
    frames_ = new QSpinBox;
    frames_->setRange(10, 60000);
    frames_->setValue(1000);
    g->addWidget(frames_, r++, 1);
    auto loop = [&](const QString &label, uint8_t test, const QString &step, const QString &hint) {
        g->addWidget(new QLabel(QString("<b>%1</b>  %2").arg(step, label)), r, 0);
        auto *b = new QPushButton(tr("Run"));
        connect(b, &QPushButton::clicked, this, [=] { run(test, step, label, 0, uint16_t(frames_->value())); });
        g->addWidget(b, r, 1);
        auto *l = new QLabel(hint);
        l->setWordWrap(true);
        g->addWidget(l, r, 3);
        r++;
    };
    loop(tr("UART1 loopback"), AOP_T_UART1_LOOP, "1.6", tr("Wire J_TEST pad 7 to pad 8."));
    loop(tr("UART0 loopback (Cat6)"), AOP_T_UART0_LOOP, "1.7", tr("Loopback plug RJ45 pin 1-2 (or wire J_TEST pad 5 to 6)."));
    g->addWidget(new QLabel(tr("<b>1.8</b>  SYNC loopback (3 s)")), r, 0);
    auto *sync = new QPushButton(tr("Run"));
    connect(sync, &QPushButton::clicked, this, [this] { run(AOP_T_SYNC_LOOP, "1.8", tr("SYNC loopback"), 0, 3); });
    g->addWidget(sync, r, 1);
    g->addWidget(new QLabel(tr("Loopback plug RJ45 pin 1-7. Never bridge pin 4 (5 V).")), r++, 3);
    g->setColumnStretch(3, 1);
    g->setRowStretch(r, 1);
    return w;
}

QWidget *BoardTest::buildFpga()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    auto *gb = new QGroupBox(tr("Bitstream (stored in the RP flash, A/B slots with rollback)"));
    auto *g = new QGridLayout(gb);
    auto *up = new QPushButton(tr("Upload .bit / .bin ... (2.1)"));
    connect(up, &QPushButton::clicked, this, &BoardTest::uploadBitstream);
    g->addWidget(up, 0, 0);
    upBar_ = new QProgressBar;
    upBar_->setRange(0, 100);
    upBar_->setValue(0);
    g->addWidget(upBar_, 0, 1, 1, 2);
    auto *info = new QPushButton(tr("Slot info"));
    connect(info, &QPushButton::clicked, this, [this] { run(AOP_T_FPGA_SLOT, "2.1", tr("Bitstream slots"), 0); });
    g->addWidget(info, 1, 0);
    auto *rb = new QPushButton(tr("Roll back to the other slot"));
    connect(rb, &QPushButton::clicked, this, [this] {
        if (QMessageBox::question(this, tr("Roll back"), tr("Make the previous bitstream active again?")) == QMessageBox::Yes)
            run(AOP_T_FPGA_SLOT, "2.1", tr("Bitstream rollback"), 1);
    });
    g->addWidget(rb, 1, 1);
    slotLbl_ = new QLabel(tr("Slots: -"));
    g->addWidget(slotLbl_, 1, 2);
    v->addWidget(gb);

    auto *cb = new QGroupBox(tr("Configuration and clock"));
    auto *c = new QGridLayout(cb);
    c->addWidget(new QLabel(tr("Fallback clock on CCLK (MHz)")), 0, 0);
    clkMhz_ = new QSpinBox;
    clkMhz_->setRange(1, 50);
    clkMhz_->setValue(10);
    c->addWidget(clkMhz_, 0, 1);
    auto *cfg = new QPushButton(tr("Configure FPGA (2.2-2.4)"));
    connect(cfg, &QPushButton::clicked, this, [this] {
        fallbackHz_ = uint32_t(clkMhz_->value()) * 1000000u;
        run(AOP_T_FPGA_CONFIG, "2.3", tr("FPGA configuration"), 0, 0, fallbackHz_);
    });
    c->addWidget(cfg, 1, 0);
    auto *rep = new QPushButton(tr("Configure 100x (2.5)"));
    connect(rep, &QPushButton::clicked, this, [this] {
        fallbackHz_ = uint32_t(clkMhz_->value()) * 1000000u;
        for (int i = 0; i < 100; i++) run(AOP_T_FPGA_CONFIG, "2.5", tr("FPGA configuration %1/100").arg(i + 1), 0, 0, fallbackHz_);
    });
    c->addWidget(rep, 1, 1);
    auto *clk = new QPushButton(tr("Set fallback clock (4.1)"));
    connect(clk, &QPushButton::clicked, this, [this] {
        fallbackHz_ = uint32_t(clkMhz_->value()) * 1000000u;
        run(AOP_T_FALLBACK_CLK, "4.1", tr("Fallback clock %1 MHz").arg(clkMhz_->value()), 0, 0, fallbackHz_);
    });
    c->addWidget(clk, 1, 2);
    clockLbl_ = new QLabel(tr("OSC / CLK counters: start the touch-test stream (tab 4) to measure."));
    c->addWidget(clockLbl_, 2, 0, 1, 3);
    v->addWidget(cb);

    auto *lb = new QGroupBox(tr("FPGA <-> RP parallel link (GP28-39)"));
    auto *l = new QGridLayout(lb);
    auto *walk = new QPushButton(tr("Walking 1/0 (3.1)"));
    connect(walk, &QPushButton::clicked, this, [this] { run(AOP_T_LINK_WALK, "3.1", tr("Link walk")); });
    l->addWidget(walk, 0, 0);
    auto *echo = new QPushButton(tr("ACK/CMD echo (3.2)"));
    connect(echo, &QPushButton::clicked, this, [this] { run(AOP_T_LINK_ECHO, "3.2", tr("Link echo")); });
    l->addWidget(echo, 0, 1);
    auto *prbs = new QPushButton(tr("PRBS (3.3)"));
    prbsSecs_ = new QSpinBox;
    prbsSecs_->setRange(1, 60);
    prbsSecs_->setValue(10);
    prbsSecs_->setSuffix(tr(" s"));
    connect(prbs, &QPushButton::clicked, this, [this] {
        run(AOP_T_LINK_PRBS, "3.3", tr("Link PRBS %1 s").arg(prbsSecs_->value()), 0, uint16_t(prbsSecs_->value()));
    });
    l->addWidget(prbs, 0, 2);
    l->addWidget(prbsSecs_, 0, 3);
    v->addWidget(lb);
    auto *n = new QLabel(tr("FPGA commands are refused by the card while its 3V3 rail is below 3.0 V (result 5)."));
    n->setWordWrap(true);
    v->addWidget(n);
    v->addStretch(1);
    return w;
}

QWidget *BoardTest::buildTouch()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    auto *h = new QHBoxLayout;
    streamBtn_ = new QPushButton(tr("Start stream"));
    streamBtn_->setCheckable(true);
    connect(streamBtn_, &QPushButton::toggled, this, &BoardTest::setStream);
    h->addWidget(streamBtn_);
    auto *rst = new QPushButton(tr("Reset lamps"));
    connect(rst, &QPushButton::clicked, this, &BoardTest::resetTouch);
    h->addWidget(rst);
    touchInfo_ = new QLabel(tr("Configure the FPGA first. Touch each line through 1 kOhm: slot fingers to 5 V (needs the "
                               "245s), J_SPK_MB pads to 5 V, J_X16 pads to 3V3 only."));
    touchInfo_->setWordWrap(true);
    h->addWidget(touchInfo_, 1);
    v->addLayout(h);
    auto *legend = new QLabel(tr("Grey = low, blue = high, green = changed once or more (touched), red = many changes "
                                 "while untouched (floating / bridged?)"));
    v->addWidget(legend);

    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    auto *inner = new QWidget;
    auto *iv = new QVBoxLayout(inner);
    lamp_.resize(kLampCount);
    last_.fill(-1, kLampCount);
    changes_.fill(0, kLampCount);
    auto group = [&](const QString &title, int first, int count, const char *const *names, int cols) {
        auto *gb = new QGroupBox(title);
        auto *g = new QGridLayout(gb);
        g->setSpacing(4);
        for (int i = 0; i < count; i++) {
            auto *l = new QLabel(names[i]);
            l->setObjectName("lamp");
            l->setAlignment(Qt::AlignCenter);
            l->setMinimumWidth(64);
            l->setProperty("state", "off");
            lamp_[first + i] = l;
            g->addWidget(l, i / cols, i % cols);
        }
        iv->addWidget(gb);
    };
    group(tr("Slot lines via FPGA (5.1 - need the 245s)"), kSlotFirst, 44, kFpgaLines, 11);
    group(tr("Slot lines via RP (5.1 - need the 245s)"), kRpFirst, 10, kRpLines, 11);
    group(tr("Speaker (J_SPK_MB pads, 5 V through 1k)"), kSpkFirst, 2, kFpgaLines + kSpkFirst, 11);
    group(tr("J_X16 16-bit header (6.1 - 3.3 V ONLY)"), kX16First, 34, kFpgaLines + kX16First, 11);
    iv->addStretch(1);
    scroll->setWidget(inner);
    v->addWidget(scroll, 1);
    auto *mark = new QPushButton(tr("Record touch-test result"));
    connect(mark, &QPushButton::clicked, this, [this] {
        QStringList ok, none, many;
        for (int i = 0; i < kLampCount; i++) {
            const QString n = i < kFpgaCount ? kFpgaLines[i] : kRpLines[i - kRpFirst];
            (changes_[i] == 0 ? none : changes_[i] > 40 ? many : ok) << n;
        }
        record("5/6", tr("Touch test"), many.isEmpty() && !ok.isEmpty(),
               tr("touched %1; untouched %2; suspicious %3").arg(ok.join(' '), none.join(' '), many.join(' ')));
    });
    v->addWidget(mark);
    return w;
}

// ------------------------------------------------------------------ link
void BoardTest::setLink(Link *link)
{
    link_ = link;
    queue_.clear();
    busy_ = false;
    uploading_ = false;
    upStage_ = 0;
    timeout_.stop();
    if (!link) {
        header_->setText(tr("Not connected - connect the ISA card (RP2350B USB-C) in the main window first."));
        if (streamBtn_->isChecked()) { streamBtn_->blockSignals(true); streamBtn_->setChecked(false); streamBtn_->blockSignals(false); }
        streaming_ = false;
        streamBtn_->setText(tr("Start stream"));
        for (int i = 0; i < 8; i++) rails_->setItem(i, 1, item("-")), rails_->setItem(i, 3, item(""));
    }
}

void BoardTest::run(uint8_t test, const QString &step, const QString &name, uint8_t a8, uint16_t a16, uint32_t a32)
{
    if (!link_) { header_->setText(tr("Not connected - connect the card in the main window first.")); return; }
    Pending p{};
    p.cmd.test = test;
    p.cmd.arg8 = a8;
    p.cmd.arg16 = a16;
    p.cmd.arg32 = a32;
    p.step = step;
    p.name = name;
    queue_.enqueue(p);
    sendNext();
}

void BoardTest::sendNext()
{
    if (busy_ || queue_.isEmpty() || !link_ || uploading_) return;
    current_ = queue_.dequeue();
    busy_ = true;
    link_->send(AOP_NODE_ISA, AOP_TEST_CMD, &current_.cmd, sizeof current_.cmd);
    int ms = 5000;
    if (current_.cmd.test == AOP_T_LINK_PRBS) ms = 5000 + current_.cmd.arg16 * 1000;
    if (current_.cmd.test == AOP_T_SYNC_LOOP) ms = 5000 + current_.cmd.arg16 * 1000;
    if (current_.cmd.test == AOP_T_UART0_LOOP || current_.cmd.test == AOP_T_UART1_LOOP) ms = 5000 + current_.cmd.arg16 * 3;
    timeout_.start(ms);
}

void BoardTest::onFrame(const Frame &f)
{
    if (f.hdr.src != AOP_NODE_ISA) return;
    auto take = [&](auto &out) {
        if (f.payload.size() < int(sizeof out)) return false;
        std::memcpy(&out, f.payload.constData(), sizeof out);
        return true;
    };
    switch (f.hdr.type) {
    case AOP_DEVICE_INFO: {
        aop_device_info_t d;
        if (!take(d)) break;
        QString u;
        for (int i = 0; i < 8; i++) u += QString("%1").arg(d.uid[i], 2, 16, QChar('0')).toUpper();
        uid_ = u;
        hwRev_ = hwRevText(d.node, d.hw_rev);
        char b[17] = {};
        std::memcpy(b, d.fw_build, 16);
        fw_ = QString("%1.%2.%3 %4").arg(d.fw_major).arg(d.fw_minor).arg(d.fw_patch).arg(b);
        header_->setText(tr("ISA card %1   board ID %2   firmware %3   report: %4")
                             .arg(hwRev_, uid_, fw_, QDir::toNativeSeparators(reportPath())));
        break;
    }
    case AOP_TEST_RESULT: { aop_test_result_t r; if (take(r)) onResult(r); break; }
    case AOP_SLOT_SNAPSHOT: { aop_slot_snapshot_t s; if (take(s)) onSnapshot(s); break; }
    case AOP_FW_STATUS: { aop_fw_status_t s; if (take(s)) onFwStatus(s); break; }
    default: break;
    }
}

void BoardTest::onResult(const aop_test_result_t &r)
{
    if (!busy_ || r.test != current_.cmd.test) return;
    timeout_.stop();
    busy_ = false;
    const Pending p = current_;
    bool pass = r.pass;
    QString val;
    switch (r.test) {
    case AOP_T_ADC: {
        bool ok = true;
        QStringList parts;
        for (int i = 0; i < 8; i++) {
            rails_->setItem(i, 1, item(mv(r.v[i])));
            const RailSpec &s = kRails[i];
            if (s.hi) {
                const bool in = r.v[i] >= s.lo && r.v[i] <= s.hi;
                ok &= in;
                auto *it = item(in ? tr("PASS") : tr("FAIL"));
                it->setForeground(in ? QColor("#2E8B57") : QColor("#D04040"));
                rails_->setItem(i, 3, it);
            }
            parts << QString("%1 %2").arg(s.name, mv(r.v[i]));
        }
        pass = ok;
        val = parts.join(", ");
        break;
    }
    case AOP_T_UART0_LOOP: case AOP_T_UART1_LOOP:
        val = tr("%1 ok, %2 errors").arg(r.v[0]).arg(r.v[1]);
        break;
    case AOP_T_SYNC_LOOP:
        val = tr("%1 edges, period %2 s").arg(r.v[0]).arg(r.v[1] / 1e6, 0, 'f', 6);
        break;
    case AOP_T_FPGA_CONFIG:
        val = tr("%1; %2 ms, %3 bytes").arg(tr(fpgaErr(r.v[0]))).arg(r.v[1]).arg(r.v[2]);
        if (r.v[0] == 0) val += r.v[4] ? tr(" - MONITOR design running (POST, beeps, vitals, logic analyser)")
                                       : tr(" - test design (link tests / touch test)");
        if (r.v[0] == 5) val += tr(" (card 3V3 %1)").arg(mv(r.v[3]));
        if (!pass) {   // tests that need a configured FPGA are pointless now: skip them
            QQueue<Pending> keep;
            QStringList skipped;
            for (const Pending &q : queue_) {
                const uint8_t t = q.cmd.test;
                if (t == AOP_T_LINK_WALK || t == AOP_T_LINK_ECHO || t == AOP_T_LINK_PRBS) skipped << q.step;
                else keep.enqueue(q);
            }
            queue_ = keep;
            if (!skipped.isEmpty()) val += tr(" - skipped %1").arg(skipped.join(", "));
        }
        break;
    case AOP_T_FALLBACK_CLK:
        val = pass ? tr("%1 Hz").arg(p.cmd.arg32) : tr(fpgaErr(r.v[0]));
        break;
    case AOP_T_FPGA_SLOT: {
        const char *n[] = {"A", "B"};
        const QString act = r.v[0] < 0 ? tr("none") : n[r.v[0] & 1];
        val = tr("active %1; A %2 bytes (seq %3); B %4 bytes (seq %5)").arg(act).arg(r.v[1]).arg(r.v[3]).arg(r.v[2]).arg(r.v[4]);
        if (p.cmd.arg8 == 1) val += r.v[5] == 0 ? tr("; rolled back") : tr("; rollback FAILED");
        slotLbl_->setText(val);
        break;
    }
    case AOP_T_LINK_WALK: {
        QStringList bad;
        const char *ln[10] = {"D0", "D1", "D2", "D3", "D4", "D5", "D6", "D7", "STB", "REQ"};
        for (int i = 0; i < 10; i++)
            if (!((r.v[0] >> i) & 1) || !((r.v[1] >> i) & 1)) bad << ln[i];
        val = bad.isEmpty() ? tr("all 10 lines high and low") : tr("stuck/bridged: %1").arg(bad.join(' '));
        break;
    }
    case AOP_T_LINK_ECHO:
        val = tr("pattern mask %1 (F = all four)").arg(r.v[0], 0, 16);
        break;
    case AOP_T_LINK_PRBS:
        val = tr("%1 bytes, %2 errors, %3 kB/s").arg(r.v[0]).arg(r.v[1]).arg(r.v[2]);
        break;
    case AOP_T_SNAPSHOT_STREAM:
        val = streaming_ ? tr("stream on") : tr("stream off");
        break;
    default:
        val = tr("done");
        break;
    }
    if (!p.step.isEmpty()) record(p.step, p.name, pass, val);
    sendNext();
}

void BoardTest::onSnapshot(const aop_slot_snapshot_t &s)
{
    if (!streaming_) return;
    if (!s.fpga_done) touchInfo_->setText(tr("FPGA not configured (DONE low) - RP lines only. Configure it on tab 3."));
    else if (!s.frame_ok) touchInfo_->setText(tr("FPGA configured but no snapshot frame - run the link tests (3.1-3.3)."));
    else touchInfo_->setText(tr("Streaming. Touch each line through 1 kOhm."));
    for (int i = 0; i < kLampCount; i++) {
        int lvl;
        if (i < kFpgaCount) {
            if (!s.frame_ok) continue;
            lvl = (s.fpga_bits[i / 32] >> (i % 32)) & 1;
        } else {
            lvl = (s.rp_bits >> (i - kRpFirst)) & 1;
        }
        if (last_[i] >= 0 && lvl != last_[i]) changes_[i]++;
        last_[i] = lvl;
        const char *st = changes_[i] > 40 ? "many" : changes_[i] ? (lvl ? "seenhi" : "seen") : (lvl ? "hi" : "off");
        setLamp(lamp_[i], st);
    }
    if (s.frame_ok && s.window_clocks) {
        const double osc = double(s.osc_count) * fallbackHz_ / s.window_clocks / 1e6;
        const double clk = double(s.clk_count) * fallbackHz_ / s.window_clocks / 1e6;
        clockLbl_->setText(tr("OSC %1 MHz (4.2: 14.318)   bus CLK %2 MHz (4.3: 4.77-8.33)   - in a PC only; based on a "
                              "%3 MHz fallback clock")
                               .arg(osc, 0, 'f', 4).arg(clk, 0, 'f', 3).arg(fallbackHz_ / 1e6));
    }
}

void BoardTest::setStream(bool on)
{
    streaming_ = on;
    streamBtn_->setText(on ? tr("Stop stream") : tr("Start stream"));
    run(AOP_T_SNAPSHOT_STREAM, "", "", on ? 1 : 0);
}

void BoardTest::resetTouch()
{
    last_.fill(-1);
    changes_.fill(0);
    for (auto *l : lamp_) setLamp(l, "off");
}

// ------------------------------------------------------------------ bitstream upload
void BoardTest::uploadBitstream()
{
    if (!link_) { header_->setText(tr("Not connected.")); return; }
    QSettings st;
    const QString fn = QFileDialog::getOpenFileName(this, tr("FPGA bitstream"), st.value("boardtest/bitdir").toString(),
                                                    tr("Bitstreams (*.bit *.bin);;All files (*)"));
    if (fn.isEmpty()) return;
    st.setValue("boardtest/bitdir", QFileInfo(fn).absolutePath());
    QFile f(fn);
    if (!f.open(QIODevice::ReadOnly)) { QMessageBox::warning(this, tr("Upload"), f.errorString()); return; }
    QString info;
    image_ = bitToBin(f.readAll(), &info);
    if (image_.isEmpty() || image_.size() > int(1020 * 1024)) {
        QMessageBox::warning(this, tr("Upload"), tr("Bitstream size %1 bytes is not valid.").arg(image_.size()));
        return;
    }
    aop_fw_begin_t b{};
    b.target = 1;
    b.size = uint32_t(image_.size());
    b.crc32 = aop_crc32(reinterpret_cast<const uint8_t *>(image_.constData()), size_t(image_.size()), 0);
    upOffset_ = 0;
    uploading_ = true;
    upStage_ = 1;
    upBar_->setValue(0);
    record("2.1", tr("Upload %1").arg(QFileInfo(fn).fileName()), true,
           tr("%1 bytes, CRC32 %2%3").arg(image_.size()).arg(b.crc32, 8, 16, QChar('0'))
               .arg(info.isEmpty() ? QString() : " (" + info + ")"));
    link_->send(AOP_NODE_ISA, AOP_FW_BEGIN, &b, sizeof b);
    timeout_.start(10000);
}

void BoardTest::uploadChunk()
{
    const uint32_t n = qMin<uint32_t>(AOP_FW_CHUNK_MAX, uint32_t(image_.size()) - upOffset_);
    QByteArray p(4, 0);
    std::memcpy(p.data(), &upOffset_, 4);
    p += image_.mid(int(upOffset_), int(n));
    link_->send(AOP_NODE_ISA, AOP_FW_CHUNK, p.constData(), uint16_t(p.size()));
    timeout_.start(10000);
}

void BoardTest::onFwStatus(const aop_fw_status_t &s)
{
    if (!uploading_ || !link_) return;
    timeout_.stop();
    static const char *names[] = {"OK", "bad size", "bad offset", "flash error", "CRC error", "not started", "done"};
    if (s.status != AOP_FWS_OK) {
        uploading_ = false;
        upStage_ = 0;
        record("2.1", tr("Bitstream upload"), false, tr("card reported: %1 at offset %2").arg(names[s.status < 7 ? s.status : 0]).arg(s.offset));
        sendNext();
        return;
    }
    switch (upStage_) {
    case 1:   // BEGIN accepted
        upStage_ = 2;
        uploadChunk();
        break;
    case 2:   // chunk at upOffset_ accepted
        upOffset_ += qMin<uint32_t>(AOP_FW_CHUNK_MAX, uint32_t(image_.size()) - upOffset_);
        upBar_->setValue(int(100.0 * upOffset_ / image_.size()));
        if (upOffset_ < uint32_t(image_.size())) {
            uploadChunk();
        } else {
            upStage_ = 3;
            link_->send(AOP_NODE_ISA, AOP_FW_END);
            timeout_.start(20000);
        }
        break;
    default:  // END accepted
        uploading_ = false;
        upStage_ = 0;
        upBar_->setValue(100);
        record("2.1", tr("Bitstream upload"), true, tr("stored and CRC checked by the card - now active"));
        run(AOP_T_FPGA_SLOT, "2.1", tr("Bitstream slots"), 0);
        break;
    }
}

// ------------------------------------------------------------------ sequence / report
void BoardTest::runBench()
{
    if (!link_) { header_->setText(tr("Not connected.")); return; }
    fallbackHz_ = uint32_t(clkMhz_->value()) * 1000000u;
    run(AOP_T_ADC, "1.2", tr("Rail ADCs"));
    run(AOP_T_FPGA_SLOT, "2.1", tr("Bitstream slots"), 0);
    run(AOP_T_FPGA_CONFIG, "2.3", tr("FPGA configuration"), 0, 0, fallbackHz_);
    run(AOP_T_LINK_WALK, "3.1", tr("Link walk"));
    run(AOP_T_LINK_ECHO, "3.2", tr("Link echo"));
    run(AOP_T_LINK_PRBS, "3.3", tr("Link PRBS %1 s").arg(prbsSecs_->value()), 0, uint16_t(prbsSecs_->value()));
}

QString BoardTest::reportPath() const
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/board-tests/ISA_" + uid_ + ".csv";
}

void BoardTest::record(const QString &step, const QString &name, bool pass, const QString &values)
{
    const QDateTime now = QDateTime::currentDateTime();
    const int r = results_->rowCount();
    results_->insertRow(r);
    results_->setItem(r, 0, item(now.toString("HH:mm:ss")));
    results_->setItem(r, 1, item(step));
    results_->setItem(r, 2, item(name));
    auto *res = item(pass ? tr("PASS") : tr("FAIL"));
    res->setForeground(pass ? QColor("#2E8B57") : QColor("#D04040"));
    results_->setItem(r, 3, res);
    results_->setItem(r, 4, item(values));
    results_->scrollToBottom();

    const QString path = reportPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    const bool fresh = !f.exists();
    if (f.open(QIODevice::Append | QIODevice::Text)) {
        QTextStream out(&f);
        auto q = [](QString s) { return "\"" + s.replace('"', "\"\"") + "\""; };
        if (fresh) out << "date,board_id,hw_rev,firmware,step,test,result,values\n";
        out << now.toString(Qt::ISODate) << ',' << uid_ << ',' << q(hwRev_) << ',' << q(fw_) << ',' << q(step) << ','
            << q(name) << ',' << (pass ? "PASS" : "FAIL") << ',' << q(values) << '\n';
    }
}

void BoardTest::exportHtml()
{
    const QString fn = QFileDialog::getSaveFileName(this, tr("Export report"),
                                                    QFileInfo(reportPath()).absolutePath() + "/ISA_" + uid_ + ".html",
                                                    tr("HTML (*.html)"));
    if (fn.isEmpty()) return;
    QFile f(fn);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return;
    QTextStream o(&f);
    o << "<!doctype html><meta charset=utf-8><title>ISA board " << uid_ << "</title>"
      << "<style>body{font-family:sans-serif}td,th{border:1px solid #999;padding:3px 6px}table{border-collapse:collapse}"
         ".p{color:#1a7f37}.f{color:#c00;font-weight:bold}</style>"
      << "<h2>ATX OVP ISA card " << hwRev_.toHtmlEscaped() << " - board " << uid_ << "</h2><p>Firmware "
      << fw_.toHtmlEscaped() << ", exported " << QDateTime::currentDateTime().toString(Qt::ISODate)
      << "</p><table><tr><th>Time<th>Plan #<th>Test<th>Result<th>Values</tr>";
    for (int r = 0; r < results_->rowCount(); r++) {
        const bool pass = results_->item(r, 3)->text() == tr("PASS");
        o << "<tr><td>" << results_->item(r, 0)->text() << "<td>" << results_->item(r, 1)->text().toHtmlEscaped() << "<td>"
          << results_->item(r, 2)->text().toHtmlEscaped() << "<td class=" << (pass ? "p" : "f") << ">"
          << results_->item(r, 3)->text() << "<td>" << results_->item(r, 4)->text().toHtmlEscaped() << "</tr>";
    }
    o << "</table>";
}
