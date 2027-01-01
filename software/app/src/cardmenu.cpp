#include "cardmenu.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <cstring>

namespace {
template <class T> bool take(const Frame &f, T &s)
{
    if (f.payload.size() < int(sizeof s)) return false;
    std::memcpy(&s, f.payload.constData(), sizeof s);
    return true;
}
// Values of the Serial box: as in the card's menu; 5 = something only the other panels can set (COM3, COM4), left as it is
enum { SerOff, SerMouse1, SerCom1, SerCom2, SerMouse2, SerOther };
int serialOf(const aop_slot_cfg_t &c)
{
    if (!(c.devices & AOP_SD_COM)) return SerOff;
    const bool mouse = c.options & AOP_SO_MOUSE;
    return c.com_port > 1 ? SerOther : c.com_port ? (mouse ? SerMouse2 : SerCom2) : mouse ? SerMouse1 : SerCom1;
}
enum { HddOff, HddFirst, HddBehind, HddPanelSays };
}

CardMenu::CardMenu(QWidget *parent) : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    state_ = new QLabel;
    state_->setWordWrap(true);
    v->addWidget(state_);
    on_ = new QCheckBox(tr("Show the card's start-up screens and its menu on the test PC"));
    on_->setToolTip(tr("When the test PC starts, the card shows its picture first. X opens the menu there."));
    v->addWidget(on_);
    auto *f = new QFormLayout;
    for (auto *&b : box_) { b = new QComboBox; b->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon); b->setMinimumContentsLength(16); }
    auto *vid = new QHBoxLayout;
    vid->addWidget(box_[Video], 1);
    auto *more = new QPushButton(tr("Add or rename..."));
    more->setToolTip(tr("Opens the Video BIOS panel"));
    connect(more, &QPushButton::clicked, this, &CardMenu::videoWanted);
    vid->addWidget(more);
    f->addRow(tr("Video BIOS"), vid);
    box_[Boot]->addItem(tr("A:, then the card's disk"), 0);
    box_[Boot]->addItem(tr("The card's disk, then A:"), 1);
    box_[Boot]->addItem(tr("As the PC's BIOS decides"), 2);
    f->addRow(tr("Start from"), box_[Boot]);
    box_[Hdd]->addItem(tr("Off"), HddOff);
    box_[Hdd]->addItem(tr("On, as drive C:"), HddFirst);
    box_[Hdd]->addItem(tr("On, after the PC's own"), HddBehind);
    box_[Hdd]->addItem(tr("On, as set in the Hard disk panel"), HddPanelSays);
    f->addRow(tr("Card's hard disk"), box_[Hdd]);
    box_[Serial]->addItem(tr("Off"), SerOff);
    box_[Serial]->addItem(tr("This computer's mouse on COM1"), SerMouse1);
    box_[Serial]->addItem(tr("COM1"), SerCom1);
    box_[Serial]->addItem(tr("COM2"), SerCom2);
    box_[Serial]->addItem(tr("This computer's mouse on COM2"), SerMouse2);
    f->addRow(tr("Serial port"), box_[Serial]);
    box_[Floppy]->addItem(tr("Off"), 0);
    box_[Floppy]->addItem(tr("On, instead of the PC's"), 1);
    f->addRow(tr("Floppy drives"), box_[Floppy]);
    box_[Screens]->addItem(tr("Both"), 0);
    box_[Screens]->addItem(tr("Video BIOS only"), 1);
    box_[Screens]->addItem(tr("Card BIOS only"), 2);
    box_[Screens]->addItem(tr("None"), 3);
    f->addRow(tr("Start-up screens"), box_[Screens]);
    v->addLayout(f);
    auto *h = new QHBoxLayout;
    save_ = new QPushButton(tr("Save in the card"));
    save_->setObjectName("primary");
    undo_ = new QPushButton(tr("Undo changes"));
    restart_ = new QPushButton(tr("Restart the test PC"));
    restart_->setToolTip(tr("The settings count from the PC's next start"));
    connect(save_, &QPushButton::clicked, this, &CardMenu::save);
    connect(undo_, &QPushButton::clicked, this, &CardMenu::undo);
    connect(restart_, &QPushButton::clicked, this, [this] {
        // A new video BIOS gets into the card's video memory only when the graphics card starts again; the card presses reset with that
        if (haveGfx_ && (gfx_.flags & AOP_GXF_ON) && haveList_ && list_.loaded != 0xFF && list_.loaded != list_.chosen) {
            const aop_gfx_cmd_t c{AOP_GX_ON, uint8_t(gfx_.flags & AOP_GXF_BUS8), 0};
            send(AOP_GFX_CMD, &c, sizeof c);
        } else emit restartWanted();
    });
    for (auto *b : {save_, undo_, restart_}) h->addWidget(b);
    h->addStretch(1);
    v->addLayout(h);
    msg_ = new QLabel;
    msg_->setWordWrap(true);
    v->addWidget(msg_);
    auto *g = new QGroupBox(tr("Work the menu on the test PC from here"));
    auto *k = new QHBoxLayout(g);
    const struct { QString t, tip; uint8_t key; } l[] = {{"X", tr("Opens the menu while the start-up screens are shown"), 'X'}, {QChar(0x2191), tr("Up"), 1}, {QChar(0x2193), tr("Down"), 2}, {QChar(0x2190), tr("Change"), 3}, {QChar(0x2192), tr("Change"), 4}, {tr("Enter"), tr("Do it"), 5}, {tr("Leave"), tr("Esc in the menu: leave without saving"), 6}};
    for (int i = 0; i < 7; i++) {
        keys_[i] = new QPushButton(l[i].t);
        keys_[i]->setToolTip(l[i].tip);
        if (i < 5) keys_[i]->setMaximumWidth(44);
        connect(keys_[i], &QPushButton::clicked, this, [this, c = l[i].key] { key(c); });
        k->addWidget(keys_[i]);
    }
    k->addStretch(1);
    v->addWidget(g);
    v->addStretch(1);
    connect(on_, &QCheckBox::clicked, this, [this] { edited_ = true; refresh(); });
    for (auto *b : box_) connect(b, qOverload<int>(&QComboBox::activated), this, [this] { edited_ = true; refresh(); });
    poll_.setInterval(5000);                           // the menu on the test PC changes the same settings
    connect(&poll_, &QTimer::timeout, this, &CardMenu::ask);
    wait_.setSingleShot(true);
    connect(&wait_, &QTimer::timeout, this, [this] { end(tr("The card does not answer. Not everything may be saved.")); });
    refresh();
}

QString CardMenu::message() const { return msg_->text(); }
int CardMenu::value(Line l) const { return box_[l]->currentData().toInt(); }
void CardMenu::choose(Line l, int x) { const int i = box_[l]->findData(x); if (i >= 0) { box_[l]->setCurrentIndex(i); edited_ = true; refresh(); } }
void CardMenu::setOn(bool on) { on_->setChecked(on); edited_ = true; refresh(); }
void CardMenu::undo() { edited_ = false; msg_->clear(); refresh(); }
void CardMenu::key(uint8_t k) { if (link_) link_->send(AOP_NODE_ISA, AOP_MENU_KEY, &k, 1); }

void CardMenu::setLink(Link *l)
{
    if (!l && step_) end(tr("The connection to the card has ended. Not everything may be saved."));
    link_ = l;
    haveSlot_ = haveList_ = haveMenu_ = haveGfx_ = edited_ = false;
    if (l) { msg_->clear(); poll_.start(); ask(); } else poll_.stop();
    refresh();
}

void CardMenu::send(uint16_t type, const void *d, uint16_t n) { link_->send(AOP_NODE_ISA, type, d, n); seq_ = link_->lastSeq(); }

void CardMenu::ask()
{
    if (!link_ || step_) return;
    send(AOP_SLOT_CFG);
    send(AOP_VBIOS_CMD);
    send(AOP_MENU_CFG);
    const aop_gfx_cmd_t c{AOP_GX_STATUS, 0, 0};
    send(AOP_GFX_CMD, &c, sizeof c);
}

void CardMenu::refresh()
{
    const bool can = link_ && !step_, dev = can && haveSlot_, all = dev && haveMenu_;
    if (!edited_ && !step_) {
        const auto set = [this](Line l, int x) { box_[l]->setCurrentIndex(box_[l]->findData(x)); };
        on_->setChecked(haveSlot_ && (slot_.cfg.devices & AOP_SD_CARDBIOS));
        const int other = box_[Serial]->findData(SerOther), ser = haveSlot_ ? serialOf(slot_.cfg) : int(SerOff);
        if (other >= 0) box_[Serial]->removeItem(other);
        if (ser == SerOther) box_[Serial]->addItem((slot_.cfg.options & AOP_SO_MOUSE ? tr("This computer's mouse on COM%1") : tr("COM%1")).arg(slot_.cfg.com_port + 1), SerOther);
        set(Serial, ser);
        set(Floppy, haveSlot_ && (slot_.cfg.devices & AOP_SD_FLOPPY) ? 1 : 0);
        const int place = haveMenu_ ? menu_.cfg.place : 0;
        set(Hdd, !haveSlot_ || !(slot_.cfg.devices & AOP_SD_HDD) ? HddOff : place == 1 ? HddFirst : place == 2 ? HddBehind : HddPanelSays);
        set(Boot, haveMenu_ ? menu_.cfg.boot : 0);
        set(Screens, haveMenu_ ? menu_.cfg.screens : 0);
        box_[Video]->clear();
        for (int i = 0; haveList_ && i < int(AOP_VBIOS_PLACES); i++)
            if (list_.slot[i].name[0]) box_[Video]->addItem(QString::fromLatin1(list_.slot[i].name, int(qstrnlen(list_.slot[i].name, sizeof list_.slot[i].name))), i);
        set(Video, haveList_ ? list_.chosen : -1);
    }
    on_->setEnabled(dev);
    for (int l : {Serial, Floppy, Hdd}) box_[l]->setEnabled(dev);
    for (int l : {Boot, Screens}) box_[l]->setEnabled(all);
    box_[Video]->setEnabled(can && haveList_ && box_[Video]->count());
    save_->setEnabled(dev && edited_);
    undo_->setEnabled(can && edited_);
    restart_->setEnabled(can && !edited_);
    const bool there = dev && (slot_.cfg.devices & AOP_SD_CARDBIOS);
    for (auto *b : keys_) b->setEnabled(there);
    QString s = !link_ ? tr("No card connected.") : !haveSlot_ ? tr("This card does not answer about its settings (rev 15 or later is needed).")
              : !haveMenu_ ? tr("This card's firmware does not have the menu yet, or not all of it. Update it in the Connections panel.")
              : slot_.err == AOP_SE_OLD ? tr("The FPGA design in the card is too old for the menu: version 7 is needed.")
              : there ? tr("<b style='color:#4CC36A'>The menu is on.</b> Press X on the test PC while the start-up screens are shown.")
                      : tr("The menu is off: the test PC starts without the card's screens.");
    if (haveMenu_ && (menu_.flags & 2)) s += "<br>" + tr("<span style='color:#FFB040'>The video BIOS chosen last did not start the PC. The card went back to the earlier one.</span>");
    else if (haveMenu_ && (menu_.flags & 4)) s += "<br>" + tr("The chosen video BIOS has not started the PC yet. If it can't, the card goes back to the earlier one.");
    state_->setText(s);
}

aop_slot_cfg_t CardMenu::wanted() const                // lines that were not touched keep what the other panels set
{
    aop_slot_cfg_t c = slot_.cfg;
    const auto dev = [&c](uint8_t bit, bool on) { c.devices = uint8_t(on ? c.devices | bit : c.devices & ~bit); };
    dev(AOP_SD_CARDBIOS, on_->isChecked());
    dev(AOP_SD_HDD, value(Hdd) != HddOff);
    dev(AOP_SD_FLOPPY, value(Floppy));
    if (value(Floppy) && !c.fdc_irq) c.fdc_irq = 6;
    const int s = value(Serial);
    if (s != serialOf(slot_.cfg)) {
        dev(AOP_SD_COM, s != SerOff);
        const bool mouse = s == SerMouse1 || s == SerMouse2, two = s == SerCom2 || s == SerMouse2;
        c.options = uint8_t(mouse ? c.options | AOP_SO_MOUSE : c.options & ~AOP_SO_MOUSE);
        if (s != SerOff) { c.com_port = two; c.com_irq = two ? 3 : 4; }
    }
    return c;
}

void CardMenu::save()
{
    if (!link_ || step_ || !haveSlot_ || !edited_) return;
    newSlot_ = wanted();
    newMenu_ = menu_.cfg;
    newMenu_.boot = uint8_t(value(Boot));
    newMenu_.screens = uint8_t(value(Screens));
    const int h = value(Hdd);
    if (h != HddOff) newMenu_.place = uint8_t(h == HddFirst ? 1 : h == HddBehind ? 2 : 0);
    newVideo_ = haveList_ && box_[Video]->currentIndex() >= 0 ? value(Video) : -1;
    msg_->setStyleSheet({});
    msg_->setText(tr("Saving..."));
    step_ = 0;
    next();
    refresh();
}

void CardMenu::next()
{
    step_++;
    wait_.start(5000);
    if (step_ == 1) { send(AOP_SLOT_CFG, &newSlot_, sizeof newSlot_); return; }
    if (step_ == 2) { const uint8_t on = newSlot_.devices != 0; send(AOP_SLOT_SAVE, &on, 1); return; }
    if (step_ == 3) {
        if (haveMenu_) { send(AOP_MENU_CFG, &newMenu_, sizeof newMenu_); return; }
        step_++;
    }
    if (step_ == 4 && newVideo_ >= 0 && newVideo_ != list_.chosen) {
        aop_vbios_cmd_t c{};
        c.op = AOP_VB_CHOOSE; c.slot = uint8_t(newVideo_);
        send(AOP_VBIOS_CMD, &c, sizeof c);
        return;
    }
    end({});
}

void CardMenu::end(const QString &err)
{
    wait_.stop();
    step_ = 0;
    edited_ = false;
    msg_->setStyleSheet(err.isEmpty() ? "color:#4CC36A;" : "color:#FFB040;");
    msg_->setText(err.isEmpty() ? tr("Saved in the card. It counts from the test PC's next start.") : err);
    emit note(tr("Card BIOS menu: %1").arg(msg_->text()));
    ask();
    refresh();
    emit saved(err.isEmpty());
}

void CardMenu::onFrame(const Frame &f)
{
    const bool mine = step_ && f.hdr.seq == seq_;
    if (f.hdr.type == AOP_SLOT_STATUS) {
        aop_slot_status_t s;
        if (!take(f, s)) return;
        slot_ = s; haveSlot_ = true;
        if (mine && (step_ == 1 || step_ == 2)) {
            if (s.err != AOP_SE_OK && s.err != AOP_SE_NO_DESIGN) {
                end(s.err == AOP_SE_IRQ ? tr("Not possible together on this card: the floppy drives and this serial port share an interrupt line. Nothing was changed.")
                  : s.err == AOP_SE_OLD ? tr("The FPGA design in the card is too old for this: version 7 is needed. Nothing was changed.")
                  : s.err == AOP_SE_ROM || s.err == AOP_SE_BAD ? tr("The card did not take these settings together. An option ROM loaded by hand can't be used with the menu or the hard disk.")
                  : tr("The card refused (error %1).").arg(s.err));
                return;
            }
            next();
        }
    } else if (f.hdr.type == AOP_MENU_STATUS) {
        aop_menu_status_t s;
        if (!take(f, s)) return;
        menu_ = s; haveMenu_ = true;
        if (mine && step_ == 3) { if (s.err) { end(tr("The card did not take the start order or the start-up screens.")); return; } next(); }
    } else if (f.hdr.type == AOP_VBIOS_LIST) {
        aop_vbios_list_t s;
        if (!take(f, s)) return;
        list_ = s; haveList_ = true;
        if (mine && step_ == 4) { end(s.err ? tr("The card no longer has that video BIOS. The other settings are saved.") : QString()); return; }
    } else if (f.hdr.type == AOP_GFX_STATUS) {
        if (take(f, gfx_)) haveGfx_ = true;
        return;
    } else return;
    refresh();
}
