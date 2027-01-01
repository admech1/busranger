// The card's own menu (X key at the PC's start) from this computer: the same lines, kept in the card.
#pragma once
#include <QTimer>
#include <QWidget>
#include "links.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;

class CardMenu : public QWidget {
    Q_OBJECT
public:
    enum Line { Video, Boot, Hdd, Serial, Floppy, Screens, Lines };
    explicit CardMenu(QWidget *parent = nullptr);
    void setLink(Link *l);
    void onFrame(const Frame &f);                      // SLOT_STATUS, VBIOS_LIST, MENU_STATUS, GFX_STATUS
    void setOn(bool on);                               // start-up screens and menu on the test PC; not in the card before save()
    void choose(Line l, int value);                    // as if picked in the box; for the tests
    int value(Line l) const;
    void save();
    void undo();
    void key(uint8_t k);                               // to the menu on the test PC
    bool isOn() const { return haveSlot_ && (slot_.cfg.devices & AOP_SD_CARDBIOS); }
    bool edited() const { return edited_; }
    bool busy() const { return step_ != 0; }
    bool ready() const { return haveSlot_ && haveMenu_ && haveList_; }
    QString message() const;
signals:
    void saved(bool ok);
    void restartWanted();
    void videoWanted();                                // to the Video BIOS panel
    void note(const QString &text);
private:
    void ask();
    void refresh();
    void next();
    void end(const QString &err);
    void send(uint16_t type, const void *d = nullptr, uint16_t n = 0);
    aop_slot_cfg_t wanted() const;
    Link *link_ = nullptr;
    QCheckBox *on_;
    QComboBox *box_[Lines];
    QPushButton *save_, *undo_, *restart_, *keys_[7];
    QLabel *state_, *msg_;
    QTimer poll_, wait_;
    aop_slot_status_t slot_{};
    aop_vbios_list_t list_{};
    aop_menu_status_t menu_{};
    aop_gfx_status_t gfx_{};
    bool haveSlot_ = false, haveList_ = false, haveMenu_ = false, haveGfx_ = false, edited_ = false;
    aop_slot_cfg_t newSlot_{};
    aop_menu_cfg_t newMenu_{};
    int newVideo_ = 0, step_ = 0;                      // saving: 1 devices, 2 kept, 3 menu's own, 4 video BIOS
    uint8_t seq_ = 0;
};
