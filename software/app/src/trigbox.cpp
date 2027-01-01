#include "trigbox.h"
#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

TrigBox::TrigBox(QWidget *parent) : QGroupBox(tr("Trigger pins, probe and clock"), parent)
{
    auto *v = new QVBoxLayout(this);
    auto *r = new QHBoxLayout;
    out_ = new QCheckBox(tr("Trigger out on"));
    out_->setToolTip(tr("Switches the trigger output on. Always off after connecting."));
    r->addWidget(out_);
    r->addSpacing(12);
    r->addWidget(new QLabel(tr("pulse at")));
    any_ = new QCheckBox(tr("every POST code"));
    val_ = new QCheckBox(tr("POST code"));
    code_ = new QLineEdit("00");
    code_->setMaximumWidth(40);
    code_->setValidator(new QRegularExpressionValidator(QRegularExpression("[0-9A-Fa-f]{1,2}"), this));
    r->addWidget(any_);
    r->addWidget(val_);
    r->addWidget(code_);
    for (int k = 0; k < AOP_IOW_MATCHERS; k++) {
        io_[k] = new QCheckBox(tr("Watch %1").arg(k + 1));
        io_[k]->setToolTip(tr("An I/O cycle that matches this watch above"));
        r->addWidget(io_[k]);
    }
    in_ = new QCheckBox(tr("Trigger in"));
    r->addWidget(in_);
    auto *later = new QCheckBox(tr("IRQ or DMA (not yet)"));
    later->setToolTip(tr("The card's design can't pulse on an interrupt or a DMA cycle yet. The logic analyser can trigger on them."));
    later->setEnabled(false);
    r->addWidget(later);
    r->addSpacing(12);
    len_ = new QSpinBox;
    len_->setRange(1, 65535);
    len_->setValue(10);
    len_->setSuffix(tr(" µs"));
    r->addWidget(len_);
    inv_ = new QCheckBox(tr("active low"));
    r->addWidget(inv_);
    fire_ = new QPushButton(tr("Test pulse"));
    r->addWidget(fire_);
    r->addStretch();
    v->addLayout(r);
    live_ = new QLabel(tr("Not connected"));
    where_ = new QLabel;
    where_->setWordWrap(true);
    where_->hide();
    v->addWidget(live_);
    v->addWidget(where_);
    for (auto *c : {out_, any_, val_, io_[0], io_[1], io_[2], io_[3], in_, inv_}) connect(c, &QCheckBox::toggled, this, [this] { send(); });
    connect(code_, &QLineEdit::editingFinished, this, [this] { send(); });
    connect(len_, &QSpinBox::editingFinished, this, [this] { send(); });
    connect(fire_, &QPushButton::clicked, this, [this] { send(true); });
    quiet_.setSingleShot(true);
    connect(&quiet_, &QTimer::timeout, this, [this] { live_->setText(tr("No answer: needs ISA card firmware 0.1.27 or later")); });
}

void TrigBox::setLink(Link *l)
{
    link_ = l;
    const QSignalBlocker b(out_);
    out_->setChecked(false);
    quiet_.stop();
    live_->setText(l ? tr("Waiting for the card...") : tr("Not connected"));
    if (l) send();
}

void TrigBox::setCard(uint8_t hwRev)
{
    where_->setVisible(hwRev == 217);
    if (hwRev == 217)
        where_->setText(tr("<span style='color:#FFC94D'><b>Rev 2.17: 3.3 V ONLY</b></span>, straight into the FPGA: 5 V damages it. 16-bit header J_X16: "
                           "pin 1 = clock in, 2 = trigger in, 3 = probe, 4 = trigger out, 37-40 = GND."));
}

void TrigBox::send(bool fire)
{
    if (!link_) return;
    aop_trig_cfg_t c{};
    c.sources = uint8_t((any_->isChecked() ? AOP_TRS_POST_ANY : 0) | (val_->isChecked() ? AOP_TRS_POST_VALUE : 0) | (in_->isChecked() ? AOP_TRS_TRIG_IN : 0) |
                        (inv_->isChecked() ? AOP_TRS_INVERT : 0));
    for (int k = 0; k < AOP_IOW_MATCHERS; k++) if (io_[k]->isChecked()) c.sources |= uint8_t(AOP_TRS_IO(k));
    c.post_value = uint8_t(code_->text().toUInt(nullptr, 16));
    c.len_us = uint16_t(len_->value());
    c.flags = uint8_t(AOP_TRF_REPORT | (out_->isChecked() ? AOP_TRF_OUTPUT : 0) | (fire && out_->isChecked() ? AOP_TRF_FIRE : 0));
    link_->send(AOP_NODE_ISA, AOP_TRIG_CFG, &c, sizeof c);
    if (!quiet_.isActive()) quiet_.start(5000);
}

void TrigBox::onStatus(const aop_trig_status_t &s)
{
    quiet_.stop();
    fire_->setEnabled(s.supported && (s.cfg.flags & AOP_TRF_OUTPUT));
    if (!s.supported) {
        live_->setText(tr("Not available: this card has no such pins, the PC is off, or the FPGA design is too old (Rev 2.17 needs monitor v11)"));
        return;
    }
    if (!(s.levels & AOP_TRL_CLOCK)) { live_->setText(tr("Measuring...")); return; }
    const auto lv = [this, &s](uint8_t bit) { return s.levels & bit ? tr("HIGH") : tr("low"); };
    live_->setText(tr("Trigger in <b>%1</b> · probe <b>%2%3</b> · trigger out %4 · clock in <b>%5</b>")
                       .arg(lv(AOP_TRL_TRIG_IN), lv(AOP_TRL_PROBE), s.levels & AOP_TRL_PULSING ? tr(", pulsing") : QString(), lv(AOP_TRL_TRIG_OUT),
                            s.clk_hz ? (s.clk_hz < 1000000 ? tr("%1 kHz").arg(s.clk_hz / 1e3, 0, 'f', 3) : tr("%1 MHz").arg(s.clk_hz / 1e6, 0, 'f', 5)) : tr("none")));
}
