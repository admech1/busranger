// Floppy drives A and B for the PC under test. The image files stay on this computer: the card asks for every sector.
#pragma once
#include <QFile>
#include <QObject>
#include <QTimer>
#include "links.h"

class DiskServer : public QObject {
    Q_OBJECT
public:
    enum State { NoLink, NoAnswer, NoDesign, Off, Armed /* set up, comes when the PC is switched on */, On };
    explicit DiskServer(QObject *parent = nullptr);
    void setLink(Link *l);
    void onFrame(const Frame &f);                    // SLOT_STATUS, DISK_READ, DISK_WRITE
    bool insert(int unit, const QString &file, QString *err);
    void eject(int unit);
    void setProtected(int unit, bool on);
    bool isProtected(int unit) const { return d_[unit].ro; }
    QString file(int unit) const { return d_[unit].name; }
    QString geometry(int unit) const;
    static bool floppySize(qint64 bytes, int *cyls = nullptr, int *heads = nullptr, int *spt = nullptr);
    void setRunning(bool on);                        // the card answers as a floppy controller
    bool running() const { return state_ == On || state_ == Armed; }
    State state() const { return state_; }
    QString lastError() const { return error_; }
    const aop_slot_status_t &status() const { return st_; }
    void setOptions(uint8_t o);
    uint8_t options() const { return opt_; }
    // The app changes the image itself: take the disk out of the drive, and put it back afterwards. False: the PC is writing right now.
    bool take(int unit);
    void giveBack(int unit);
signals:
    void stateChanged();
    void statusChanged();
    void drivesChanged();
    void activity(int unit, bool write);
    void sector(int unit, bool write, int lba, bool ok);
    void written(int unit);                          // the PC has finished writing (quiet for a second)
    void note(const QString &text);
private:
    struct Drive { QString name; QFile f; bool ro = false, taken = false; int cyls = 0, heads = 0, spt = 0; qint64 lastWrite = 0; };
    void sendMount(int unit);
    void sendConfig(bool floppy);
    void setState(State s);
    bool openFile(int unit, QString *err);
    Link *link_ = nullptr;
    Drive d_[2];
    aop_slot_status_t st_{};
    State state_ = NoLink;
    QString error_;
    uint8_t opt_ = AOP_SO_DIR3F7;
    bool mounted_ = false;
    bool asked_ = false;                             // a switch-on was sent: its answer may carry an error
    qint64 seen_ = 0;
    QTimer poll_, quiet_;
    bool dirty_[2] = {};
};
