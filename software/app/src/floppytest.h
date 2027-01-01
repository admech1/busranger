// One button that tests a real floppy drive through its cable: index, speed, track 0, stepping across the disk and back, write protect, and
// a health evaluation made of nothing but these. It only selects, turns and steps: the write gate is never touched.
#pragma once
#include <QStringList>
#include <QTimer>
#include <QWidget>
#include "atxovp_proto.h"

class FloppyLines;
class QComboBox;
class QLabel;
class QPushButton;

class FloppyTest : public QWidget {
    Q_OBJECT
public:
    enum Row { Index, Speed, Track0, Steps, Protect, ROWS };
    enum Result { Empty, Running, Pass, Worn /* inside the limits, but not by much */, Fail, Unknown /* can't be judged */ };
    enum Disk { NotKnown, Writable, Protected };
    enum Health { NoHealth, Good, WornOut, Faulty, Incomplete };
    explicit FloppyTest(FloppyLines *lines, QWidget *parent = nullptr);
    void setDisk(int d);
    void setDrive(int n);                                           // 0 = A
    void start();
    void stop(const QString &why = {});
    bool running() const { return phase_ != Idle; }
    Result result(Row r) const { return res_[r]; }
    QString text(Row r) const { return txt_[r]; }
    Health health() const { return health_; }
    QString healthText() const { return why_; }
    QString report() const;
    void refresh();
private:
    enum Phase { Idle, Take, Spin, Measure, Density, Home, In, Out, Last, More, CountIn, CountOut };
    void tick();
    void news();
    void go(Phase p);
    void put(Row r, Result x, const QString &t);
    void advise(const QString &t) { if (!advice_.contains(t)) advice_ << t; }
    void judgeSpeed();
    void move(int n);
    bool moved() const;                                             // all steps of move() done, and the lines have settled
    void tracksDone();
    void finish();
    bool at0() const;
    FloppyLines *l_;
    QTimer clock_;
    Phase phase_ = Idle;
    qint64 since_ = 0, still_ = 0;
    int tracks_ = 80, rpm_ = 300, stepMs_ = 3, round_ = 0, count_ = 0, want_ = 0, lost_ = 0, reached_ = -1, samples_ = 0, gaps_ = 0;
    int lo_ = 0, hi_ = 0;
    double sum_ = 0, slow_ = 0;
    uint32_t from_ = 0, stepsSeen_ = 0;
    uint16_t sel_ = 0, motor_ = 0, back_ = 0, inputs_ = 0;
    bool shugart_ = false, took_ = false, hunt_ = false, dens_ = false, early_ = false;
    Result res_[ROWS] = {};
    QString txt_[ROWS], why_;
    QStringList advice_;
    Health health_ = NoHealth;
    QPushButton *run_, *copy_;
    QComboBox *drive_, *disk_;
    QWidget *table_;
    QLabel *mark_[ROWS], *val_[ROWS], *head_, *more_;
};
