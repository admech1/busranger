// Sense board protection settings: R45 trip thresholds (OVP / OCP) in volts / amps, R46 crowbar trip points,
// R49 per-channel calibration. Values go to the sense firmware, which clamps them to its hard limits.
#pragma once
#include <QDialog>
#include "links.h"

class QDoubleSpinBox;
class QCheckBox;
class QLabel;
class QTableWidget;

class ProtectionDialog : public QDialog {
    Q_OBJECT
public:
    explicit ProtectionDialog(QWidget *parent = nullptr);
    void setLink(Link *l) { link_ = l; }
    void onFrame(const Frame &f);
    void setHwRev(int rev);   // sense board revision (1 = Rev A, 15): divider and shunt values, limits
    struct Scale { double ovPinPerV[3], ovMaxV[3], ocPinPerA, ocMaxA[3], ocDefA[3]; };
    static const Scale &scaleFor(int hwRev);
    void readAll();
    void showTemperatures();                                // opens on the over-temperature tab
    static QString limitText(const aop_temp_limits_t &l);   // the board's answer about the temperature limits
    static QString keepText(int state);   // the board's answer about the stored trip points; -1 = firmware without the option

private:
    QWidget *buildThresholds();
    QWidget *buildCrowbar();
    QWidget *buildCalibration();
    void sendThresholds();
    void sendCrowbar();
    QWidget *buildTemperature();
    void sendLimits();
    class QTabWidget *tabs_ = nullptr;
    int tempTab_ = -1, hottest_[2] = {AOP_TEMP_NONE, AOP_TEMP_NONE};   // highest reading now, 0.1 C: board, DS18B20
    QDoubleSpinBox *tBoard_ = nullptr, *tProbe_ = nullptr;
    QCheckBox *tProbeOn_ = nullptr, *tLostOff_ = nullptr;
    bool lostNow_ = false, lostKnown_ = false;   // a sensor does not answer now; the firmware has the option
    class QPushButton *tSend_ = nullptr;
    QLabel *tState_ = nullptr;
    void sendCal(uint8_t flags);
    Link *link_ = nullptr;
    int rev_ = -1;
    const Scale *s_ = nullptr;
    QDoubleSpinBox *ov_[3] = {}, *oc_[3] = {}, *cb_[3] = {};
    QCheckBox *cbArm_[3] = {}, *thrKeep_ = nullptr;
    bool thrStored_ = false;   // the board has a stored set (good or damaged)
    QLabel *thrNote_ = nullptr, *thrState_ = nullptr, *cbState_ = nullptr, *calState_ = nullptr;
    QTableWidget *cal_ = nullptr;
};
