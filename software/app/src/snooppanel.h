// Snoop tab (monitor design v8, fw-isa 0.1.20+): what the PC under test does on chosen I/O ports, captured passively.
//   - CMOS / RTC (70h index, 71h data): the 128-byte CMOS map as the BIOS reads and writes it, RTC time, checksum.
//   - Printer ports (378h / 278h writes): text the PC prints.
//   - Keyboard controller writes (60h data / 64h command). The controller's replies are not visible on boards that
//     keep it on the X-bus (HW notes 2026-12-04).
//   - POST ports: two programmable ports (80h default; 84h Compaq, 300h some boards).
//   - ROM snoop: the first read of every address in a 64 KB window -> a ROM image + coverage, merged over boots.
#pragma once
#include <QWidget>
#include <QByteArray>
#include <QDateTime>
#include "links.h"
#include "rommerge.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QTableWidget;
class QCheckBox;
class TrigBox;

class SnoopPanel : public QWidget {
    Q_OBJECT
public:
    explicit SnoopPanel(QWidget *parent = nullptr);
    void setLink(Link *l);
    void onFrame(const Frame &f);
    void sendConfig(bool clearRom = false);   // also called after (re)connect
    void clearAll();
    // Slot +5 V state from SLOT_RAILS. An off -> on change starts the RTC battery test (decision 54).
    void slotPower(bool on);

    QByteArray romImage(QString *what) const;   // complete image of the window, else empty and what says what is missing
    TrigBox *trig() const { return trig_; }   // trigger pins: they use the watches of this panel

signals:
    // System BIOS maker found in the F0000 image ("American Megatrends", "Award", "Phoenix") + BIOS date. Only sent once
    // the reads of this session match the image; empty = not known (any more).
    void biosIdentified(const QString &vendor, const QString &detail);
    void slotOff();   // slot +5 V went away: the next boot may be another PC

private:
    void refreshCmos();
    void refreshRom();
    Link *link_ = nullptr;
    TrigBox *trig_ = nullptr;
    QLineEdit *post0_ = nullptr, *post1_ = nullptr;
    QLineEdit *mAddr_[AOP_IOW_MATCHERS] = {}, *mMask_[AOP_IOW_MATCHERS] = {};
    QComboBox *mRw_[AOP_IOW_MATCHERS] = {};
    QComboBox *romWin_ = nullptr, *romPhase_ = nullptr;
    QCheckBox *romOn_ = nullptr;
    QTableWidget *cmosTbl_ = nullptr;
    QLabel *cmosInfo_ = nullptr, *romInfo_ = nullptr;
    QPlainTextEdit *lpt_ = nullptr, *kbc_ = nullptr, *raw_ = nullptr;
    int cmos_[128];
    int cmosIdx_ = -1;
    quint64 nCmos_ = 0;
    int vrtSet_ = 0, vrtClr_ = 0;
    // RTC battery test across a full switch-off: the RTC must have kept counting while the PC was off.
    int powered_ = -1;                 // -1 unknown (app connected to a running PC), 0 off, 1 on
    QDateTime lastRtc_, lastRtcHost_;  // last complete RTC time read and the host clock (UTC) at that moment
    QDateTime offRtc_, offRtcHost_;    // the same, frozen when the slot power went off
    bool awaitRtc_ = false;            // first RTC read after power-on still to come
    QString battVerdict_;
    void rtcRead();                    // called after a read of RTC seconds (reg 0)     // reg D reads with bit 7 (valid RAM and time) set / clear
    QByteArray rom_, cov_;
    int romWinShown_ = -1;
    quint64 romConflicts_ = 0;
    QString biosVendor_;               // vendor + date last sent
    RomMerge merge_;                   // do the reads of this session belong to the stored image?
    void romByte(int a, char d);
    void newRomImage();                // another PC: keep the stored image under a dated name, start empty
    void forgetBios();
};
