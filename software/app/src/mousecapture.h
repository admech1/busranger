// This computer's mouse on the test PC: the card is a Microsoft serial mouse there (SLOT_CFG with AOP_SO_MOUSE, then MOUSE frames).
#pragma once
#include <QObject>
#include <QTimer>
#include "links.h"

class MouseCapture : public QObject {
    Q_OBJECT
public:
    explicit MouseCapture(QObject *parent = nullptr);
    void setLink(Link *l);
    void onFrame(const Frame &f);                      // SLOT_STATUS
    void setOn(bool on, int port);                     // port 0-3 = COM1-4
    bool known() const { return have_; }
    bool on() const { return have_ && (st_.cfg.devices & AOP_SD_COM) && (st_.cfg.options & AOP_SO_MOUSE); }
    bool running() const { return on() && st_.running; }
    bool driver() const { return running() && (st_.com_lines & 3) == 3; }   // a mouse driver runs in the PC
    bool portTaken() const { return have_ && (st_.cfg.devices & AOP_SD_COM) && !(st_.cfg.options & AOP_SO_MOUSE); }   // as an ordinary serial port
    int port() const;
    int error() const { return st_.err; }
    int speed() const { return speed_; }               // 1-30, 10 = as here
    void setSpeed(int s);
    void move(int dx, int dy);
    void buttons(uint8_t b);
signals:
    void changed();
private:
    void send();
    Link *link_ = nullptr;
    aop_slot_status_t st_{};
    bool have_ = false;
    int speed_, x_ = 0, y_ = 0;                        // not sent yet, in tenths of a step
    uint8_t b_ = 0;
    QTimer t_;
};
