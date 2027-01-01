#include "cardpanels.h"
#include "keylayout.h"
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHostAddress>
#include <QLabel>
#include <QLineEdit>
#include <QIntValidator>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QToolButton>
#include <QVBoxLayout>
#include <cstring>
#include "boardtest.h"
#include "mousecapture.h"

namespace {
QString tr2(const char *s) { return QCoreApplication::translate("CardPanels", s); }
QLabel *muted(const QString &t)
{
    auto *l = new QLabel(t);
    l->setObjectName("muted");
    l->setWordWrap(true);
    return l;
}
template <class T> bool take(const Frame &f, T &s)
{
    if (f.payload.size() < int(sizeof s)) return false;
    std::memcpy(&s, f.payload.constData(), sizeof s);
    return true;
}
QString ipText(const uint8_t *a) { return QString("%1.%2.%3.%4").arg(a[0]).arg(a[1]).arg(a[2]).arg(a[3]); }
}

// ================================================================ connections
ConnPanel::ConnPanel(QWidget *details, QWidget *parent) : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    auto *g = new QGridLayout;
    g->setColumnStretch(2, 1);
    g->setHorizontalSpacing(10);
    const QString names[Lines] = {tr("ISA card"), tr("FPGA"), tr("Fast USB 2.0"), tr("Ethernet"), tr("Wireless (ESP32)"), tr("Keyboard module"), tr("Sense board"), tr("BIOS and floppy module")};
    const QString help[Lines] = {tr("The main USB cable: control, files, text"), tr("The card's logic: which design is loaded"), tr("The second USB cable: bus capture"), tr("The network cable: picture and bus capture"),
                                 tr("The ESP32 on the ISA card"), tr("The small board that plugs into the test PC's keyboard socket"), tr("Power control and measurement, over the Cat6 cable"), tr("The second processor on the card: ROM cable and floppy cable")};
    for (int i = 0; i < Lines; i++) {
        dot_[i] = new QLabel;
        dot_[i]->setFixedSize(12, 12);
        auto *n = new QLabel(names[i]);
        n->setToolTip(help[i]);
        text_[i] = new QLabel;
        text_[i]->setWordWrap(true);
        g->addWidget(dot_[i], i, 0);
        g->addWidget(n, i, 1);
        g->addWidget(text_[i], i, 2);
    }
    v->addLayout(g);
    auto *h = new QHBoxLayout;
    auto *up = new QPushButton(tr("Update the card's software..."));
    connect(up, &QPushButton::clicked, this, &ConnPanel::updateWanted);
    auto *more = new QPushButton(tr("All numbers"));
    more->setCheckable(true);
    connect(more, &QPushButton::toggled, details, &QWidget::setVisible);
    h->addWidget(up);
    h->addWidget(more);
    h->addStretch(1);
    v->addLayout(h);
    details->hide();
    details->setMinimumHeight(170);
    v->addWidget(details, 1);
    v->addStretch(0);
    poll_.setInterval(5000);
    connect(&poll_, &QTimer::timeout, this, [this] {
        if (!link_) return;
        link_->send(AOP_NODE_ISA, AOP_STREAM_CFG);     // empty = ask only
        const qint64 t = QDateTime::currentMSecsSinceEpoch();
        if (seen_[Bios] && t - seen_[Bios] > 12000) { seen_[Bios] = 0; setLine(Bios, Off, tr("does not answer any more")); }
        const aop_romemu_cmd_t c{};                    // op 0 = status
        link_->send(AOP_NODE_BIOS, AOP_ROMEMU_CMD, &c, sizeof c);
    });
    setLink(nullptr);
}

void ConnPanel::setLine(Line n, State s, const QString &t)
{
    dot_[n]->setStyleSheet(QString("background:%1;border-radius:6px;").arg(s == Good ? "#4CC36A" : s == Warn ? "#FFB040" : "#4A4F57"));
    text_[n]->setText(t);
    text_[n]->setEnabled(s != Off);
}
QString ConnPanel::text(Line n) const { return text_[n]->text(); }

void ConnPanel::setLink(Link *l)
{
    link_ = l;
    std::memset(seen_, 0, sizeof seen_);
    for (int i = 0; i < Lines; i++) setLine(Line(i), Off, l ? tr("no answer yet") : tr("not connected"));
    if (l) { poll_.start(); l->send(AOP_NODE_ISA, AOP_STREAM_CFG); const aop_romemu_cmd_t c{}; l->send(AOP_NODE_BIOS, AOP_ROMEMU_CMD, &c, sizeof c); } else poll_.stop();
}

void ConnPanel::onFrame(const Frame &f)
{
    switch (f.hdr.type) {
    case AOP_DEVICE_INFO: {
        aop_device_info_t d;
        if (!take(f, d)) return;
        const QString v = tr("%1, software %2.%3.%4").arg(BoardTest::hwRevText(d.node, d.hw_rev)).arg(d.fw_major).arg(d.fw_minor).arg(d.fw_patch);
        if (d.node == AOP_NODE_ISA) setLine(Card, Good, v);
        else if (d.node == AOP_NODE_SENSE) setLine(Sense, Good, v);
        else if (d.node == AOP_NODE_RADIO) setLine(Wireless, Good, tr("software %1.%2.%3").arg(d.fw_major).arg(d.fw_minor).arg(d.fw_patch));
        break;
    }
    case AOP_STREAM_STATUS: {
        aop_stream_status_t s;
        if (!take(f, s)) return;
        if (!s.gateware) { setLine(Fpga, Warn, tr("not running (it starts with the PC)")); setLine(Usb2, Off, tr("needs the FPGA")); setLine(Net, Off, tr("needs the FPGA")); return; }
        setLine(Fpga, Good, tr("running, design %1").arg(s.gateware, 2, 16, QChar('0')));
        setLine(Usb2, !(s.usb & 1) ? Off : (s.usb & 2) ? Good : Warn, !(s.usb & 1) ? tr("not plugged in") : (s.usb & 2) ? tr("high speed") : tr("full speed only: use another port or cable"));
        if (!(s.net & 1)) setLine(Net, s.net & 8 ? Off : Warn, s.net & 8 ? tr("no cable, or the other end is off") : tr("the network chip does not answer"));
        else setLine(Net, s.net & 2 ? Good : Warn, (s.net & 2 ? tr("gigabit, address %1") : tr("slow link (gigabit needed), address %1")).arg(ipText(s.ip)) + (s.net & 16 ? tr(", sending to a PC") : QString()));
        break;
    }
    case AOP_WIFI_STATUS: {
        aop_wifi_status_t s;
        if (take(f, s) && seen_[Wireless] == 0) { seen_[Wireless] = 1; if (dot_[Wireless]->styleSheet().contains("4A4F57")) setLine(Wireless, Good, tr("answers")); }
        break;
    }
    case AOP_KBD_STATUS: {
        aop_kbd_status_t s;
        if (!take(f, s)) return;
        if (s.link == AOP_KL_DELIVERED) setLine(Keyboard, Good, tr("connected"));
        else if (s.link == AOP_KL_NO_ADAPTER) setLine(Keyboard, Warn, tr("not found"));
        else if (s.link == AOP_KL_FAILED) setLine(Keyboard, Warn, tr("found, but the last key was not delivered"));
        break;
    }
    case AOP_ROMEMU_STATUS: {
        aop_romemu_status_t s;
        if (!take(f, s)) return;
        seen_[Bios] = QDateTime::currentMSecsSinceEpoch();
        setLine(Bios, Good, s.state == AOP_RS_ON ? tr("standing in for the BIOS chip") : s.state == AOP_RS_WAIT ? tr("ready to stand in for the BIOS chip") : s.state == AOP_RS_DUMPING ? tr("reading a chip") : tr("ready"));
        break;
    }
    default: break;
    }
}

// ================================================================ keyboard and mouse
void InputPanel::showMouse()
{
    mouseOn_->setEnabled(mouse_->known());
    mouseOn_->setChecked(mouse_->on());
    if (mouse_->on()) port_->setCurrentIndex(mouse_->port());
    const int e = mouse_->error();
    mouseState_->setText(!mouse_->known() ? tr("Needs a card that is connected (rev 15 or later).")
        : mouse_->portTaken() ? tr("The card is a serial port now (Serial ports panel). It can be a mouse or a serial port, not both.")
        : !mouse_->on() ? tr("Off.") : e == AOP_SE_IRQ ? tr("Not possible together with the floppy drives on this card: their interrupts share a line.")
        : e && e != AOP_SE_NO_DESIGN ? tr("The card refused (error %1).").arg(e)
        : !mouse_->running() ? tr("Ready: the test PC gets the mouse when you switch it on.")
        : mouse_->driver() ? tr("<b style='color:#4CC36A'>The test PC's mouse driver is running.</b> Click into the picture to use the mouse there, Right Ctrl gives it back.")
        : tr("The test PC has the mouse, but no mouse driver has started there yet."));
}

InputPanel::InputPanel(MouseCapture *mouse, QWidget *parent) : QWidget(parent), mouse_(mouse)
{
    auto *v = new QVBoxLayout(this);
    auto *kb = new QGroupBox(tr("Keyboard"));
    auto *k = new QVBoxLayout(kb);
    k->addWidget(muted(tr("This computer's keys go through the card's ESP32 and by radio to the keyboard module in the test PC's keyboard socket. The test PC sees an ordinary keyboard.")));
    state_ = new QLabel;
    k->addWidget(state_);
    kbd_ = new QLabel;
    kbd_->setWordWrap(true);
    k->addWidget(kbd_);
    auto *h = new QHBoxLayout;
    auto *go = new QPushButton(tr("Type on the test PC"));
    go->setToolTip(tr("Opens the Screen panel and takes the keyboard. Right Ctrl gives it back."));
    connect(go, &QPushButton::clicked, this, &InputPanel::typeWanted);
    h->addWidget(go);
    h->addStretch(1);
    k->addLayout(h);
    auto *g = new QGridLayout;
    mine_ = new QComboBox;
    pc_ = new QComboBox;
    for (auto *c : {mine_, pc_}) { c->addItem(tr("US (QWERTY)")); c->addItem(tr("German (QWERTZ)")); }
    mine_->setToolTip(tr("What is printed on the keys of this computer's keyboard"));
    pc_->setToolTip(tr("BIOS setup and DOS by itself take every keyboard for a US one. Choose German when the test PC has loaded KEYB GR or a German Windows."));
    g->addWidget(new QLabel(tr("This computer's keyboard")), 0, 0);
    g->addWidget(mine_, 0, 1);
    g->addWidget(new QLabel(tr("The test PC expects")), 1, 0);
    g->addWidget(pc_, 1, 1);
    g->addWidget(muted(tr("The test PC gets the characters that are printed on your keys.")), 2, 0, 1, 2);
    g->setColumnStretch(1, 1);
    k->addLayout(g);
    showLayout();
    for (auto *c : {mine_, pc_}) connect(c, qOverload<int>(&QComboBox::activated), this, [this] { kl::set(kl::Layout(mine_->currentIndex()), kl::Layout(pc_->currentIndex())); });
    v->addWidget(kb);
    auto *ms = new QGroupBox(tr("Mouse"));
    auto *m = new QGridLayout(ms);
    m->setColumnStretch(1, 1);
    m->addWidget(muted(tr("The card shows the test PC a Microsoft serial mouse with two buttons. The test PC needs its usual mouse driver, such as MOUSE or CTMOUSE in DOS, or the Microsoft serial mouse in Windows.")), 0, 0, 1, 2);
    mouseOn_ = new QCheckBox(tr("The mouse goes to the test PC together with the keyboard"));
    m->addWidget(mouseOn_, 1, 0, 1, 2);
    port_ = new QComboBox;
    port_->addItems({"COM1 (3F8, IRQ 4)", "COM2 (2F8, IRQ 3)", "COM3 (3E8, IRQ 4)", "COM4 (2E8, IRQ 3)"});
    port_->setToolTip(tr("Pick one that the test PC does not have already, or switch its own off (jumper or BIOS setup)"));
    port_->setCurrentIndex(mouse_->port());
    m->addWidget(new QLabel(tr("Mouse is on")), 2, 0);
    m->addWidget(port_, 2, 1);
    auto *speed = new QSlider(Qt::Horizontal);
    speed->setRange(1, 30);
    speed->setValue(mouse_->speed());
    connect(speed, &QSlider::valueChanged, this, [this](int x) { mouse_->setSpeed(x); });
    m->addWidget(new QLabel(tr("Speed")), 3, 0);
    m->addWidget(speed, 3, 1);
    mouseState_ = new QLabel;
    mouseState_->setWordWrap(true);
    m->addWidget(mouseState_, 4, 0, 1, 2);
    connect(mouseOn_, &QCheckBox::clicked, this, [this](bool on) { mouse_->setOn(on, port_->currentIndex()); });
    connect(port_, qOverload<int>(&QComboBox::activated), this, [this](int i) { if (mouse_->on()) mouse_->setOn(true, i); });
    connect(mouse_, &MouseCapture::changed, this, &InputPanel::showMouse);
    showMouse();
    v->addWidget(ms);
    v->addStretch(1);
    setTaken(false);
}
void InputPanel::showLayout() { mine_->setCurrentIndex(kl::mine()); pc_->setCurrentIndex(kl::testPc()); }
void InputPanel::setKeyboard(const QString &t, bool good) { kbd_->setStyleSheet(good ? "color:#4CC36A;" : "color:#FFB040;"); kbd_->setText(t); }
void InputPanel::setTaken(bool on) { state_->setText(on ? tr("<b>Your keys go to the test PC now.</b> Right Ctrl gives them back.") : tr("Your keys stay on this computer.")); if (!on) kbd_->clear(); }

// ================================================================ a place for what is not written yet
StartUp::StartUp(QWidget *parent) : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    v->addWidget(muted(tr("So that everything is ready when you switch the test PC on, without a click.")));
    auto *c = new QGroupBox(tr("In the card"));
    auto *cv = new QVBoxLayout(c);
    now_ = new QLabel;
    now_->setWordWrap(true);
    cv->addWidget(now_);
    auto *h = new QHBoxLayout;
    keep_ = new QPushButton(tr("Start with this every time"));
    keep_->setObjectName("primary");
    forget_ = new QPushButton(tr("Start with none of it"));
    connect(keep_, &QPushButton::clicked, this, [this] { save(1); });
    connect(forget_, &QPushButton::clicked, this, [this] { save(0); });
    h->addWidget(keep_);
    h->addWidget(forget_);
    h->addStretch(1);
    cv->addLayout(h);
    msg_ = new QLabel;
    msg_->setWordWrap(true);
    cv->addWidget(msg_);
    cv->addWidget(muted(tr("Set things up in their own panels first: floppy disks, hard disk, mouse or serial port. The disks themselves stay on this computer, so this program has to run. "
                           "With a hard disk, the test PC waits for it up to 20 seconds at its start; a key skips that. The graphics card and the stand-in BIOS remember their own setting.")));
    v->addWidget(c);
    auto *p = new QGroupBox(tr("In this program"));
    auto *pv = new QVBoxLayout(p);
    const struct { const char *key; QString text; } o[] = {{"start/connect", tr("Connect to the card by itself")}, {"start/disks", tr("Put the last disks back in")}};
    for (const auto &x : o) {
        auto *b = new QCheckBox(x.text);
        b->setChecked(QSettings().value(x.key, true).toBool());
        connect(b, &QCheckBox::toggled, this, [k = QString(x.key)](bool on) { QSettings().setValue(k, on); });
        pv->addWidget(b);
    }
    v->addWidget(p);
    v->addStretch(1);
    setLink(nullptr);
}

void StartUp::setLink(Link *l) { link_ = l; have_ = false; asked_ = -1; msg_->clear(); show(); }

void StartUp::save(int on)
{
    if (!link_) return;
    const uint8_t b = uint8_t(on);
    link_->send(AOP_NODE_ISA, AOP_SLOT_SAVE, &b, 1);
    seq_ = link_->lastSeq();
    asked_ = on;
}

QString StartUp::message() const { return msg_->text(); }

void StartUp::show()
{
    QStringList l;
    if (cfg_.devices & AOP_SD_FLOPPY) l << tr("floppy drives");
    if (cfg_.devices & AOP_SD_HDD) l << tr("hard disk");
    if (cfg_.devices & AOP_SD_COM) l << (cfg_.options & AOP_SO_MOUSE ? tr("mouse on COM%1") : tr("serial port COM%1")).arg(cfg_.com_port + 1);
    if (cfg_.devices & AOP_SD_ROM) l << tr("option ROM");
    if (cfg_.devices & AOP_SD_CARDBIOS) l << tr("start-up screens and menu");
    now_->setText(!link_ ? tr("Not connected.") : !have_ ? tr("Needs a rev 15 or later card.") : l.isEmpty() ? tr("Set up now: nothing.") : tr("Set up now: <b>%1</b>.").arg(l.join(", ")));
    keep_->setEnabled(have_ && !l.isEmpty());
    forget_->setEnabled(have_);
}

void StartUp::onFrame(const Frame &f)
{
    aop_slot_status_t s;
    if (!link_ || f.hdr.type != AOP_SLOT_STATUS || !take(f, s)) return;
    cfg_ = s.cfg;
    have_ = true;
    if (asked_ >= 0 && f.hdr.seq == seq_) {
        msg_->setStyleSheet("color:#4CC36A;");
        msg_->setText(asked_ ? tr("Kept in the card. It starts with this from now on.") : tr("The card starts with none of it from now on. What runs now goes on."));
        asked_ = -1;
    }
    show();
}

QWidget *soundPanel()
{
    auto *w = new QWidget;
    auto *g = new QGridLayout(w);
    g->addWidget(muted(tr2("The card as a sound card, with the sound on its audio jack and on this computer. This comes last.")), 0, 0, 1, 2);
    auto *c = new QComboBox;
    c->addItems({"AdLib", "Sound Blaster", "Gravis Ultrasound"});
    g->addWidget(new QLabel(tr2("Sound card to imitate")), 1, 0);
    g->addWidget(c, 1, 1);
    g->addWidget(new QCheckBox(tr2("Play it on this computer")), 2, 0, 1, 2);
    g->addWidget(new QCheckBox(tr2("Also the PC speaker")), 3, 0, 1, 2);
    g->addWidget(new QLabel(tr2("Volume")), 4, 0);
    g->addWidget(new QSlider(Qt::Horizontal), 4, 1);
    g->setRowStretch(5, 1);
    return w;
}
