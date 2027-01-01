// Fast capture window: bus cycles and line changes of a rev 15 card over USB 2.0 or gigabit Ethernet, live or from a file.
#pragma once
#include <QAbstractTableModel>
#include <QTimer>
#include <QWidget>
#include <functional>
#include "capture.h"
#include "links.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTableView;
class LogicView;

class CycleModel : public QAbstractTableModel {
    Q_OBJECT
public:
    CycleModel(CapStore &s, QObject *parent) : QAbstractTableModel(parent), s_(s) {}
    int rowCount(const QModelIndex &p = {}) const override { return p.isValid() ? 0 : rows_; }
    int columnCount(const QModelIndex &p = {}) const override { return p.isValid() ? 0 : 7; }
    QVariant data(const QModelIndex &i, int role) const override;
    QVariant headerData(int s, Qt::Orientation o, int role) const override;
    void sync();                                             // take over what the store shows now
    bool cycle(int row, CapCycle &c, CapCycle *before = nullptr) const;
    int rowOf(uint64_t number) const;                        // -1 = not in the list
private:
    CapStore &s_;
    int rows_ = 0;
    uint64_t gone_ = 0;                                      // CapStore::gone at sync()
};

class CapturePanel : public QWidget {
    Q_OBJECT
public:
    explicit CapturePanel(QWidget *parent = nullptr);
    void setLink(Link *l);
    void onFrame(const Frame &f);
    void start();
    std::function<void()> before;                            // the logic analyser gives the connection free
    void stop();
    void openFile(const QString &fn);
    CapStore &store() { return store_; }
    int listed() const { return model_->rowCount(); }
    bool running() const { return engine_.running(); }
protected:
    void hideEvent(QHideEvent *e) override;
private:
    void configure();
    void begin(const CapEngine::Setup &s);
    void tick();
    void showLines(uint64_t t);
    void applyFilter();
    bool filter(CapFilter &f) const;
    void save(bool vcd);

    CapStore store_;
    CapEngine engine_{store_};
    CycleModel *model_;
    Link *link_ = nullptr;
    aop_stream_status_t st_{};
    bool haveSt_ = false, was_ = false;
    int ticks_ = 0;
    quint64 lastBytes_ = 0;
    qint64 lastMs_ = 0;
    double rate_ = 0;
    QTimer timer_;
    QComboBox *source_, *span_;
    QCheckBox *cycles_, *lines_, *audio_, *kind_[4], *show_[4], *follow_, *stopTrig_ = nullptr, *stopOn_, *record_;
    QLineEdit *from_, *to_, *data_, *stopAddr_, *stopData_;
    QSpinBox *after_;
    QPushButton *run_;
    QTableView *table_;
    LogicView *view_;
    QLabel *card_, *status_, *linesNote_;
};
