// Logic analyser window (REQUESTS R4, R5): pin picker with presets, live link-budget calculator,
// selectable resolution, stream / triggered capture, waveform view, VCD export.
#pragma once
#include <QHash>
#include <QWidget>
#include "links.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QTreeWidget;
class QTreeWidgetItem;
class LogicView;

class LogicAnalyzer : public QWidget {
    Q_OBJECT
public:
    explicit LogicAnalyzer(QWidget *parent = nullptr);
    void setLink(Link *link);
    void setDeviceInfo(int usbSpeed, quint32 bufferBytes, bool psram, bool x16);
    void onFrame(const Frame &f);
    void setMirror(LogicView *v) { mirror_ = v; rebuildLanes(); }   // e.g. lanes under the rail graphs

private:
    QVector<int> selectedPins() const;
    void applyPreset(int idx);
    void updateInfo();
    void rebuildLanes();
    void run();
    void stop();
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
