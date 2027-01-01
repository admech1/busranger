// Records the lines of the floppy cable over time: one line and edge starts it, all lines are shown like in the logic analyser.
#pragma once
#include <QTimer>
#include <QWidget>
#include "links.h"
#include "logicview.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;

class FloppyRec : public QWidget {
    Q_OBJECT
public:
    explicit FloppyRec(QWidget *parent = nullptr);
    void setLink(Link *l);
    void setReady(bool ready, bool shugart, int tracks);                    // the card has the cable: recording is possible
    void onFrame(const Frame &f);
    void choose(int line, int edge, int track, int windowMs, bool data, bool bus = false);   // edge as in aop_trigger_edge, track -1 = any
    void arm();
    void stop();
    void now();                                                             // trigger by hand
    bool done() const { return ready_ && state_ == AOP_FRS_DONE && loaded_; }
    const LogicView *view() const { return view_; }
    qint64 trigger() const { return trigNs_; }                              // on the time axis of view()
    int pulses() const { return pulses_; }
    QString text() const;
    bool load(const QByteArray &file);                                      // status and recording, as in a .frec file
signals:
    void busWanted();                                                       // the logic analyser starts with the card's trigger out
private:
    void send(uint8_t op);
    void ask();
    void lanes();
    void order(uint32_t moving);
    QVector<LogicView::Lane> lanes_;
    void refresh();
    void show(const aop_floppy_rec_status_t &s);
    void save();
    Link *link_ = nullptr;
    bool ready_ = false, shugart_ = false, loaded_ = false, busy_ = false;
    aop_floppy_rec_status_t s_{};
    uint8_t state_ = AOP_FRS_NONE;
    QByteArray data_;
    QTimer again_;
    int tries_ = 0, pulses_ = 0;
    qint64 trigNs_ = 0;
    QString problem_, result_, bus_;
    QComboBox *line_, *edge_, *window_;
    QSpinBox *track_, *pre_;
    QCheckBox *pulsesOn_, *busOn_;
    QPushButton *run_, *now_, *fit_, *save_, *open_;
    QLabel *info_;
    LogicView *view_;
};
