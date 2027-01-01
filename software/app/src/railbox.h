// Rail box (REQUESTS R28): PSU side, PC side, current, alarm lamps. Averaged readable update rate,
// colour bands vs ATX tolerance, latching alarms until acknowledged.
#pragma once
#include <QWidget>
#include <QTimer>
#include "atxovp_proto.h"

class QLabel;

class RailBox : public QWidget {
    Q_OBJECT
public:
    enum Lamp { OV = 0, UV, OC, FUSE, NOPSU, LAMP_COUNT };
    // Colour bands / alarm limits (user adjustable, saved in QSettings).
    // Voltage: green within +/-greenPct, amber up to +/-amberPct, red (and OV/UV alarm) beyond.
    // Current: amber from ocAmberPct % of ocA, red (and OC alarm) at ocA.
    struct Limits {
        double greenPct[AOP_RAIL_COUNT], amberPct[AOP_RAIL_COUNT], ocA[AOP_RAIL_COUNT];
        double ocAmberPct;
    };
    static Limits defaults();
    void setLimits(const Limits &l) { lim_ = l; }
    const Limits &limits() const { return lim_; }
    explicit RailBox(QWidget *parent = nullptr);
    void setRate(int hz);
    void addSample(const aop_rail_samples_t &s);
    // Decision 48: no sense board - the PC side of +12 / +5 / -12 / -5 comes from the ISA card's slot ADC.
    // PSU side, currents, +3.3 V and 5VSB are not measured then (shown as "-" / "n/a").
    void addSlotSample(const aop_slot_rails_t &s);
    void setIsaSource(bool on);
    bool isaSource() const { return isa_; }
    void setPower(int state, uint16_t flags);
    void latchTrip(int rail, Lamp lamp);       // rail < 0 = all rails
    void acknowledge();
    bool hasUnacked() const;
    QString summary() const;                       // the voltages table as tab-separated text (diagnostic bundle)
    static const char *railName(int r);
    static QColor railColor(int r);

signals:
    void alarm(const QString &text);

private:
    void refresh();
    void setLamp(int r, int l, bool active);
    bool railOn(int r) const;

    struct Row {
        QLabel *name, *psu, *pc, *amps, *lamp[LAMP_COUNT];
        double sumPsu = 0, sumPc = 0, sumA = 0;
        int    n = 0;
        uint8_t active = 0, latched = 0;       // bit per Lamp
        qint64 onSinceMs = -1;
    };
    Row rows_[AOP_RAIL_COUNT];
    QLabel *head_[5] = {};
    bool isa_ = false, slotOn_ = false;
    uint8_t openMask_ = 0;                     // bit per rail: negative rail open (not supplied)
    QTimer timer_, blink_;
    bool blinkOn_ = false;
    Limits lim_ = defaults();
    int state_ = AOP_PS_IDLE;
    uint16_t flags_ = 0;
};
