// "Find bus faults": one button that watches the slot, restarts the test PC and says which bus line is held low or high, which two are joined,
// and what else the card can tell about a dead motherboard. Listens only. The rules are in busscan.cpp.
#pragma once
#include <QTimer>
#include <QWidget>
#include <functional>
#include "bussim.h"
#include "busscan.h"
#include "links.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class SlotView;

class FaultPanel : public QWidget {
    Q_OBJECT
public:
    explicit FaultPanel(QWidget *parent = nullptr);
    void setLink(Link *l);
    void onFrame(const Frame &f);
    void start();
    void stop(const QString &why = {});
    bool running() const { return phase_ != Idle; }
    const std::vector<BusScan::Finding> &findings() const { return found_; }
    bool judged() const { return judged_; }
    QString report() const;
    void setSlot(int s);
    void setRestart(bool on);
    static QString lineName(int line);                       // "SD3 (contact A6)"
    // the simulated card
    static const QVector<QPair<QString, BusFault>> &simFaults();
    void setSimFault(int i) { sim_ = i; }
    std::function<void()> before, restartPc;
protected:
    void hideEvent(QHideEvent *e) override;
private:
    enum Phase { Idle, Wait, Look, Boot, Last };
    void tick();
    void go(Phase p);
    void configure(bool all);
    void finish();
    void refresh();
    QString title(const BusScan::Finding &f) const;
    QString detail(const BusScan::Finding &f) const;
    int source() const;                                      // CapEngine::Source, -1 = no fast connection
    Link *link_ = nullptr;
    aop_stream_status_t st_{};
    CapStore store_{size_t(1) << 20, size_t(1) << 20};
    CapEngine engine_{store_};
    BusScan scan_;
    uint64_t cyc_ = 0, sta_ = 0;
    QTimer clock_;
    Phase phase_ = Idle;
    qint64 since_ = 0;
    int slot5_ = -1, sim_ = 0;                               // slot +5 V in mV, -1 = not known
    bool restart_ = false, judged_ = false;
    std::shared_ptr<BusSim> pc_;
    std::shared_ptr<std::atomic<int>> cmd_;                  // for the simulated PC in the stream's thread: 1 slow lines, 2 all lines, +4 restart
    std::vector<BusScan::Finding> found_;
    QString why_;
    QPushButton *run_, *copy_;
    QComboBox *slot_;
    QCheckBox *again_;
    QLabel *head_, *list_, *more_;
    SlotView *view_;
};
