// Trigger out / in, 5 V probe and clock in of the ISA card (fw-isa 0.1.27, AOP_TRIG_CFG): settings row and live values.
#pragma once
#include <QGroupBox>
#include <QTimer>
#include "links.h"

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;

class TrigBox : public QGroupBox {
    Q_OBJECT
public:
    explicit TrigBox(QWidget *parent = nullptr);
    void setLink(Link *l);                    // asks for the live values; the output is always off after connecting
    void setCard(uint8_t hwRev);              // from DEVICE_INFO: Rev 2.17 uses its 16-bit header
    void onStatus(const aop_trig_status_t &s);

private:
    void send(bool fire = false);
    Link *link_ = nullptr;
    QCheckBox *out_, *any_, *val_, *io_[AOP_IOW_MATCHERS], *in_, *inv_;
    QLineEdit *code_;
    QSpinBox *len_;
    QPushButton *fire_;
    QLabel *live_, *where_;
    QTimer quiet_;
};
