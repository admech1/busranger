#include "sidpanel.h"
#include "links.h"
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QGuiApplication>
#include <QHideEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QShortcut>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QSettings>
#include <QTimer>
#include <QVBoxLayout>

// The chip from above, with its supply pins in colour
class SidPicture : public QWidget {
public:
    SidPicture() { setFixedSize(300, 262); }
    void set(const QString &pin28, int mv) { p28_ = pin28; mv_ = mv; on_ = mv >= 1000; update(); }   // mv < 0: not measured yet
protected:
    void paintEvent(QPaintEvent *) override
    {
        static const char *const n[28] = {"CAP1A", "CAP1B", "CAP2A", "CAP2B", "RES", "CLK", "R/W", "CS", "A0", "A1", "A2", "A3", "A4", "GND",
                                          "D0", "D1", "D2", "D3", "D4", "D5", "D6", "D7", "POT Y", "POT X", "+5 V", "EXT IN", "AUDIO", ""};
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QFont f = font();
        f.setPixelSize(11);
        p.setFont(f);
        const QRectF body(90, 6, 120, 250);
        p.setPen(QColor(0x5A, 0x61, 0x6C));
        p.setBrush(QColor(0x14, 0x16, 0x1A));
        p.drawRoundedRect(body, 4, 4);
        p.drawChord(QRectF(138, -4, 24, 20), 180 * 16, 180 * 16);
        p.setBrush(QColor(0xC9, 0xCE, 0xD6));
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(100, 15), 3, 3);
        for (int i = 1; i <= 28; i++) {
            const bool left = i <= 14;
            const double y = 15 + (left ? i - 1 : 28 - i) * 17.8;
            const QColor c = i == 28 ? QColor(0xFF, 0x7A, 0x6B) : i == 25 ? QColor(0xFF, 0xC9, 0x4D) : i == 14 ? QColor(0x9A, 0xA2, 0xAE) : QColor(0x5A, 0x61, 0x6C);
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawRect(QRectF(left ? 80 : 210, y - 4, 10, 8));
            p.setPen(i == 28 || i == 25 || i == 14 ? c : QColor(0xC9, 0xCE, 0xD6));
            p.drawText(QRectF(left ? 0 : 224, y - 8, 76, 16), Qt::AlignVCenter | (left ? Qt::AlignRight : Qt::AlignLeft), i == 28 ? p28_ : QString(n[i - 1]));
            p.setPen(QColor(0x8A, 0x90, 0x99));
            p.drawText(QRectF(left ? 94 : 184, y - 8, 22, 16), Qt::AlignVCenter | (left ? Qt::AlignLeft : Qt::AlignRight), i == 1 ? QString() : QString::number(i));
        }
        f.setPixelSize(11);
        f.setBold(true);
        p.setFont(f);
        p.setPen(on_ ? QColor(0xFF, 0x7A, 0x6B) : QColor(0x8A, 0x90, 0x99));
        p.drawText(QRectF(116, 100, 68, 60), Qt::AlignCenter | Qt::TextWordWrap, on_ ? SidPanel::tr("%1 V ON").arg(mv_ / 1000.0, 0, 'f', 1) : mv_ < 0 ? SidPanel::tr("Not measured yet") : SidPanel::tr("OFF"));
    }
private:
    QString p28_;
    bool on_ = false;
    int mv_ = -1;
};

// The switch SW1 as it should be set. ON is drawn at the top, on the real one it is printed.
class SwitchPicture : public QWidget {
public:
    SwitchPicture() { setFixedSize(132, 78); }
    void set(bool on) { on_ = on; update(); }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QFont f = font();
        f.setPixelSize(11);
        f.setBold(true);
        p.setFont(f);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0x2B, 0x5D, 0xA8));
        p.drawRoundedRect(QRectF(1, 1, 130, 76), 4, 4);
        p.setPen(Qt::white);
        p.drawText(QRectF(6, 3, 60, 14), Qt::AlignLeft | Qt::AlignVCenter, "ON");
        for (int i = 0; i < 4; i++) {
            const double x = 12 + i * 29;
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0x12, 0x24, 0x40));
            p.drawRect(QRectF(x, 19, 20, 38));
            p.setBrush(Qt::white);
            p.drawRect(QRectF(x + 2, on_ ? 21 : 38, 16, 17));
            p.setPen(Qt::white);
            p.drawText(QRectF(x, 60, 20, 14), Qt::AlignCenter, QString::number(i + 1));
        }
    }
private:
    bool on_ = true;
};

// How the chip sits on the tester board rev 3.0, seen from above with the slot at the top
class SocketPicture : public QWidget {
public:
    SocketPicture() { setFixedSize(172, 96); }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QFont f = font();
        f.setPixelSize(11);
        f.setBold(true);
        p.setFont(f);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0x17, 0x5A, 0x34));
        p.drawRoundedRect(QRectF(1, 1, 170, 94), 4, 4);
        p.setBrush(QColor(0x12, 0x14, 0x18));
        p.drawRect(QRectF(12, 6, 148, 9));                   // the slot
        const QRectF chip(24, 34, 138, 34);
        p.setBrush(QColor(0xC9, 0xCE, 0xD6));
        for (int i = 0; i < 14; i++) { const double x = 29 + i * 9.7; p.drawRect(QRectF(x, 28, 4, 6)); if (i) p.drawRect(QRectF(x, 68, 4, 6)); }
        p.setBrush(QColor(0xFF, 0xC9, 0x4D));
        p.drawRect(QRectF(28, 68, 6, 9));                    // pin 1
        p.setBrush(QColor(0x14, 0x16, 0x1A));
        p.drawRect(chip);
        p.setBrush(QColor(0x17, 0x5A, 0x34));
        p.drawChord(QRectF(17, 43, 14, 16), 270 * 16, 180 * 16);
        p.setPen(QColor(0xC9, 0xCE, 0xD6));
        p.drawText(chip, Qt::AlignCenter, "SID");
        p.setPen(QColor(0xFF, 0xC9, 0x4D));
        p.drawText(QRectF(38, 77, 80, 15), Qt::AlignLeft | Qt::AlignVCenter, "PIN 1");
    }
};

SidPanel::SidPanel(QWidget *parent) : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    not_ = new QLabel;
    not_->setObjectName("notice");
    not_->setWordWrap(true);
    v->addWidget(not_);
    warn_ = new QLabel(tr("<b>The wrong voltage destroys the chip. Read the marking first.</b>"
                          "<table cellspacing=0 cellpadding=2><tr><td><b>6581</b></td><td>&nbsp; 12 V on pin 28 &nbsp;</td><td>switch SW1: all four OFF</td></tr>"
                          "<tr><td><b>8580, 6582</b></td><td>&nbsp; 9 V on pin 28 &nbsp;</td><td>switch SW1: all four ON</td></tr></table>"
                          "<ul style='margin-left:-22px'><li><b>Put a chip in or take it out only when the app says it is off and the board's blue SID ON light is out.</b> The same goes for moving the levers of SW1. The app switches the chip on for the test and off again after it. If the light stays on, pull the tester board's USB plug.</li>"
                          "<li>12 V can kill an 8580 or 6582. With all four levers of SW1 ON, the board can't switch to 12 V. Some chips are sold with false markings, so test every chip with all four ON first. Set them all OFF only when the chip has answered like a 6581, and back to ON afterwards. Never mix ON and OFF, or the filter sounds wrong or 12 V does not come.</li>"
                          "<li><b>With the chip on, the green 9 V light belongs on and the red 12 V light off.</b> At 12 V it is the other way round. If the red one is on and you have not allowed 12 V in the app, switch off and do not use the board with a chip. The lights do not show every fault, the voltage in the app counts.</li>"
                          "<li><b>Before you plug the card into the tester board: pull both USB plugs, the card's and the tester's, take BENCH ON off and set SW1 all ON.</b> The card's bracket belongs on the right, its parts to the front. The app checks which way round the card is before it switches on.</li>"
                          "<li>Jumper BENCH ON (JP2) is only for the check with the meter below. With it on, a card that is the wrong way round gets 9 or 12 V on a chip that is made for 6.5 V, and the app can't prevent it.</li>"
                          "<li><b>Check yourself which way round the chip is. The app looks for a backwards chip with a weak voltage first, but it can miss one, above all an 8580 or 6582.</b> The limits are calculated and not tried on a real chip. On the tester board rev 3.0 the notch belongs on the left, with pin 1 at the lower left, at the print PIN 1. Up to rev 2.9 it was the other way round, so read the revision on the board. The wrong way round, the chip can die.</li>"
                          "<li>The app switches off when the voltage on pin 28 is wrong. It cannot see a short circuit on the chip's 5 V, so switch off if the chip or the board gets too hot to touch. A good 6581 gets warm to hot.</li>"
                          "<li>Never plug the tester board into a PC, and no other card beside it. It uses the slot's contacts for other things.</li>"
                          "<li>Touch bare metal first, static can kill a SID.</li></ul>"));
    warn_->setObjectName("sidWarning");
    warn_->setStyleSheet("QLabel#sidWarning { background:#3A1A18; color:#FFD9D3; border:1px solid #FF7A6B; border-radius:6px; padding:8px; }");
    warn_->setWordWrap(true);
    v->addWidget(warn_);
    auto *first = new QLabel(tr("<b>Before the first chip, with the socket empty, SW1 all ON, BENCH ON off and no card fitted</b>"
                                "<ol style='margin-left:-18px'><li>Plug in the tester board's USB cable, with a short lead to a 5 V charger or powered hub of 1 A or more, not to a PC's own port. The blue SID ON light must stay off.</li>"
                                "<li>Fit BENCH ON. The blue and the green light come on, the red one stays off. Between 15V and GND there must be about 15 V. Set that on the step-up module before the 7809 is soldered in.</li>"
                                "<li>Between VDD and GND there must be 8.6 to 9.4 V, between 5V and GND 4.75 to 5.25 V. If VDD is higher, try another 7809.</li>"
                                "<li>Pull the plug, set SW1 all OFF, plug in again: VDD must be the same as before and the red light off. If VDD is about 12 V or the red light is on, the board has a fault: do not fit a chip.</li>"
                                "<li>Take BENCH ON off: VDD must fall to about 0 V. Set SW1 back to all ON.</li></ol>"));
    first->setObjectName("notice");
    first->setWordWrap(true);
    v->addWidget(first);
    auto *page = v;
    auto *two = two_ = new QBoxLayout(QBoxLayout::TopToBottom);   // left the test, right the chip; below each other when narrow
    v = new QVBoxLayout;
    two->addLayout(v, 1);
    auto *h = new QHBoxLayout;
    h->addWidget(new QLabel(tr("Marking on the chip")));
    chip_ = new QComboBox;
    chip_->addItems({tr("Not sure"), "6581", tr("8580 or 6582")});
    h->addWidget(chip_);
    h->addStretch(1);
    v->addLayout(h);
    auto *hw = new QHBoxLayout;
    sw_ = new SwitchPicture;
    swText_ = new QLabel;
    swText_->setWordWrap(true);
    hw->addWidget(sw_);
    hw->addWidget(swText_, 1);
    v->addLayout(hw);
    auto *hc = new QHBoxLayout;
    caps_ = new QComboBox;
    caps_->addItem(tr("Please choose"), "");                 // the card can't read the switch
    caps_->addItem(tr("All four ON"), "22n");
    caps_->addItem(tr("All four OFF"), "470p");
    connect(caps_, &QComboBox::currentIndexChanged, this, [this] { setReady(false); refresh(); });
    hc->addWidget(new QLabel(tr("SW1 on your board is now")));
    hc->addWidget(caps_);
    hc->addStretch(1);
    v->addLayout(hc);
    capHint_ = new QLabel;
    capHint_->setWordWrap(true);
    v->addWidget(capHint_);
    volts_ = new QLabel;
    volts_->setWordWrap(true);
    v->addWidget(volts_);
    auto *hs = new QHBoxLayout;
    simText_ = new QLabel(tr("Simulated chip"));
    simChip_ = new QComboBox;
    for (int i = 0; i < SidSim::COUNT; i++) simChip_->addItem(SidSim::name(i));
    hs->addWidget(simText_);
    hs->addWidget(simChip_);
    hs->addStretch(1);
    v->addLayout(hs);
    ready_ = new QCheckBox(tr("Marking and switch SW1 checked, BENCH ON is off"));
    ready_->setToolTip(tr("Has to be ticked again for every chip"));
    v->addWidget(ready_);
    auto *hp = new QHBoxLayout;
    auto *how = new QLabel(tr("<b>Notch on the left, pin 1 at the lower left</b>, with the slot at the top. This is for the tester board rev 3.0. Up to rev 2.9 the chip goes in the other way round."));
    how->setWordWrap(true);
    hp->addWidget(new SocketPicture);
    hp->addWidget(how, 1);
    v->addLayout(hp);
    pin1_ = new QCheckBox(tr("Board is rev 3.0, notch on the left, pin 1 at PIN 1 (the app can miss mistakes)"));
    pin1_->setToolTip(ready_->toolTip());
    v->addWidget(pin1_);
    record_ = new QCheckBox(tr("Then record the 33 second test run, to compare chips"));
    v->addWidget(record_);
    auto *b = new QHBoxLayout;
    run_ = new QPushButton(tr("Switch on and test"));
    run_->setObjectName("primary");
    off_ = new QPushButton(tr("Switch off"));
    off_->setToolTip(tr("Ends the test and switches the chip off"));
    copy_ = new QPushButton(tr("Copy result"));
    b->addWidget(run_);
    b->addWidget(off_);
    b->addStretch(1);
    b->addWidget(copy_);
    v->addLayout(b);
    head_ = new QLabel;
    head_->setWordWrap(true);
    v->addWidget(head_);
    list_ = new QLabel;
    list_->setWordWrap(true);
    list_->setTextFormat(Qt::RichText);
    list_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    v->addWidget(list_);
    v->addStretch(1);
    pic_ = new SidPicture;
    two->addWidget(pic_, 0, Qt::AlignTop);
    page->addLayout(two);
    v = page;
    auto *more = new QLabel(tr("Not covered: the inputs POT X, POT Y and EXT IN, band-pass, sync and ring modulation, and how the filter sounds. With SW1 set right for the chip, the filter has the same capacitors as in a C64."));
    more->setObjectName("muted");
    more->setWordWrap(true);
    v->addWidget(more);
    v->addStretch(1);
    clock_.setInterval(150);
    connect(&clock_, &QTimer::timeout, this, &SidPanel::tick);
    connect(run_, &QPushButton::clicked, this, &SidPanel::start);
    connect(off_, &QPushButton::clicked, this, &SidPanel::stop);
    connect(copy_, &QPushButton::clicked, this, [this] { QGuiApplication::clipboard()->setText(report()); });
    connect(chip_, &QComboBox::currentIndexChanged, this, [this] { setReady(false); setSwitch(QString()); refresh(); });
    connect(simChip_, &QComboBox::currentIndexChanged, this, [this] { setReady(false); });
    connect(ready_, &QCheckBox::toggled, this, [this](bool on) {
        if (on && !running() && mv_ < 1000) { lines_.clear(); verdict_.clear(); faulty_ = false; }   // the last chip's result must not look like this one's
        refresh();
    });
    connect(pin1_, &QCheckBox::toggled, this, &SidPanel::refresh);
    refresh();
    for (QComboBox *b : {chip_, caps_, simChip_}) b->installEventFilter(this);
}

void SidPanel::choose(SidTest::Say s, int c) { chip_->setCurrentIndex(s); simChip_->setCurrentIndex(c); setSwitch(s == SidTest::Is6581 ? "470p" : "22n"); }
void SidPanel::setReady(bool on) { ready_->setChecked(on); pin1_->setChecked(on); }
void SidPanel::setRecord(bool on) { record_->setChecked(on); }
void SidPanel::setSwitch(const QString &c) { caps_->setCurrentIndex(std::max(0, caps_->findData(c))); }
bool SidPanel::switchOk() const   // 12 V must stay locked unless the user says that it is a 6581
{
    const QString c = caps_->currentData().toString();
    return c == "22n" || (c == "470p" && chip_->currentIndex() == SidTest::Is6581);
}
void SidPanel::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    const int need = two_->itemAt(0)->minimumSize().width() + pic_->width() + 60;            // the warnings must never be cut off
    two_->setDirection(width() < need ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
}
// The wheel over a drop-down scrolls the page. It must not change the marking or the switch setting unnoticed
bool SidPanel::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() != QEvent::Wheel || !qobject_cast<QComboBox *>(o)) return QWidget::eventFilter(o, e);
    e->ignore();                                             // goes on to the page
    return true;
}

void SidPanel::hideEvent(QHideEvent *e) 
{
    // Only if it stays hidden: opening another panel or "Own window" hides it for a moment, and must not end the test
    if (!e->spontaneous()) QTimer::singleShot(0, this, [this] { if (!isVisible()) stop(); });
    QWidget::hideEvent(e);
}

void SidPanel::setLink(Link *l)
{
    stop();
    link_ = l;
    refresh();
}

void SidPanel::start()
{
    // Only the simulated board so far. A real one gets its own SidBus here, once the FPGA design and the firmware for it exist.
    if (running() || !ready_->isChecked() || !pin1_->isChecked() || !switchOk() || !qobject_cast<SimLink *>(link_)) return;
    lines_.clear();
    verdict_.clear();
    faulty_ = false;
    mv_ = -1;
    sim_ = std::make_unique<SidSim>(simChip_->currentIndex());
    test_ = std::make_unique<SidTest>(sim_.get(), SidTest::Say(chip_->currentIndex()), record_->isChecked(), caps_->currentData().toString() != "470p");
    clock_.setInterval(150);
    clock_.start();
    refresh();
    emit runningChanged(true);
}

void SidPanel::stop()
{
    if (!running()) return;
    finish();
}

void SidPanel::finish()
{
    clock_.stop();
    test_->stop();                                           // the chip is off from here, or the result says that it is not
    verdict_ = test_->verdict();
    lines_ = test_->lines();
    faulty_ = test_->faulty();
    mv_ = test_->millivolts();
    const auto sound = test_->takeSound();
    const QString type = test_->found() == SidTest::Is6581 ? "6581" : "8580";
    test_.reset();
    highest_ = sim_->highest();
    sim_.reset();
    setReady(false);                                         // the next chip has to be checked again
    refresh();
    emit runningChanged(false);
    if (!sound.empty()) emit recorded(sound, type, caps_->currentData().toString());
}

bool SidPanel::question12()
{
    QMessageBox box(QMessageBox::Warning, tr("Allow 12 V?"), tr("The chip answers like a 6581, and you chose 6581.\n\nSwitch pin 28 to 12 V now? The four levers of SW1 must be OFF for it. This would destroy an 8580 or 6582. Say yes only if the marking on the chip says 6581.\n\nThe chip has 9 V while this question waits. Esc is E-STOP: it ends the test and switches the chip off."),
                    QMessageBox::Yes | QMessageBox::No, this);
    box.setDefaultButton(QMessageBox::No);
    box.setEscapeButton(QMessageBox::No);                    // closing the window
    auto *esc = new QShortcut(QKeySequence(Qt::Key_Escape), &box);   // the main window's own Esc does not work behind a question
    connect(esc, &QShortcut::activated, this, [this] { emit estopWanted(); stop(); });
    connect(this, &SidPanel::runningChanged, &box, [&box](bool on) { if (!on) box.done(QMessageBox::No); });
    return box.exec() == QMessageBox::Yes;
}

void SidPanel::tick()
{
    if (!running()) return;
    if (asking_) {                                           // the chip has 9 V while the question waits
        if (!test_->guard()) finish();
        return;
    }
    const auto n = test_->step();
    if (n == SidTest::Done) { finish(); return; }
    if (test_->recording()) clock_.setInterval(10);
    if (n == SidTest::Ask12) {
        asking_ = true;
        refresh();
        const QPointer<SidPanel> self(this);
        const bool yes = allow12 ? allow12() : question12();
        if (!self) return;
        asking_ = false;
        if (!running()) return;                              // switched off or disconnected meanwhile
        test_->answer12(yes);
    }
    refresh();
}

QString SidPanel::report() const
{
    static const char *const s[] = {QT_TR_NOOP("OK"), QT_TR_NOOP("FAULT"), QT_TR_NOOP("LOOK"), QT_TR_NOOP("NOT TESTED")};
    QString t = tr("SID test, %1").arg(QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm")) + "\n" + tr("Marking: %1").arg(chip_->currentText()) + "\n" + verdict_ + "\n";
    for (const auto &l : lines_) t += QString("%1  %2: %3\n").arg(tr(s[l.state]), l.what, l.text);
    return t;
}

void SidPanel::refresh()
{
    const bool sim = qobject_cast<SimLink *>(link_), run = running();
    const int on = run ? test_->millivolts() : mv_;
    not_->setText(tr("<b>Not working with a real card yet.</b> The tester board is being designed, and the card's FPGA design and firmware for it are not written.") + " " + (sim ? tr("With the simulated card you can try the whole test.") : tr("Connect the simulated rig to try the test.")));
    volts_->setText(chip_->currentIndex() == SidTest::Is6581 ? tr("Supply: <b>9 V first</b>. 12 V only if the chip also answers like a 6581, and after asking you.") : tr("Supply: <b>9 V</b>, never 12 V."));
    simText_->setVisible(sim);
    simChip_->setVisible(sim);
    for (QWidget *w : {static_cast<QWidget *>(chip_), static_cast<QWidget *>(simChip_), static_cast<QWidget *>(ready_), static_cast<QWidget *>(pin1_), static_cast<QWidget *>(record_), static_cast<QWidget *>(caps_)}) w->setEnabled(!run);
    const bool old = chip_->currentIndex() == SidTest::Is6581;
    const QString cap = caps_->currentData().toString();
    sw_->set(!old);
    swText_->setText((old ? tr("<b>6581: all four levers OFF.</b> That allows 12 V and gives the filter 470 pF. Test the chip with all four ON first.")
                      : chip_->currentIndex() == SidTest::Is8580 ? tr("<b>8580, 6582: all four levers ON.</b> That locks the board at 9 V and gives the filter 22 nF.")
                      : tr("<b>Not sure: all four levers ON.</b> That locks the board at 9 V, safe for every type.")) + "<br>" + tr("The side for ON is printed on the switch. Move the levers only when the blue SID ON light is out."));
    capHint_->setText(cap == "470p" && !old ? "<b style='color:#FF7A6B'>" + tr("Not like this: set all four levers ON first, so that the chip can't get 12 V.") + "</b>"
                      : cap == "22n" && old ? tr("Right for the first test, at 9 V only. If the chip answers like a 6581, set all four OFF and test again.") : QString());
    capHint_->setVisible(!capHint_->text().isEmpty());
    run_->setEnabled(sim && !run && ready_->isChecked() && pin1_->isChecked() && switchOk());
    off_->setEnabled(run);
    copy_->setEnabled(!run && !lines_.isEmpty());
    pic_->set(chip_->currentIndex() == SidTest::Is6581 ? tr("+12 V") : chip_->currentIndex() == SidTest::Is8580 ? tr("+9 V") : tr("+9/12 V"), on);
    static const char *const col[] = {"#4CC36A", "#FF5A4D", "#FFC94D", "#8A9099"};
    QString t;
    const auto &ls = run ? test_->lines() : lines_;
    for (const auto &l : ls) t += QString("<p style='margin:3px 0'><b style='color:%1'>%2</b><br>%3</p>").arg(col[l.state], l.what.toHtmlEscaped(), l.text.toHtmlEscaped());
    list_->setText(t);
    list_->setVisible(!t.isEmpty());
    head_->setText(run ? QString("<b>%1</b>").arg(tr("%1...").arg(test_->doing()).toHtmlEscaped()) : verdict_.isEmpty() ? QString() : QString("<b style='font-size:15px;color:%1'>%2</b>").arg(faulty_ ? "#FF5A4D" : "#C9CED6", verdict_.toHtmlEscaped()) + (mv_ < 0 ? QString() : QString("<br><b style='color:%1'>%2</b>").arg(mv_ >= 1000 ? "#FF5A4D" : "#4CC36A", (mv_ >= 1000 ? tr("The chip still has power. Pull the tester board's USB plug before you take it out.") : tr("The chip is off, %1 V on pin 28. You can change it when the SID ON light is out too.").arg(mv_ / 1000.0, 0, 'f', 1)).toHtmlEscaped())));
    head_->setVisible(!head_->text().isEmpty());
}
