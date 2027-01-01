// Logic analyser window (REQUESTS R4, R5): pin picker with presets, live link-budget calculator,
// selectable resolution, stream / triggered capture, waveform view, VCD export.
#pragma once
#include <QHash>
#include <QWidget>
#include <QTimer>
#include <functional>
#include "capture.h"
#include "links.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QTreeWidget;
class QTreeWidgetItem;
class LogicView;
class Lamp;
class QPushButton;

class LogicAnalyzer : public QWidget {
    Q_OBJECT
public:
    explicit LogicAnalyzer(QWidget *parent = nullptr);
    void setLink(Link *link);
    void setDeviceInfo(int usbSpeed, quint32 bufferBytes, bool psram, bool x16);
    void onFrame(const Frame &f);
    void setMirror(LogicView *v) { mirror_ = v; rebuildLanes(); }   // e.g. lanes under the rail graphs

    void onTrig(const aop_trig_status_t &s);                 // levels of the trigger headers, once a second
    void run();
    void stop();
    bool running() const { return engine_.running(); }       // capture over the fast connection
    void select(const QStringList &pins, const QString &trigger, int edge, int mode, int windowUs);
    const LogicView *view() const { return view_; }
    int source_ = -1;                                        // CapEngine::Source of the fast connection, -1 = the card does not have it
    std::function<void()> before;                            // the fast capture panel gives the connection free
signals:
    void triggerPanelWanted();
protected:
    void hideEvent(QHideEvent *e) override;

private:
    void runFast(const aop_capture_cfg_t &c, const QVector<int> &pins);
    void pollFast();
    void edge(int pin, qint64 t, int level, bool first);
    CapStore store_{16, size_t(1) << 20};
    CapEngine engine_{store_};
    QTimer poll_;
    aop_stream_status_t st_{};
    aop_capture_cfg_t cfg_{};
    uint64_t next_ = 0, hitAt_ = 0;                          // next line state to look at, time of the trigger in 10 ns
    CapState last_{};
    bool haveLast_ = false, hit_ = false;
    Lamp *pin_[3];
    QLabel *clock_;
    QVector<int> selectedPins() const;
    void applyPreset(int idx);
    void updateInfo();
    void rebuildLanes();
    void exportVcd();
    quint32 resolutionNs() const;
    void decodeEdge(int pin, int level, qint64 t);

    // decoded I/O cycles (needs SA0-9, SD0-7, IOR/IOW, AEN selected)
    QHash<int, int> lvl_;
    qint64 ioT0_ = -1;
    QList<class QTreeWidgetItem *> ioPending_;
    int ioRows_ = 0;

    Link *link_ = nullptr;
    int usbSpeed_ = 1;
    quint32 buffer_ = 400 * 1024;
    bool psram_ = false, x16_ = false;
    qint64 lost_ = 0, edges_ = 0;
    int capState_ = 0;   // last CAPTURE_STATUS (3 = triggered, collecting -> live progress line)
    bool updating_ = false;

    QTreeWidget *tree_;
    QComboBox *preset_, *mode_, *res_, *trigPin_, *trigEdge_, *window_;
    QSpinBox *pre_;
    QCheckBox *addrOn_;
    QLineEdit *addrVal_, *addrMask_;
    QTreeWidget *ioList_;
    QCheckBox *follow_, *groupBus_;
    QLabel *info_, *status_;
    LogicView *view_;
    LogicView *mirror_ = nullptr;
};
