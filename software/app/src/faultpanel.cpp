#include "faultpanel.h"
#include "isasignals.h"
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHelpEvent>
#include <QHideEvent>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QToolTip>
#include <QVBoxLayout>
#include <cstring>

static qint64 ms() { return QDateTime::currentMSecsSinceEpoch(); }
static const int kLook = 600, kBoot = 7000, kWatch = 3000, kLast = 600;       // ms

static QString finger(int line)
{
    const int i = line >= 0 && line < 96 && *kCapLine[line] ? isaSignalIndex(kCapLine[line]) : -1;
    return i < 0 ? QString() : QString(isaSignals()[i].finger);
}

// ------------------------------------------------------------------ picture of the slot, seen from above, back of the PC on the left
class SlotView : public QWidget {
public:
    explicit SlotView(QWidget *parent = nullptr) : QWidget(parent)
    {
        for (int l = 0; l < bl::COUNT; l++) at_.insert(finger(l), l);
        setMinimumSize(240, 122);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
    void set(const BusScan::LineState *s) { for (int i = 0; i < 96; i++) st_[i] = s ? s[i] : BusScan::NotThere; update(); }
    static QString word(int s)
    {
        switch (s) {
        case BusScan::Moves: return FaultPanel::tr("moves, looks fine");
        case BusScan::OnlyLow: return FaultPanel::tr("was low all the time, which can be normal");
        case BusScan::OnlyHigh: return FaultPanel::tr("was high all the time, which can be normal");
        case BusScan::Bad: return FaultPanel::tr("faulty");
        case BusScan::Doubt: return FaultPanel::tr("suspect");
        default: return FaultPanel::tr("not seen");
        }
    }
protected:
    QRectF box(char row, int n) const                        // row B and D are above, A and C below; 31 + 18 contacts
    {
        const double w = (width() - 34.0) / 51;
        const bool ext = row == 'C' || row == 'D';
        return {24 + w * (n - 1 + (ext ? 33 : 0)), row == 'B' || row == 'D' ? 24.0 : 62.0, w - 2, 30};
    }
    bool event(QEvent *e) override
    {
        if (e->type() == QEvent::ToolTip) {
            auto *h = static_cast<QHelpEvent *>(e);
            for (auto i = at_.cbegin(); i != at_.cend(); ++i)
                if (box(i.key()[0].toLatin1(), i.key().mid(1).toInt()).adjusted(-1, -1, 1, 1).contains(h->pos())) { QToolTip::showText(h->globalPos(), FaultPanel::lineName(i.value()) + ": " + word(st_[i.value()]), this); return true; }
            QToolTip::hideText();
            return true;
        }
        return QWidget::event(e);
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QFont f = font();
        f.setPixelSize(9);
        p.setFont(f);
        static const QColor col[] = {QColor(0x2C, 0x30, 0x36), QColor(0x2E, 0x8B, 0x57), QColor(0x3A, 0x4A, 0x66), QColor(0x5A, 0x7A, 0xB0), QColor(0xE0, 0x40, 0x40), QColor(0xFF, 0xC9, 0x4D)};
        for (const char row : {'B', 'A', 'D', 'C'})
            for (int n = 1; n <= (row < 'C' ? 31 : 18); n++) {
                const QRectF r = box(row, n);
                const int l = at_.value(QString("%1%2").arg(row).arg(n), -1), s = l < 0 ? int(BusScan::NotThere) : st_[l];
                p.setPen(Qt::NoPen);
                p.setBrush(l < 0 ? QColor(0x1B, 0x1D, 0x21) : col[s]);
                p.drawRoundedRect(r, 2, 2);
                if (n == 1 || n % 10 == 0) { p.setPen(QColor(0x8A, 0x90, 0x99)); p.drawText(QRectF(r.center().x() - 14, r.top() < 40 ? 8 : 94, 28, 12), Qt::AlignCenter, QString("%1%2").arg(row).arg(n)); }
            }
        struct { QColor c; QString t; } const key[] = {{col[4], FaultPanel::tr("faulty")}, {col[5], FaultPanel::tr("suspect")}, {col[1], FaultPanel::tr("moves")}, {col[3], FaultPanel::tr("always high")}, {col[2], FaultPanel::tr("always low")}, {col[0], FaultPanel::tr("not seen")}};
        double x = 24;
        f.setPixelSize(11);
        p.setFont(f);
        for (const auto &k : key) {
            p.setPen(Qt::NoPen); p.setBrush(k.c); p.drawRoundedRect(QRectF(x, 110, 10, 10), 2, 2);
            p.setPen(QColor(0x8A, 0x90, 0x99)); p.drawText(QPointF(x + 14, 119), k.t);
            x += 26 + p.fontMetrics().horizontalAdvance(k.t);
        }
    }
private:
    QMap<QString, int> at_;
    BusScan::LineState st_[96] = {};
};

// ------------------------------------------------------------------ panel
FaultPanel::FaultPanel(QWidget *parent) : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    auto *h = new QHBoxLayout;
    run_ = new QPushButton;
    run_->setObjectName("primary");
    again_ = new QCheckBox(tr("Restart the test PC"));
    again_->setChecked(true);
    again_->setToolTip(tr("Finds much more: every PC begins at the same address after a reset, so the card knows what it should see. Anything not saved on the test PC is lost."));
    slot_ = new QComboBox;
    slot_->addItems({tr("Slot: find out"), tr("8-bit slot"), tr("16-bit slot")});
    slot_->setToolTip(tr("Say which slot the card is in if a read or write line of the 16-bit part may be dead"));
    copy_ = new QPushButton(tr("Copy result"));
    h->addWidget(run_);
    h->addWidget(again_);
    h->addStretch(1);
    v->addLayout(h);
    auto *h2 = new QHBoxLayout;                              // two rows, so that ten panels still fit beside each other
    h2->addWidget(slot_);
    h2->addStretch(1);
    h2->addWidget(copy_);
    v->addLayout(h2);
    head_ = new QLabel;
    head_->setWordWrap(true);
    v->addWidget(head_);
    view_ = new SlotView;
    v->addWidget(view_);
    list_ = new QLabel;
    list_->setWordWrap(true);
    list_->setTextFormat(Qt::RichText);
    list_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    list_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    more_ = new QLabel;
    more_->setObjectName("muted");
    more_->setWordWrap(true);
    auto *in = new QWidget;
    auto *iv = new QVBoxLayout(in);
    iv->setContentsMargins(0, 0, 0, 0);
    iv->addWidget(list_);
    iv->addWidget(more_);
    iv->addStretch(1);
    auto *sc = new QScrollArea;
    sc->setWidget(in);
    sc->setWidgetResizable(true);
    sc->setFrameShape(QFrame::NoFrame);
    v->addWidget(sc, 1);
    clock_.setInterval(50);
    connect(&clock_, &QTimer::timeout, this, &FaultPanel::tick);
    connect(run_, &QPushButton::clicked, this, [this] { running() ? stop(tr("Stopped.")) : start(); });
    connect(copy_, &QPushButton::clicked, this, [this] { QGuiApplication::clipboard()->setText(report()); });
    refresh();
}

void FaultPanel::setSlot(int s) { slot_->setCurrentIndex(s); }
void FaultPanel::setRestart(bool on) { again_->setChecked(on); }

void FaultPanel::setLink(Link *l)
{
    if (running()) stop(tr("The connection to the card ended before the test was done."));
    link_ = l;
    st_ = {};
    slot5_ = -1;
    refresh();                                               // the status itself comes by the question of the fast capture
}

void FaultPanel::onFrame(const Frame &f)
{
    if (f.hdr.type == AOP_STREAM_STATUS && f.payload.size() >= int(sizeof st_)) { std::memcpy(&st_, f.payload.constData(), sizeof st_); if (!running()) refresh(); }
    if (f.hdr.type == AOP_SLOT_RAILS && f.payload.size() >= int(sizeof(aop_slot_rails_t))) { aop_slot_rails_t r; std::memcpy(&r, f.payload.constData(), sizeof r); slot5_ = r.mv[AOP_SR_P5]; }
    if (f.hdr.type == AOP_BUS_VITALS && phase_ == Last && f.payload.size() >= int(sizeof(aop_bus_vitals_t)) && !pc_) {
        aop_bus_vitals_t v;
        std::memcpy(&v, f.payload.constData(), sizeof v);
        scan_.setClocks(v.clk_hz, v.osc_hz);
    }
}

int FaultPanel::source() const
{
    if (qobject_cast<SimLink *>(link_)) return CapEngine::Sim;
    if (!st_.gateware || (st_.gateware & 0xF0) == 0x40) return -1;
    return (st_.usb & 3) == 3 ? int(CapEngine::Usb) : (st_.net & 3) == 3 ? int(CapEngine::Net) : -1;
}

void FaultPanel::start()
{
    if (running()) return;
    judged_ = false;
    found_.clear();
    why_.clear();
    view_->set(nullptr);
    const auto no = [this](const QString &t) { why_ = t; refresh(); };
    if (!link_) return no(tr("Connect the card first."));
    if (slot5_ >= 0 && slot5_ < 4000) return no(tr("There is no +5 V in the slot (%1 V). Switch the test PC on first.").arg(slot5_ / 1000.0, 0, 'f', 2));
    const int src = source();
    if (src < 0) {
        link_->send(AOP_NODE_ISA, AOP_STREAM_CFG);           // ask again: the cable may have been plugged in since
        return no(!st_.gateware ? tr("The card has not said that it can record. Its FPGA must be running, and it must be a card of revision 15 or later. Try again in a moment.")
                                : (st_.gateware & 0xF0) == 0x40 ? tr("The card is loaded with the graphics design, which can't record signals.")
                                                                : tr("This test needs the card's USB 2.0 port or a gigabit Ethernet cable to this computer, besides the control cable. Connect one of them and try again."));
    }
    if (before) before();
    restart_ = again_->isChecked();
    scan_.clear();
    cyc_ = sta_ = 0;
    { std::lock_guard<std::mutex> g(store_.m); store_.clear(); store_.setFilter([] { CapFilter f; f.kinds = 0; return f; }()); }
    cyc_ = store_.cyc.end(); sta_ = store_.st.end();
    CapEngine::Setup s;
    s.source = CapEngine::Source(src);
    std::memcpy(s.card, st_.ip, 4);
    if (st_.port) s.port = st_.port;
    pc_.reset();
    if (src == CapEngine::Sim) {
        const BusFault bf = simFaults()[sim_].second;
        pc_ = std::make_shared<BusSim>(bf, slot_->currentIndex() != BusScan::Slot8);
        cmd_ = std::make_shared<std::atomic<int>>(2);
        s.sim = [pc = pc_, cmd = cmd_](std::vector<uint8_t> &o, uint32_t ticks) {
            const int c = cmd->exchange(0);
            if (c & 3) pc->records(c & 2);
            if (c & 4) pc->restart();
            pc->block(o, ticks);
        };
    }
    configure(true);
    engine_.start(s);
    go(Wait);
    clock_.start();
}

// First off, then on: the card sends all lines once whenever the line changes are switched on.
void FaultPanel::configure(bool all)
{
    scan_.full(all);
    if (pc_) { cmd_->fetch_or(all ? 2 : 1); return; }
    if (!link_) return;
    aop_stream_cfg_t c{};
    c.dest = source() == CapEngine::Usb ? AOP_STD_USB : AOP_STD_NET;
    c.kinds = 15;
    c.flags = AOP_STF_MASK;
    for (int l = 0; l < bl::COUNT; l++) if (all ? l != bl::CLK && l != bl::OSC : BusSim::slow(l)) c.mask[l / 8] |= uint8_t(1u << (l % 8));
    link_->send(AOP_NODE_ISA, AOP_STREAM_CFG, &c, sizeof c);
    c.sources = AOP_STS_CYCLES | AOP_STS_LINES;
    link_->send(AOP_NODE_ISA, AOP_STREAM_CFG, &c, sizeof c);
}

void FaultPanel::go(Phase p)
{
    phase_ = p;
    since_ = ms();
    if (p == Boot) {
        configure(false);
        scan_.setRestart(restart_);
        if (restart_) { if (pc_) cmd_->fetch_or(4); if (restartPc) restartPc(); }
    }
    if (p == Last) configure(true);
    refresh();
}

void FaultPanel::tick()
{
    {
        std::lock_guard<std::mutex> g(store_.m);
        scan_.add(store_, cyc_, sta_);
    }
    const qint64 t = ms() - since_;
    const QString m = QString::fromStdString(engine_.message());
    if (!engine_.running()) { stop(m.isEmpty() ? tr("The recording ended before the test was done.") : m); return; }
    switch (phase_) {
    case Idle: break;
    case Wait:
        if (scan_.states()) go(Look);
        else if (t > 5000) stop(m.isEmpty() ? tr("Nothing came from the card. Check the USB 2.0 or Ethernet cable, and the firewall of this computer for Ethernet.") : m);
        break;
    case Look: if (t > kLook) go(Boot); break;
    case Boot: if (t > (restart_ ? kBoot : kWatch)) go(Last); break;
    case Last: if (t > kLast) finish(); break;
    }
    if (running() && t / 1000 != (t - clock_.interval()) / 1000) refresh();
}

void FaultPanel::stop(const QString &why)
{
    if (!running()) return;
    engine_.stop();
    clock_.stop();
    phase_ = Idle;
    if (link_ && !pc_) {                                     // back to what the card sends after power-up
        aop_stream_cfg_t c{};
        c.sources = AOP_STS_CYCLES; c.dest = AOP_STD_NET | AOP_STD_USB; c.kinds = 7;
        link_->send(AOP_NODE_ISA, AOP_STREAM_CFG, &c, sizeof c);
    }
    if (!why.isEmpty()) why_ = why;
    refresh();
}

void FaultPanel::finish()
{
    if (pc_) scan_.setClocks(pc_->clk(), pc_->osc());
    found_ = scan_.evaluate(BusScan::Slot(slot_->currentIndex()));
    judged_ = true;
    view_->set(scan_.lines());
    stop();
    { std::lock_guard<std::mutex> g(store_.m); store_.clear(); }
    pc_.reset();
}

void FaultPanel::hideEvent(QHideEvent *e)
{
    if (running() && !e->spontaneous()) stop(tr("Stopped."));
    QWidget::hideEvent(e);
}

// ------------------------------------------------------------------ words
QString FaultPanel::lineName(int l)
{
    const QString n = kCapLine[l], f = finger(l);
    return f.isEmpty() ? n : tr("%1 (contact %2)").arg(n, f);
}

static QString names(const std::vector<int> &l)
{
    QStringList s;
    for (int i : l) s << FaultPanel::lineName(i);
    return s.join(", ");
}

QString FaultPanel::title(const BusScan::Finding &f) const
{
    using B = BusScan;
    const bool sure = f.sev == B::Fault;
    switch (f.code) {
    case B::StuckLow: return sure ? tr("Held low: %1").arg(names(f.lines)) : tr("Perhaps held low: %1").arg(names(f.lines));
    case B::StuckHigh: return sure ? tr("Always high: %1").arg(names(f.lines)) : tr("Perhaps always high: %1").arg(names(f.lines));
    case B::Shorted: return sure ? tr("Joined together: %1").arg(names(f.lines)) : tr("Perhaps joined together: %1").arg(names(f.lines));
    case B::DataSame: return tr("The data lines SD0 to SD7 never change: always %1h").arg(QString("%1").arg(f.a, 2, 16, QChar('0')).toUpper());
    case B::NoClk: return tr("No bus clock (CLK, contact B20)");
    case B::OddClk: return tr("The bus clock is unusual: %1 MHz").arg(double(f.a) / 1e6, 0, 'f', 2);
    case B::NoOsc: return tr("No 14.318 MHz clock (OSC, contact B30)");
    case B::OddOsc: return tr("The 14.318 MHz clock is wrong: %1 MHz").arg(double(f.a) / 1e6, 0, 'f', 3);
    case B::ResetOn: return tr("The PC never leaves reset (RESET, contact B2, is always high)");
    case B::NoRestart: return tr("The restart did not reach the slot");
    case B::NoCycles: return tr("Nothing happens on the bus");
    case B::Stopped: return f.sev == B::Note ? tr("The PC was quiet at the end") : tr("The PC starts and then stops");
    case B::RestartLoop: return tr("The PC restarts by itself, %1 times during the test").arg(f.a);
    case B::LongWait: return tr("A card held the PC up for %1 µs").arg(f.a);
    case B::CheckSeen: return tr("An error was reported on IOCHCK (contact A1)");
    case B::NoRefresh: return tr("No memory refresh seen");
    case B::BadMemory: return tr("Memory gave back wrong data %L1 times").arg(f.a);
    case B::BadRom: return tr("The BIOS chip did not read the same every time");
    case B::DroppedALot: return tr("Much of the traffic did not get through to this computer");
    }
    return {};
}

QString FaultPanel::detail(const BusScan::Finding &f) const
{
    using B = BusScan;
    QStringList s;
    const auto hex = [](uint64_t a) { return QString("%1h").arg(a, 5, 16, QChar('0')).toUpper().replace("H", "h"); };
    const auto in = [&](int a, int b) { for (int l : f.lines) if (l < a || l >= b) return false; return !f.lines.empty(); };
    const auto has = [&](int l) { return std::find(f.lines.begin(), f.lines.end(), l) != f.lines.end(); };
    switch (f.proof) {
    case B::StartAddress: s << tr("After a reset every PC reads its first bytes from the same place. The address on the slot was wrong in just this."); break;
    case B::StartByte: s << tr("The first byte of nearly every BIOS is EAh. It came out wrong in just this."); break;
    case B::RefreshCount: s << tr("Memory refresh counts through all addresses, and this did not follow."); break;
    case B::AllData: s << tr("Many different bytes went by, and this never changed as it should."); break;
    case B::RestLevel: s << (f.code == B::StuckHigh ? tr("This line should be low most of the time.") : tr("This line should be high most of the time.")); break;
    case B::Partner: s << tr("Another line carries the same signal and did move."); break;
    case B::OtherLines: s << tr("The lines around it moved as they should."); break;
    default: break;
    }
    if (f.code == B::StuckLow || f.code == B::StuckHigh) {
        if (has(bl::IOCHRDY)) s << tr("While IOCHRDY is low the PC waits and does nothing.");
        if (has(bl::IOCHCK)) s << tr("IOCHCK low tells the PC that a card has a memory error.");
        if (in(bl::SA, bl::SD)) s << tr("Look at the address buffers and latches, often 74LS244, 74LS245 or 74LS373 types.");
        else if (in(bl::SD, bl::BALE)) s << tr("Look at the data buffer, often a 74LS245.");
        else if (in(bl::MEMCS16, bl::MASTER + 1)) s << tr("Cards pull this line low, so another card is the first suspect.");
        else if (in(bl::DRQ, bl::DACK)) s << tr("Only a card drives this line. A line without a pull-down can also float high.");
        else s << tr("Look at the buffer or bus controller that drives it.");
        if (f.code == B::StuckHigh) s << tr("A line that is not connected can read high too: clean the slot and look for a broken track.");
    }
    switch (f.code) {
    case B::Shorted: s << tr("Look for a solder bridge, a bent slot contact or a failed buffer. Measure between the two with the PC off."); break;
    case B::DataSame: s << tr("All eight at once points to the data buffer's supply or its enable or direction pin, not to one line."); break;
    case B::NoClk: s << tr("Look at the clock generator and its crystal, and the buffer behind it."); break;
    case B::OddClk: s << tr("Usual is 4.77 to 12 MHz. Check the bus speed setting."); break;
    case B::NoOsc: case B::OddOsc: s << tr("CGA cards and often the PC's timer need it. Look at the 14.318 MHz crystal and its buffer. The PC may run without it."); break;
    case B::ResetOn: s << tr("Check the power good signal, the supply voltages, the reset button and its lead."); break;
    case B::NoRestart: s << tr("The card's reset lead may not be on the motherboard's reset pins. Test again and press the PC's own reset button during the test."); break;
    case B::NoCycles: s << tr("No read and no write, %L1 refreshes. The processor does not start: check the supply voltages, power good, the processor's clock and the processor.").arg(f.a); break;
    case B::Stopped:
        if (f.sev == B::Note) s << tr("The last access was at %1. A PC that waits for a key can look like this.").arg(hex(f.b));
        else s << tr("%L1 reads and writes after the reset, the last at %2. The last POST code tells more. A later PC with its own memory bus can go on without the slot.").arg(f.a).arg(hex(f.b));
        break;
    case B::RestartLoop: s << tr("Check the supply voltages and power good. A BIOS that finds a fault can also do this."); break;
    case B::LongWait: s << tr("It was at address %1, with IOCHRDY low. More than 15 µs disturbs the memory refresh.").arg(hex(f.b)); break;
    case B::CheckSeen: s << tr("A memory card found a parity error, %1 times.").arg(f.a); break;
    case B::NoRefresh: s << (f.sev == B::Note ? tr("Many later motherboards refresh without showing it on the slot.") : tr("Without refresh the memory loses its contents. Look at the timer and the DMA controller.")); break;
    case B::BadMemory:
        s << tr("First at address %1, on %2, out of %L3 bytes checked.").arg(hex(f.b), names(f.lines)).arg(f.c);
        s << (f.sev == B::Note ? tr("A few are normal: the BIOS also tries addresses without memory.") : tr("One data line points to one memory chip, all of them to addresses without memory or to the memory control."));
        break;
    case B::BadRom: s << tr("First at address %1, on %2. Clean the BIOS chip and its socket, then look at the data lines.").arg(hex(f.b), names(f.lines)); break;
    case B::DroppedALot: s << tr("The result still holds, but short events may be missing."); break;
    default: break;
    }
    return s.join(' ');
}

QString FaultPanel::report() const
{
    if (!judged_) return why_;
    static const char *const sev[] = {QT_TR_NOOP("FAULT"), QT_TR_NOOP("SUSPECT"), QT_TR_NOOP("NOTE")};
    QStringList o{tr("Bus fault test, %1").arg(scan_.slot16() ? tr("16-bit slot") : tr("8-bit slot"))};
    o << head_->property("plain").toString();
    for (const auto &f : found_) o << tr(sev[f.sev]) + ": " + title(f) + ". " + detail(f);
    o << more_->text();
    return o.join('\n');
}

void FaultPanel::refresh()
{
    run_->setText(running() ? tr("Stop the test") : tr("Find bus faults"));
    run_->setEnabled(link_ || running());
    again_->setEnabled(!running());
    slot_->setEnabled(!running());
    copy_->setVisible(judged_ && !running());
    if (running()) {
        const qint64 left = (phase_ <= Look ? kLook + (restart_ ? kBoot : kWatch) + kLast : phase_ == Boot ? (restart_ ? kBoot : kWatch) + kLast : kLast) - (ms() - since_);
        head_->setText(phase_ == Wait ? tr("Waiting for the card...") : (phase_ == Boot && restart_ ? tr("The test PC restarts. Watching the bus") : tr("Watching the bus")) + tr(", about %1 s left.").arg(std::max<qint64>(1, (left + 999) / 1000)));
        list_->clear();
        more_->clear();
        return;
    }
    if (!judged_) {
        head_->setText(!why_.isEmpty() ? why_.toHtmlEscaped() : tr("Finds the bus line that a failed part holds low or high, two lines that touch, missing clocks, a PC that stops, and wrong data from memory. The card only listens."));
        list_->clear();
        more_->setText(tr("With another card in the way, take it out first: every card in a slot can hold a line."));
        return;
    }
    int n[3] = {};
    bool line = false;
    for (const auto &f : found_) { n[f.sev]++; line |= f.code <= BusScan::DataSame; }
    const QString plain = n[0] ? tr("Fault found.") : n[1] ? tr("Nothing certain, but something to look at.") : tr("No fault found on the lines the card could judge.");
    head_->setText(QString("<b style='color:%1; font-size:16px'>%2</b>").arg(n[0] ? "#FF5050" : n[1] ? "#FFC94D" : "#4CC36A", plain.toHtmlEscaped()));
    head_->setProperty("plain", plain);
    static const char *const col[] = {"#FF5050", "#FFC94D", "#8A9099"};
    QString h;
    for (const auto &f : found_) h += QString("<p style='margin:6px 0'><b style='color:%1'>%2</b><br>%3</p>").arg(col[f.sev], title(f).toHtmlEscaped(), detail(f).toHtmlEscaped());
    list_->setText(h);
    QStringList m;
    if (line) m << tr("This names the line, not the part. Anything on that line can hold it. Take the other cards out and test again. If it stays, switch the PC off and measure from that contact to ground, then the same on a line beside it: a much lower value means a shorted part.");
    m << tr("%L1 reads and writes and %L2 line changes seen.").arg(scan_.cycles()).arg(scan_.states()) + " " +
             (scan_.startSeen() ? tr("The first read after the reset was seen.") : tr("The first read after a reset was not seen, so address lines can be judged less well. On later motherboards the BIOS is often not on the slot."));
    m << tr("Interrupt lines are shown but not judged: a free one may be high or low. Not covered: weak levels, short spikes, and parts that never reach the slot.");
    more_->setText(m.join("\n\n"));
}

const QVector<QPair<QString, BusFault>> &FaultPanel::simFaults()
{
    using B = BusFault;
    static const QVector<QPair<QString, BusFault>> f = {
        {tr("No fault"), {}}, {tr("SD3 held low"), {B::Low, bl::SD + 3}}, {tr("SA9 held low"), {B::Low, bl::SA + 9}}, {tr("SD6 always high"), {B::High, bl::SD + 6}},
        {tr("SD1 and SD2 joined"), {B::Short, bl::SD + 1, bl::SD + 2}}, {tr("SA4 and SA5 joined"), {B::Short, bl::SA + 4, bl::SA + 5}}, {tr("IOCHRDY held low"), {B::Low, bl::IOCHRDY}}, {tr("Reset always on"), {B::High, bl::RESET}},
        {tr("No bus clock"), {B::NoClock}}, {tr("No 14.318 MHz clock"), {B::NoOscillator}}, {tr("The PC stops while starting"), {B::Halts}}, {tr("The PC restarts by itself"), {B::Restarts}},
        {tr("Bad memory on SD5"), {B::BadBit, bl::SD + 5}}, {tr("Dead data buffer"), {B::LowByteOff}}, {tr("The processor does nothing"), {B::Dead}}};
    return f;
}
