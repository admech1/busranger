// The card as a serial port of the test PC (SLOT_COM): a small terminal, and a local network port so PuTTY and other programs can use it.
#pragma once
#include <QGroupBox>
#include <QTimer>
#include "links.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTcpServer;
class QTcpSocket;

class SlotCom : public QGroupBox {
    Q_OBJECT
public:
    explicit SlotCom(QWidget *parent = nullptr);
    void setLink(Link *l);
    void onFrame(const Frame &f);                      // SLOT_STATUS, SLOT_COM
    void setOn(bool on);
    bool running() const { return run_; }
    void sendText(const QByteArray &d);                // to the test PC; waits here until the card has room
    QString received() const;
    int netPort() const;                               // 0 = off
    bool setNet(bool on, int port);
private:
    void pump();
    void config();
    void fromPc(const QByteArray &d);
    void show();
    Link *link_ = nullptr;
    QCheckBox *on_, *net_;
    QComboBox *port_, *end_;
    QLineEdit *text_, *tcp_;
    QPlainTextEdit *out_;
    QPushButton *send_, *file_;
    QLabel *state_;
    QTcpServer *srv_ = nullptr;
    QList<QTcpSocket *> clients_;
    QTimer pump_;
    QByteArray q_;
    aop_slot_cfg_t cfg_{};
    int room_ = 0;
    qint64 wait_ = 0;                                  // nothing more before this time, or the card's answer
    bool have_ = false, run_ = false, asked_ = false;
    uint8_t err_ = 0;
};
