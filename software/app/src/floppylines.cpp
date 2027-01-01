#include "floppylines.h"
#include "adaptors.h"
#include "diskserver.h"
#include "lamp.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFileInfo>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QVBoxLayout>
#include <algorithm>
#include <cstring>
using namespace fl;

const QVector<FloppyType> &floppyTypes()
{
    static const QVector<FloppyType> t = {
        {QT_TRANSLATE_NOOP("FloppyLines", "3.5 inch, 1.44 MB"), 80, 2, 300, 3000, false, QT_TRANSLATE_NOOP("FloppyLines", "Most of these see the density from the hole in the disk and ignore the density line.")},
        {QT_TRANSLATE_NOOP("FloppyLines", "3.5 inch, 720 KB"), 80, 2, 300, 3000, false, ""},
        {QT_TRANSLATE_NOOP("FloppyLines", "3.5 inch, 2.88 MB"), 80, 2, 300, 3000, false, QT_TRANSLATE_NOOP("FloppyLines", "The lines work like on a 1.44 MB drive. The extra density itself has not been tried.")},
        {QT_TRANSLATE_NOOP("FloppyLines", "5.25 inch, 1.2 MB"), 80, 2, 360, 3000, false, QT_TRANSLATE_NOOP("FloppyLines", "What the density line means is set by a jumper on many of these. Some change to 300 turns with it.")},
        {QT_TRANSLATE_NOOP("FloppyLines", "5.25 inch, 360 KB"), 40, 2, 300, 6000, false, ""},
        {QT_TRANSLATE_NOOP("FloppyLines", "5.25 inch, 720 KB (80 tracks, double density)"), 80, 2, 300, 3000, false, ""},
        {QT_TRANSLATE_NOOP("FloppyLines", "5.25 inch, 180 KB (one side)"), 40, 1, 300, 12000, false, ""},
        {QT_TRANSLATE_NOOP("FloppyLines", "5.25 inch, 35 tracks (SA400 type)"), 35, 1, 300, 40000, true, QT_TRANSLATE_NOOP("FloppyLines", "These step slowly: 40 ms for each track. Many have no write protect or disk change line.")},
        {QT_TRANSLATE_NOOP("FloppyLines", "3.5 inch with Shugart pins (Amiga, Atari ST)"), 80, 2, 300, 3000, true, QT_TRANSLATE_NOOP("FloppyLines", "Select 0, 1 and 2 are on pins 10, 12 and 14, one motor line on pin 16. Drives set to select 3 (pin 6) can't be reached.")},
        {QT_TRANSLATE_NOOP("FloppyLines", "5.25 inch with Shugart pins, 40 tracks"), 40, 2, 300, 6000, true, QT_TRANSLATE_NOOP("FloppyLines", "Select 0, 1 and 2 are on pins 10, 12 and 14, one motor line on pin 16. Drives set to select 3 (pin 6) can't be reached.")},
    };
    return t;
}

namespace {
struct Pin { const char *ibm, *shugart; int pin; const char *help; };
const Pin kPin[LINES] = {
    {QT_TRANSLATE_NOOP("FloppyLines", "Density"), QT_TRANSLATE_NOOP("FloppyLines", "Density"), 2, QT_TRANSLATE_NOOP("FloppyLines", "Also called reduced write current. The meaning depends on the drive.")},
    {QT_TRANSLATE_NOOP("FloppyLines", "Motor A"), QT_TRANSLATE_NOOP("FloppyLines", "Select 0"), 10, ""},
    {QT_TRANSLATE_NOOP("FloppyLines", "Select B"), QT_TRANSLATE_NOOP("FloppyLines", "Select 1"), 12, QT_TRANSLATE_NOOP("FloppyLines", "Drive B is the plug before the twist in the cable")},
    {QT_TRANSLATE_NOOP("FloppyLines", "Select A"), QT_TRANSLATE_NOOP("FloppyLines", "Select 2"), 14, QT_TRANSLATE_NOOP("FloppyLines", "Drive A is the plug behind the twist in the cable")},
    {QT_TRANSLATE_NOOP("FloppyLines", "Motor B"), QT_TRANSLATE_NOOP("FloppyLines", "Motor"), 16, ""},
    {QT_TRANSLATE_NOOP("FloppyLines", "Direction: to the middle"), QT_TRANSLATE_NOOP("FloppyLines", "Direction: to the middle"), 18, QT_TRANSLATE_NOOP("FloppyLines", "The step buttons set this line by themselves")},
    {QT_TRANSLATE_NOOP("FloppyLines", "Step"), QT_TRANSLATE_NOOP("FloppyLines", "Step"), 20, QT_TRANSLATE_NOOP("FloppyLines", "One pulse moves the heads by one track")},
    {QT_TRANSLATE_NOOP("FloppyLines", "Write data"), QT_TRANSLATE_NOOP("FloppyLines", "Write data"), 22, QT_TRANSLATE_NOOP("FloppyLines", "Not available by hand")},
    {QT_TRANSLATE_NOOP("FloppyLines", "Write gate"), QT_TRANSLATE_NOOP("FloppyLines", "Write gate"), 24, QT_TRANSLATE_NOOP("FloppyLines", "On = the drive writes. Only with its own button, which asks first.")},
    {QT_TRANSLATE_NOOP("FloppyLines", "Side 1"), QT_TRANSLATE_NOOP("FloppyLines", "Side 1"), 32, QT_TRANSLATE_NOOP("FloppyLines", "Off = side 0, on = side 1")},
    {QT_TRANSLATE_NOOP("FloppyLines", "Index"), QT_TRANSLATE_NOOP("FloppyLines", "Index"), 8, QT_TRANSLATE_NOOP("FloppyLines", "One pulse for each turn of the disk")},
    {QT_TRANSLATE_NOOP("FloppyLines", "Track 0"), QT_TRANSLATE_NOOP("FloppyLines", "Track 0"), 26, ""},
    {QT_TRANSLATE_NOOP("FloppyLines", "Write protected"), QT_TRANSLATE_NOOP("FloppyLines", "Write protected"), 28, ""},
    {QT_TRANSLATE_NOOP("FloppyLines", "Read data"), QT_TRANSLATE_NOOP("FloppyLines", "Read data"), 30, QT_TRANSLATE_NOOP("FloppyLines", "Pulses from the head")},
    {QT_TRANSLATE_NOOP("FloppyLines", "Disk change"), QT_TRANSLATE_NOOP("FloppyLines", "Disk change / ready"), 34, ""},
};
const uint16_t kHand = 1u << DENS | 1u << MOTA | 1u << SELB | 1u << SELA | 1u << MOTB | 1u << DIR | 1u << SIDE;   // simple switches
}

QString floppyLineName(int i, bool shugart) { return FloppyLines::tr(shugart ? kPin[i].shugart : kPin[i].ibm); }
int floppyLinePin(int i) { return kPin[i].pin; }

FloppyLines::FloppyLines(DiskServer *srv, QWidget *parent) : QWidget(parent), srv_(srv)
{
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    auto *h = new QHBoxLayout;
    way_ = new QComboBox;
    way_->addItem(tr("The card's floppy drives (images)"));
    way_->addItem(tr("A real drive, moved by hand"));
    way_->addItem(tr("Listen between the PC and its drive"));
    way_->addItem(tr("The card as a drive on the PC's cable"));
    way_->setItemData(1, tr("Needs the drive controller adaptor (Board 2) on the ROM headers. The drive gets its power from the PC's power supply."), Qt::ToolTipRole);
    way_->setItemData(2, tr("Needs the floppy tap adaptor (Board 2) between the PC's floppy cable and the drive. The card only listens."), Qt::ToolTipRole);
    way_->setItemData(3, tr("Needs the floppy emulator adaptor rev D (Board 2). Not the older rev C."), Qt::ToolTipRole);
    type_ = new QComboBox;
    for (const auto &t : floppyTypes()) type_->addItem(tr(t.name));
    type_->addItem(tr("8 inch: not possible, other cable (50 pins)"));
    if (auto *m = qobject_cast<QStandardItemModel *>(type_->model())) m->item(type_->count() - 1)->setEnabled(false);
    run_ = new QPushButton;
    run_->setObjectName("go");
    h->addWidget(new QLabel(tr("Look at")));
    h->addWidget(way_, 1);
    pic_ = new QPushButton(tr("Adaptor..."));
    pic_->setToolTip(tr("Picture of the adaptor this needs, with its pinout"));
    pic_->hide();
    h->addWidget(pic_);
    static const int need[] = {-1, AdaptorBox::Controller, AdaptorBox::Tap, AdaptorBox::Emulator};
    connect(pic_, &QPushButton::clicked, this, [this] { AdaptorBox::show(this, need[way()]); });
    connect(way_, qOverload<int>(&QComboBox::activated), this, [this](int w) { if (w) AdaptorBox::first(this, need[w]); });
    h->addWidget(new QLabel(tr("Drive")));
    h->addWidget(type_, 1);
    h->addWidget(run_);
    v->addLayout(h);
    state_ = new QLabel;
    state_->setWordWrap(true);
    v->addWidget(state_);

    auto *lines = new QHBoxLayout;
    auto *to = new QGroupBox(tr("To the drive")), *from = new QGroupBox(tr("From the drive"));
    auto *tg = new QGridLayout(to), *fg = new QGridLayout(from);
    for (int i = 0; i < LINES; i++) {
        auto *g = i < INDEX ? tg : fg;
        const int k = i < INDEX ? i : i - INDEX, row = k % 5, col = k / 5 * 3;
        lamp_[i] = new Lamp;
        name_[i] = new QLabel;
        g->addWidget(lamp_[i], row, col);
        if (kHand >> i & 1) {
            box_[i] = new QCheckBox;
            g->addWidget(box_[i], row, col + 1);
            connect(box_[i], &QCheckBox::clicked, this, [this, i](bool on) { set(Line(i), on); });
            name_[i]->setBuddy(box_[i]);
        }
        g->addWidget(name_[i], row, col + 2);
        g->setColumnStretch(col + 2, 1);
    }
    lines->addWidget(to, 2);
    lines->addWidget(from, 1);
    v->addLayout(lines);

    auto *m = new QHBoxLayout;
    where_ = new QLabel;
    home_ = new QPushButton(tr("To track 0"));
    out_ = new QPushButton(tr("Step out"));
    out_->setToolTip(tr("One track towards the edge"));
    in_ = new QPushButton(tr("Step in"));
    in_->setToolTip(tr("One track towards the middle"));
    track_ = new QSpinBox;
    go_ = new QPushButton(tr("Go to track"));
    wg_ = new QPushButton(tr("Erase this track..."));
    wg_->setToolTip(tr("Switches the write gate on for one turn of the disk. Asks first."));
    auto *rd = new QPushButton(tr("Read this track (not yet)"));
    rd->setEnabled(false);
    rd->setToolTip(tr("The card can't pass on the contents of a track from a real drive yet."));
    for (QWidget *w : {static_cast<QWidget *>(home_), static_cast<QWidget *>(out_), static_cast<QWidget *>(in_), static_cast<QWidget *>(go_), static_cast<QWidget *>(track_), static_cast<QWidget *>(rd), static_cast<QWidget *>(wg_)}) m->addWidget(w);
    m->addStretch(1);
    v->addLayout(m);
    v->addWidget(where_);
    note_ = new QLabel;
    note_->setObjectName("muted");
    note_->setWordWrap(true);
    v->addWidget(note_);

    confirm = [this](const QString &t) { return QMessageBox::warning(this, tr("Erase a track"), t, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes; };
    connect(way_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int w) {
        if (s_.on) send(AOP_FO_OFF);
        s_ = {};
        haveFd_ = false;
        goal_ = -1;
        problem_.clear();
        quiet_.stop();
        names();
        refresh();
        pic_->setVisible(w);
        emit wayChanged(w);
    });
    connect(type_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int t) { QSettings().setValue("floppy/type", t); names(); refresh(); });
    connect(run_, &QPushButton::clicked, this, [this] { setOn(!s_.on); });
    connect(home_, &QPushButton::clicked, this, &FloppyLines::home);
    connect(in_, &QPushButton::clicked, this, [this] { step(1); });
    connect(out_, &QPushButton::clicked, this, [this] { step(-1); });
    connect(go_, &QPushButton::clicked, this, [this] { go(track_->value()); });
    connect(wg_, &QPushButton::clicked, this, &FloppyLines::writeGate);
    connect(&beat_, &QTimer::timeout, this, [this] {          // the card lets go of the drive when this stops
        if (s_.on) send(AOP_FO_STATUS);
        else if (way() == Emulate && link_) { aop_fdrive_cmd_t c{}; link_->send(AOP_NODE_BIOS, AOP_FDRIVE_CMD, &c, sizeof c); }
    });
    beat_.start(1000);
    quiet_.setSingleShot(true);
    connect(&quiet_, &QTimer::timeout, this, [this] { problem_ = tr("No answer: this needs a card with a BIOS module and its software 0.3 or newer."); s_ = {}; refresh(); });
    connect(srv_, &DiskServer::statusChanged, this, &FloppyLines::slotLights);
    connect(srv_, &DiskServer::stateChanged, this, &FloppyLines::slotLights);
    connect(srv_, &DiskServer::sector, this, [this](int u, bool w, int lba, bool) {
        int c = 80, hd = 2, sp = 18;
        DiskServer::floppySize(QFileInfo(srv_->file(u)).size(), &c, &hd, &sp);
        slotLines_ = uint16_t(1u << (u ? SELB : SELA) | (lba / sp % hd ? 1u << SIDE : 0) | (w ? 1u << WGATE | 1u << WDATA : 1u << RDATA));
        slot_.start(250);
        slotLights();
    });
    slot_.setSingleShot(true);
    connect(&slot_, &QTimer::timeout, this, [this] { slotLines_ = 0; slotLights(); });
    type_->setCurrentIndex(std::clamp(QSettings().value("floppy/type", 0).toInt(), 0, int(floppyTypes().size()) - 1));
    names();
    refresh();
}

int FloppyLines::way() const { return way_->currentIndex(); }
void FloppyLines::setWay(int w) { way_->setCurrentIndex(w); }
void FloppyLines::setType(int t) { type_->setCurrentIndex(t); }
bool FloppyLines::lit(Line l) const { return lamp_[l]->lit(); }
QString FloppyLines::text() const { return state_->text() + " | " + where_->text(); }

void FloppyLines::names()
{
    const auto &t = floppyTypes()[type_->currentIndex()];
    const bool sh = t.shugart && way() != Slot;
    for (int i = 0; i < LINES; i++) {
        const QString n = tr(sh ? kPin[i].shugart : kPin[i].ibm);
        name_[i]->setText(tr("%1 <span style='color:#8A9099'>%2</span>").arg(n).arg(kPin[i].pin));
        const QString help = tr("Pin %1 of the floppy cable.").arg(kPin[i].pin) + (*kPin[i].help && !(sh && i <= MOTB) ? " " + tr(kPin[i].help) + "." : QString());
        name_[i]->setToolTip(help);
        lamp_[i]->setToolTip(help);
        lamp_[i]->setAccessibleName(n);
        if (box_[i]) box_[i]->setAccessibleName(n);
    }
    track_->setRange(0, t.tracks - 1);
}

void FloppyLines::setLink(Link *l)
{
    if (link_ && s_.on) send(AOP_FO_OFF);
    link_ = l;
    s_ = {};
    haveFd_ = false;
    goal_ = -1;
    problem_.clear();
    quiet_.stop();
    refresh();
}

void FloppyLines::send(uint8_t op, uint16_t mask, uint16_t lines, uint16_t steps, uint8_t flags, uint32_t key)
{
    if (!link_) return;
    if (op != AOP_FO_STATUS) problem_.clear();
    if (op == AOP_FO_STEP || op == AOP_FO_TRACK0 || op == AOP_FO_WRITE) late_ = 0;
    aop_floppy_cmd_t c{};
    c.op = op;
    c.mode = way() == Listen ? AOP_FM_TAP : AOP_FM_CONTROLLER;
    c.flags = flags;
    c.mask = mask;
    c.lines = lines;
    c.steps = steps;
    c.step_us = uint16_t(floppyTypes()[type_->currentIndex()].stepUs);
    c.key = key;
    link_->send(AOP_NODE_BIOS, AOP_FLOPPY_CMD, &c, sizeof c);
    if (!quiet_.isActive()) quiet_.start(2500);
}

void FloppyLines::setOn(bool on)
{
    late_ = 0;
    goal_ = -1;
    send(on ? AOP_FO_ON : AOP_FO_OFF);
    refresh();
}

void FloppyLines::set(Line l, bool on) { if (kHand >> l & 1 && s_.on && way() == Drive) send(AOP_FO_SET, uint16_t(1u << l), uint16_t(on ? 1u << l : 0)); }

void FloppyLines::step(int n)
{
    if (!s_.on || way() != Drive || !n) return;
    if (s_.cyl >= 0) n = std::clamp(int(s_.cyl) + n, 0, floppyTypes()[type_->currentIndex()].tracks + 1) - s_.cyl;   // two tracks more than the disk has
    if (n) send(AOP_FO_STEP, 0, 0, uint16_t(std::abs(n)), n > 0);
}

void FloppyLines::steps(int n) { if (s_.on && way() == Drive && n) send(AOP_FO_STEP, 0, 0, uint16_t(std::min(std::abs(n), 90)), n > 0); }
void FloppyLines::setMany(uint16_t mask, uint16_t lines) { if (s_.on && way() == Drive) send(AOP_FO_SET, mask & kHand, lines & mask & kHand); }
void FloppyLines::setBusy(bool on) { busy_ = on; goal_ = -1; refresh(); }
const FloppyType &FloppyLines::type() const { return floppyTypes()[type_->currentIndex()]; }
QString FloppyLines::typeName() const { return type_->currentText(); }

void FloppyLines::home() { goal_ = -1; if (s_.on && way() == Drive) send(AOP_FO_TRACK0); }

void FloppyLines::go(int track)
{
    if (!s_.on || way() != Drive) return;
    if (s_.cyl < 0) { send(AOP_FO_TRACK0); goal_ = track; return; }    // where the heads are is only known from track 0 on
    step(track - s_.cyl);
}

void FloppyLines::writeGate()
{
    if (!s_.on || way() != Drive || !wg_->isEnabled()) return;
    const auto t = tr("This erases track %1, side %2 of the disk in the drive, for one full turn. The files on that track are lost and can't be brought back.\n\nErase it?")
                       .arg(s_.cyl < 0 ? tr("(unknown)") : QString::number(s_.cyl)).arg(s_.lines >> SIDE & 1);
    if (confirm(t)) send(AOP_FO_WRITE, 0, 0, 0, 0, AOP_FLOPPY_WRITE_KEY);
}

void FloppyLines::onFrame(const Frame &f)
{
    if (f.hdr.src != AOP_NODE_BIOS) return;
    if (f.hdr.type == AOP_FDRIVE_STATUS && f.payload.size() >= int(sizeof fd_)) {
        std::memcpy(&fd_, f.payload.constData(), sizeof fd_);
        haveFd_ = true;
        if (way() == Emulate) refresh();
        return;
    }
    if (f.hdr.type != AOP_FLOPPY_LINES || f.payload.size() < int(sizeof s_)) return;
    quiet_.stop();
    if (way() != Drive && way() != Listen) return;
    std::memcpy(&s_, f.payload.constData(), sizeof s_);
    const bool fresh = f.hdr.ver_flags & AOP_F_RESPONSE || s_.err != late_;
    if (!(f.hdr.ver_flags & AOP_F_RESPONSE)) late_ = s_.err;
    if (fresh) switch (s_.err) {
    case AOP_RX_OK: break;
    case AOP_RX_BUSY: problem_ = tr("The card is busy: the heads are still moving, or it is a stand-in BIOS or a drive at the moment."); break;
    case AOP_RX_PC_ON: problem_ = tr("There is a BIOS socket connected, not the floppy adaptor. Nothing was switched on."); break;
    case AOP_RX_ADAPTOR: problem_ = tr("This does not look like the right floppy adaptor. Nothing was switched on."); break;
    case AOP_RX_PROTECTED: problem_ = tr("The disk is write protected. Nothing was written."); break;
    case AOP_RX_NO_INDEX: problem_ = tr("The disk is not turning. Nothing was written."); break;
    case AOP_RX_NO_TRACK0: problem_ = tr("The drive never reported track 0. Is it selected, and does it have power?"); break;
    case AOP_RX_SILENT: problem_ = tr("The card has let go of the drive because it heard nothing from this app for 3 seconds."); break;
    case AOP_RX_NOT_ON: problem_ = tr("The card had already let go of the drive."); break;
    default: problem_ = tr("The card refused that. One drive has to be selected, not both, and its motor has to run for erasing."); break;
    }
    if (fresh && s_.err) goal_ = -1;
    if (goal_ >= 0 && s_.cyl == 0) { const int g = goal_; goal_ = -1; QTimer::singleShot(100, this, [this, g] { if (!busy_) step(g); }); }     // the card first ends its own wait after the last step
    refresh();
    emit news();
}

// The card's own drives have no cable: the lights show what the commands of the PC would do on one.
void FloppyLines::slotLights()
{
    if (way() != Slot) return;
    const auto &s = srv_->status();
    s_ = {};
    if (srv_->running()) {
        s_.lines = uint16_t(slotLines_ | (s.motors & 1 ? 1u << MOTA : 0) | (s.motors & 2 ? 1u << MOTB : 0));
        const int u = s.motors & 2 && !(s.motors & 1);
        if (s.motors & 3) {
            if (!s.cyl[u]) s_.lines |= 1u << TRK00;
            if (srv_->isProtected(u)) s_.lines |= 1u << WPT;
            s_.lines |= 1u << INDEX;
        }
        s_.cyl = s.cyl[u];
    }
    refresh();
}

void FloppyLines::refresh()
{
    const int w = way();
    const auto &t = floppyTypes()[type_->currentIndex()];
    const bool cable = w == Drive || w == Listen, on = s_.on, hand = on && w == Drive && !busy_;
    uint16_t lines = s_.lines, changed = s_.changed;
    if (w == Emulate) {
        lines = changed = 0;
        if (haveFd_ && fd_.on) lines = uint16_t((fd_.lines & 1 ? 1u << (fd_.unit ? SELB : SELA) : 0) | (fd_.lines & 2 ? 1u << (fd_.unit ? MOTB : MOTA) : 0) | (fd_.cyl == 0 && fd_.lines & 1 ? 1u << TRK00 : 0));
    }
    for (int i = 0; i < LINES; i++) {
        const bool l = lines >> i & 1, moved = changed >> i & 1;
        const QColor c = i == WGATE ? QColor(0xFF, 0x50, 0x50) : moved && !box_[i] ? QColor(0xFF, 0xC9, 0x4D) : QColor(0x4C, 0xC3, 0x6A);
        lamp_[i]->hold(l || moved, c);
        if (box_[i]) {
            const QSignalBlocker b(box_[i]);
            box_[i]->setVisible(w == Drive);
            box_[i]->setEnabled(hand);
            box_[i]->setChecked(on && w == Drive && l);
        }
    }
    for (QWidget *x : {static_cast<QWidget *>(home_), static_cast<QWidget *>(in_), static_cast<QWidget *>(out_), static_cast<QWidget *>(go_), static_cast<QWidget *>(track_)}) x->setEnabled(hand && lines & (t.shugart ? 1u << MOTA | 1u << SELB | 1u << SELA : 1u << SELA | 1u << SELB));
    const bool turning = t.shugart ? lines >> MOTB & 1 : (lines >> MOTA & 1 && lines >> SELA & 1) || (lines >> MOTB & 1 && lines >> SELB & 1);
    wg_->setEnabled(hand && in_->isEnabled() && turning && !(lines >> WPT & 1));
    way_->setEnabled(!busy_);
    type_->setEnabled(cable && !busy_);
    type_->setToolTip(cable ? tr("Sets the number of tracks, the step speed and the names of the lines") : tr("Only for a real drive. The card's own drives take their type from the image."));
    run_->setVisible(cable);
    run_->setEnabled(link_ && !busy_);
    run_->setText(on ? tr("Let go of the drive") : w == Listen ? tr("Start listening") : tr("Take the drive"));

    QString s, pos;
    if (w == Slot) s = srv_->running() ? tr("The card answers as a floppy controller in the slot. There is no cable: the lights follow the PC's commands.") : tr("The test PC does not have the card's floppy drives. Start them on the Floppy disks panel.");
    else if (w == Emulate)
        s = !link_ ? tr("Not connected to the card.") : !haveFd_ ? tr("The BIOS module does not answer as a floppy drive.") : fd_.on ? tr("The card is drive %1 for the PC. Tracks read %2, sectors written %3, not understood %4.").arg(fd_.unit ? "B" : "A").arg(fd_.reads).arg(fd_.writes).arg(fd_.lost)
                                                                                                                                             : tr("The card is not acting as a drive.");
    else if (!link_) s = tr("Not connected to the card.");
    else if (!on) s = w == Drive ? tr("The card is not touching the drive.") : tr("Not listening.");
    else s = w == Drive ? tr("<b style='color:#4CC36A'>The card has the drive.</b> It lets go by itself when this app stops.") : tr("<b style='color:#4CC36A'>Listening.</b> The card doesn't change anything on the cable.");
    if (!problem_.isEmpty()) s += " <span style='color:#FFC94D'>" + problem_ + "</span>";
    state_->setText(s);

    if (w == Slot && srv_->running()) pos = tr("Heads on track %1").arg(s_.cyl);
    if (w == Emulate && haveFd_ && fd_.on) pos = tr("Heads on track %1").arg(fd_.cyl);
    if (cable && on) {
        pos = s_.cyl < 0 ? tr("Heads: <b>not known</b>, go to track 0 first") : tr("Heads on track <b>%1</b>").arg(s_.cyl);
        if (s_.rpm_x10) {
            const double off = (s_.rpm_x10 / 10.0 - t.rpm) / t.rpm * 100;
            pos += tr(" · <b>%1</b> turns a minute (%2 expected, %3%4 %)").arg(s_.rpm_x10 / 10.0, 0, 'f', 1).arg(t.rpm).arg(off < 0 ? "" : "+").arg(off, 0, 'f', 1);
            if (std::abs(off) > 1.5) pos += tr(" <span style='color:#FFC94D'>wrong speed</span>");
        } else pos += tr(" · disk not turning");
        if (s_.rpm_x10 && s_.rd_pulses) pos += tr(" · %L1 read pulses a turn").arg(s_.rd_pulses) + (s_.rd_pulses < 5000 ? tr(": looks unformatted") : s_.rd_pulses < 46000 ? tr(": looks like double density") : tr(": looks like high density"));
        if (s_.steps) pos += tr(" · %1 steps").arg(s_.steps);
    }
    where_->setText(pos.isEmpty() ? QString(" ") : pos);
    QString n;
    if (w == Drive) n = tr("The number behind each name is the pin of the cable. Yellow = changing. The drive needs power from the PC's supply. ") + tr(t.note);
    else if (w == Listen) n = tr("The number behind each name is the pin of the cable. Yellow = changing. ") + tr(t.note);
    else if (w == Emulate) n = tr("Only select, motor and track are reported in this mode. Starting it from the app is not possible yet (card.py fdd).");
    emit this->cable(cable && on, t.shugart, t.tracks);
    note_->setText(n);
    note_->setVisible(!n.isEmpty());
}
