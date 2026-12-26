// Ripple measurement (REQUESTS R53): burst capture of one rail on the sense board, p-p / AC RMS / frequency against
// the ATX ripple limits, and a scope-style trace. Also the pulsed PSU load test of board rev 15.
#pragma once
#include <QWidget>
#include <QVector>
#include "links.h"

class QComboBox;
class QSpinBox;
class QDoubleSpinBox;
class QPushButton;
class QLabel;
class StripChart;

class RipplePanel : public QWidget {
    Q_OBJECT
public:
    explicit RipplePanel(QWidget *parent = nullptr);
    void setLink(Link *l) { link_ = l; }
    void onFrame(const Frame &f);
    void startLoadTest();   // without the question (test hook)
    QString resultText() const;

private:
    void run();
    void runLoadTest();
    void onLoadResult(const Frame &f);
    QString loadText_;
    QPushButton *load_ = nullptr;
    void draw();
    Link *link_ = nullptr;
    QComboBox *rail_ = nullptr, *side_ = nullptr;
    QSpinBox *samples_ = nullptr;
    QDoubleSpinBox *period_ = nullptr;
    QLabel *result_ = nullptr;
    StripChart *chart_ = nullptr;
    aop_ripple_result_t res_{};
    QVector<int16_t> data_;
};
