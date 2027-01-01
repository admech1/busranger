// Hard disk for the PC under test: the card's option ROM shows it as a BIOS drive, the image file stays on this computer.
// DOS keeps parts of the disk in memory. So the image must not change, be swapped or go away between the PC's first read and its next start.
#pragma once
#include <QFile>
#include <QObject>
#include <QTimer>
#include "links.h"

class HddServer : public QObject {
    Q_OBJECT
public:
    enum State { NoLink, NoAnswer, Off, Armed /* set up, comes with the next start of the PC */, On };
    explicit HddServer(QObject *parent = nullptr);
    void setLink(Link *l);
    void onFrame(const Frame &f);                    // SLOT_STATUS, HDD_*, RESET_EDGE
    bool open(const QString &file, QString *err);    // empty = close. Refused while the PC uses the disk
    QString file() const { return name_; }
    QString geometry() const;
    static bool sizeOf(const QString &file, uint32_t *sectors, int *cyls, int *heads, int *spt);
    void setRunning(bool on);
    State state() const { return state_; }
    bool known() const { return link_ && haveCfg_ && got_; }        // the card has told what it does; before that inUse() is only a guess
    bool inUse() const { return state_ == On && (used_ || st_.in_use); }
    const aop_hdd_status_t &status() const { return st_; }
    QString lastError() const { return error_; }
    bool readOnly() const { return ro_; }
    bool setReadOnly(bool on);
    bool behind() const { return behind_; }          // after the PC's own hard disks instead of being C:
    bool setBehind(bool on);
    int port() const { return port_; }               // 0-3
    uint16_t romSeg() const { return seg_; }
    bool setAddress(int port, uint16_t seg);
    bool take();                                     // the app wants to change the image: false while the PC uses it
    void giveBack();
signals:
    void changed();
    void activity(bool write);
    void sectors(bool write, uint32_t lba, int count, int bad);
    void written();                                  // quiet for a second after a write
    void note(const QString &text);
private:
    void setState(State s);
    void mount(bool in);
    void config(bool on);
    bool openFile(QString *err);
    uint32_t ident() const;
    bool mine() const { return got_ && (!(st_.disk.flags & AOP_HF_PRESENT) || st_.disk.id == ident()); }   // else the PC uses another image than the one open here
    Link *link_ = nullptr;
    QString name_, error_;
    QFile f_;
    uint32_t sectors_ = 0;
    int cyls_ = 0, heads_ = 0, spt_ = 0, port_ = 0;
    uint16_t seg_ = 0xC800;
    bool ro_ = false, behind_ = false, taken_ = false, used_ = false, asked_ = false, dirty_ = false, haveCfg_ = false, got_ = false;
    State state_ = NoLink;
    aop_hdd_status_t st_{};
    aop_slot_cfg_t cfg_{};
    qint64 seen_ = 0, lastWrite_ = 0;
    QTimer poll_, quiet_;
};
