#include "protdlg.h"
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>
#include <cstring>

namespace {
const char *kRail3[3] = {"+12 V", "+5 V", "+3.3 V"};
const double kNom3[3] = {12.0, 5.0, 3.3};
// Pin mV per rail volt / amp and the firmware hard limits (fw-sense/src/board.h). Rev A: 4 mOhm, rev 15: 3 mOhm x INA180A2 (50 V/V)
const ProtectionDialog::Scale kRevA = {{1000.0 / 6.0, 1000.0 / 2.0, 1000.0 / 1.2}, {13.2, 5.5, 3.63}, 200.0, {15, 15, 15}, {10, 10, 10}};
const ProtectionDialog::Scale kRev15 = {{1000.0 / 6.0, 1000.0 / 2.0, 1000.0 / 1.47}, {13.2, 5.75, 3.63}, 150.0, {9, 14, 15}, {9, 10, 10}};
const char *kCalRail[6] = {"+12 V", "+5 V", "+3.3 V", "-12 V", "-5 V", "5VSB"};
}

ProtectionDialog::ProtectionDialog(QWidget *parent) : QDialog(parent)
{
    setWindowTitle(tr("Sense board protection"));
    resize(720, 560);
    auto *v = new QVBoxLayout(this);
    auto *tabs = new QTabWidget;
    tabs->addTab(buildThresholds(), tr("Trip thresholds (OVP / OCP)"));
    tabs->addTab(buildCrowbar(), tr("Crowbar"));
    tabs->addTab(buildCalibration(), tr("Calibration"));
    v->addWidget(tabs);
    setHwRev(15);
}

QWidget *ProtectionDialog::buildThresholds()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    thrNote_ = new QLabel;
    thrNote_->setWordWrap(true);
    v->addWidget(thrNote_);
    auto *g = new QGridLayout;
    g->addWidget(new QLabel(tr("<b>Rail</b>")), 0, 0);
    g->addWidget(new QLabel(tr("<b>Over-voltage trip</b>")), 0, 1);
    g->addWidget(new QLabel(tr("<b>Over-current trip</b>")), 0, 2);
    for (int r = 0; r < 3; r++) {
        g->addWidget(new QLabel(kRail3[r]), r + 1, 0);
        ov_[r] = new QDoubleSpinBox;
        ov_[r]->setDecimals(2);
        ov_[r]->setSingleStep(0.05);
        ov_[r]->setSuffix(" V");
        oc_[r] = new QDoubleSpinBox;
        oc_[r]->setDecimals(1);
        oc_[r]->setSuffix(" A");
        g->addWidget(ov_[r], r + 1, 1);
        g->addWidget(oc_[r], r + 1, 2);
    }
    v->addLayout(g);
    thrKeep_ = new QCheckBox(tr("Keep these trip points after a restart"));
    thrKeep_->setObjectName("keepThresholds");
    thrKeep_->setToolTip(tr("Ticked: \"Send to board\" also stores the values on the sense board, and they are used at every start.\n"
                             "Not ticked: the values last until the board restarts, then the defaults come back.\n"
                             "Switch the PC side off before you change this. Crowbar settings are never kept."));
    thrKeep_->setEnabled(false);   // until the board says that it has the option
    v->addWidget(thrKeep_);
    auto *h = new QHBoxLayout;
    auto *rd = new QPushButton(tr("Read from board"));
    auto *wr = new QPushButton(tr("Send to board"));
    wr->setObjectName("primary");
    connect(rd, &QPushButton::clicked, this, [this] {
        aop_thresholds_t t{};
        if (link_) link_->send(AOP_NODE_SENSE, AOP_THRESHOLDS, &t, sizeof t);
    });
    connect(wr, &QPushButton::clicked, this, &ProtectionDialog::sendThresholds);
    h->addWidget(rd);
    h->addWidget(wr);
    h->addStretch(1);
    v->addLayout(h);
    thrState_ = new QLabel(" ");
    thrState_->setWordWrap(true);
    v->addWidget(thrState_);
    v->addStretch(1);
    return w;
}

const ProtectionDialog::Scale &ProtectionDialog::scaleFor(int hwRev) { return hwRev == 1 ? kRevA : kRev15; }

void ProtectionDialog::setHwRev(int rev)
{
    if (rev == rev_) return;
    rev_ = rev;
    s_ = &scaleFor(rev);
    for (int r = 0; r < 3; r++) {
        ov_[r]->setRange(kNom3[r], s_->ovMaxV[r]);
        ov_[r]->setValue(s_->ovMaxV[r]);
        oc_[r]->setRange(0.5, s_->ocMaxA[r]);
        oc_[r]->setValue(s_->ocDefA[r]);
        cb_[r]->setValue(s_->ovMaxV[r] * 1.05);
    }
    thrNote_->setText(tr("Hardware trips (comparators -> FETs off in hardware, no software involved). The sense firmware "
                         "never accepts values above %1 / %2 / %3 V or %4 / %5 / %6 A (+12 / +5 / +3.3 V).%7")
                          .arg(s_->ovMaxV[0]).arg(s_->ovMaxV[1]).arg(s_->ovMaxV[2])
                          .arg(s_->ocMaxA[0]).arg(s_->ocMaxA[1]).arg(s_->ocMaxA[2])
                          .arg(rev == 1 ? QString() : tr(" On an AT supply the +12 V limit is 7 A.")));
}

QString ProtectionDialog::keepText(int state)
{
    if (state < 0) return tr("Keeping them after a restart needs sense firmware 0.5.3 or newer.");
    QString s;
    if (state & AOP_THS_FAILED) s = tr("<b style='color:#FF6060'>The stored trip points were NOT changed.</b> Switch the PC side off and send again. ");
    if (state & AOP_THS_BAD) return s + tr("<b style='color:#FF6060'>The stored trip points were not usable, so the board started with its defaults.</b> Check the values and send them again.");
    if (!(state & AOP_THS_KEEP)) return s + tr("Not kept: the defaults come back at the next restart.");
    return s + (state & AOP_THS_MATCH ? tr("Kept: the board uses them again after a restart.")
                                      : tr("Only until the next restart: the board has other values stored and will go back to those."));
}

void ProtectionDialog::sendThresholds()
{
    if (!link_) { thrState_->setText(tr("Not connected.")); return; }
    aop_thresholds2_t t{};
    for (int r = 0; r < 3; r++) {
        t.comp_mv[r] = uint16_t(ov_[r]->value() * s_->ovPinPerV[r] + 0.5);
        t.comp_mv[3 + r] = uint16_t(oc_[r]->value() * s_->ocPinPerA + 0.5);
    }
    if (thrKeep_->isEnabled()) t.cmd = thrKeep_->isChecked() ? AOP_THC_KEEP : thrStored_ ? AOP_THC_FORGET : AOP_THC_NONE;
    thrState_->setText(tr("Sent - waiting for the board's read-back..."));
    link_->send(AOP_NODE_SENSE, AOP_THRESHOLDS, &t, sizeof t);
}

QWidget *ProtectionDialog::buildCrowbar()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    auto *n = new QLabel(tr("<b>Crowbar = last resort.</b> If a rail is still above its crowbar level 2 ms after the "
                            "over-voltage trip (e.g. a shorted FET), the firmware fires that rail's crowbar thyristor across it "
                            "and the rail's fuse blows. The level must be above the OV trip. Armed rails fire once, "
                            "then disarm. Default: all disarmed."));
    n->setWordWrap(true);
    v->addWidget(n);
    auto *g = new QGridLayout;
    for (int r = 0; r < 3; r++) {
        g->addWidget(new QLabel(kRail3[r]), r, 0);
        cb_[r] = new QDoubleSpinBox;
        cb_[r]->setRange(kNom3[r], kNom3[r] * 1.5);
        cb_[r]->setDecimals(2);
        cb_[r]->setSuffix(" V");
        cbArm_[r] = new QCheckBox(tr("armed"));
        g->addWidget(cb_[r], r, 1);
        g->addWidget(cbArm_[r], r, 2);
    }
    v->addLayout(g);
    auto *h = new QHBoxLayout;
    auto *rd = new QPushButton(tr("Read from board"));
    auto *wr = new QPushButton(tr("Send to board"));
    wr->setObjectName("primary");
    connect(rd, &QPushButton::clicked, this, [this] {
        aop_crowbar_cfg_t c{};
        if (link_) link_->send(AOP_NODE_SENSE, AOP_CROWBAR_CFG, &c, sizeof c);
    });
    connect(wr, &QPushButton::clicked, this, &ProtectionDialog::sendCrowbar);
    h->addWidget(rd);
    h->addWidget(wr);
    h->addStretch(1);
    v->addLayout(h);
    cbState_ = new QLabel(" ");
    cbState_->setWordWrap(true);
    v->addWidget(cbState_);
    v->addStretch(1);
    return w;
}

void ProtectionDialog::sendCrowbar()
{
    if (!link_) { cbState_->setText(tr("Not connected.")); return; }
    aop_crowbar_cfg_t c{};
    QStringList armed;
    for (int r = 0; r < 3; r++) {
        c.level_mv[r] = uint16_t(cb_[r]->value() * 1000.0 + 0.5);
        if (cbArm_[r]->isChecked()) { c.enable_mask |= uint8_t(1 << r); armed << QString("%1 at %2 V").arg(kRail3[r]).arg(cb_[r]->value(), 0, 'f', 2); }
        if (cbArm_[r]->isChecked() && cb_[r]->value() <= ov_[r]->value()) {
            QMessageBox::warning(this, tr("Crowbar"), tr("%1: the crowbar level must be above the OV trip (%2 V).")
                                                          .arg(kRail3[r]).arg(ov_[r]->value(), 0, 'f', 2));
            return;
        }
    }
    if (!armed.isEmpty() && QMessageBox::question(this, tr("Arm crowbar"),
            tr("Arm the crowbar on: %1?\n\nIf it fires, that rail's fuse blows.").arg(armed.join(", "))) != QMessageBox::Yes)
        return;
    c.flags = 1;
    cbState_->setText(tr("Sent - waiting for the board's read-back..."));
    link_->send(AOP_NODE_SENSE, AOP_CROWBAR_CFG, &c, sizeof c);
}

QWidget *ProtectionDialog::buildCalibration()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    auto *n = new QLabel(tr("<b style='color:#FF6060'>Do not change these unless you have an accurate meter.</b> "
                            "value = reading x gain + offset, per channel; stored on the sense board."));
    n->setWordWrap(true);
    v->addWidget(n);
    cal_ = new QTableWidget(AOP_CAL_CHANNELS, 3);
    cal_->setHorizontalHeaderLabels({tr("Channel"), tr("Gain"), tr("Offset (mV / mA)")});
    cal_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    cal_->verticalHeader()->hide();
    for (int i = 0; i < AOP_CAL_CHANNELS; i++) {
        const char *kind[3] = {"PC side V", "PSU side V", "current"};
        auto *it = new QTableWidgetItem(QString("%1 %2").arg(kCalRail[i % 6], kind[i / 6]));
        it->setFlags(it->flags() & ~Qt::ItemIsEditable);
        cal_->setItem(i, 0, it);
        auto *g = new QDoubleSpinBox;
        g->setRange(0.8, 1.2);
        g->setDecimals(5);
        g->setSingleStep(0.0005);
        g->setValue(1.0);
        auto *o = new QDoubleSpinBox;
        o->setRange(-2000, 2000);
        o->setDecimals(0);
        cal_->setCellWidget(i, 1, g);
        cal_->setCellWidget(i, 2, o);
    }
    v->addWidget(cal_, 1);
    auto *h = new QHBoxLayout;
    auto *rd = new QPushButton(tr("Read"));
    auto *ap = new QPushButton(tr("Apply"));
    auto *sv = new QPushButton(tr("Apply + save to board"));
    auto *df = new QPushButton(tr("Restore defaults"));
    connect(rd, &QPushButton::clicked, this, [this] { sendCal(0); });
    connect(ap, &QPushButton::clicked, this, [this] { sendCal(1); });
    connect(sv, &QPushButton::clicked, this, [this] {
        if (QMessageBox::question(this, tr("Save calibration"), tr("Write this calibration into the sense board's flash?"))
            == QMessageBox::Yes) sendCal(1 | 2);
    });
    connect(df, &QPushButton::clicked, this, [this] {
        if (QMessageBox::question(this, tr("Calibration"), tr("Restore gain 1 / offset 0 on every channel (and save)?"))
            == QMessageBox::Yes) sendCal(4 | 2);
    });
    for (auto *b : {rd, ap, sv, df}) h->addWidget(b);
    v->addLayout(h);
    calState_ = new QLabel(" ");
    v->addWidget(calState_);
    return w;
}

void ProtectionDialog::sendCal(uint8_t flags)
{
    if (!link_) { calState_->setText(tr("Not connected.")); return; }
    aop_calibration_t c{};
    for (int i = 0; i < AOP_CAL_CHANNELS; i++) {
        c.gain_ppm[i] = int32_t(static_cast<QDoubleSpinBox *>(cal_->cellWidget(i, 1))->value() * 1e6 + 0.5);
        c.offset[i] = int16_t(static_cast<QDoubleSpinBox *>(cal_->cellWidget(i, 2))->value());
    }
    c.flags = flags;
    link_->send(AOP_NODE_SENSE, AOP_CALIBRATION, &c, sizeof c);
}

void ProtectionDialog::readAll()
{
    if (!link_) return;
    aop_thresholds_t t{};
    link_->send(AOP_NODE_SENSE, AOP_THRESHOLDS, &t, sizeof t);
    aop_crowbar_cfg_t c{};
    link_->send(AOP_NODE_SENSE, AOP_CROWBAR_CFG, &c, sizeof c);
    sendCal(0);
}

void ProtectionDialog::onFrame(const Frame &f)
{
    if (f.hdr.src != AOP_NODE_SENSE) return;
    if (f.hdr.type == AOP_THRESHOLDS && f.payload.size() >= int(sizeof(aop_thresholds_t))) {
        aop_thresholds_t t;
        std::memcpy(&t, f.payload.constData(), sizeof t);
        QStringList s;
        for (int r = 0; r < 3; r++) {
            const double ov = t.comp_mv[r] / s_->ovPinPerV[r], oc = t.comp_mv[3 + r] / s_->ocPinPerA;
            ov_[r]->setValue(ov);
            oc_[r]->setValue(oc);
            s << QString("%1: OV %2 V, OC %3 A").arg(kRail3[r]).arg(ov, 0, 'f', 2).arg(oc, 0, 'f', 1);
        }
        int state = -1;
        if (f.payload.size() >= int(sizeof(aop_thresholds2_t))) {
            aop_thresholds2_t t2;
            std::memcpy(&t2, f.payload.constData(), sizeof t2);
            if (t2.state & AOP_THS_VALID) state = t2.state;
        }
        thrStored_ = state >= 0 && (state & (AOP_THS_KEEP | AOP_THS_BAD));
        thrKeep_->setEnabled(state >= 0);
        thrKeep_->setChecked(state >= 0 && (state & (AOP_THS_KEEP | AOP_THS_BAD)));
        thrState_->setText(tr("Board now: %1").arg(s.join("   ")) + "<br>" + keepText(state));
    } else if (f.hdr.type == AOP_CROWBAR_CFG && f.payload.size() >= int(sizeof(aop_crowbar_cfg_t))) {
        aop_crowbar_cfg_t c;
        std::memcpy(&c, f.payload.constData(), sizeof c);
        QStringList s;
        for (int r = 0; r < 3; r++) {
            if (c.level_mv[r]) cb_[r]->setValue(c.level_mv[r] / 1000.0);
            cbArm_[r]->setChecked(c.enable_mask & (1 << r));
            s << QString("%1 %2").arg(kRail3[r], c.enable_mask & (1 << r) ? tr("ARMED at %1 V").arg(c.level_mv[r] / 1000.0, 0, 'f', 2) : tr("off"));
        }
        cbState_->setText(tr("Board now: %1").arg(s.join("   ")));
    } else if (f.hdr.type == AOP_CALIBRATION && f.payload.size() >= int(sizeof(aop_calibration_t))) {
        aop_calibration_t c;
        std::memcpy(&c, f.payload.constData(), sizeof c);
        for (int i = 0; i < AOP_CAL_CHANNELS; i++) {
            static_cast<QDoubleSpinBox *>(cal_->cellWidget(i, 1))->setValue(c.gain_ppm[i] / 1e6);
            static_cast<QDoubleSpinBox *>(cal_->cellWidget(i, 2))->setValue(c.offset[i]);
        }
        calState_->setText(c.saved ? tr("Board calibration: saved in flash") : tr("Board calibration: NOT saved (lost at power-off)"));
    }
}
