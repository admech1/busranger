// Serial monitor (REQUESTS R57): text the PC under test writes to COM1-4 (transmit register, DLAB 0) or to the debug
// port E9, captured passively by the ISA card. Text / hex view, timestamps, per-port filter, save, and a "watch for
// text" alert (the hook for the automated test loop R56).
#pragma once
#include <QWidget>
#include <QString>
#include "links.h"

class QCheckBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QComboBox;

class SerialPanel : public QWidget {
    Q_OBJECT
public:
    explicit SerialPanel(QWidget *parent = nullptr);
    void onFrame(const Frame &f, double tSense);   // tSense = the chunk's time on the shared timeline (s)
    void clearAll();

signals:
    void matched(const QString &port, const QString &text);   // "watch for" text seen

private:
    void flushLine(int port, bool partial);
    void appendOut(const QString &s);
    QCheckBox *show_[AOP_SER_PORTS] = {};
    QCheckBox *stamps_ = nullptr, *alert_ = nullptr;
    QComboBox *view_ = nullptr;
    QLineEdit *watch_ = nullptr;
    QPlainTextEdit *out_ = nullptr;
    QLabel *counts_ = nullptr;
    QString line_[AOP_SER_PORTS];
    QString tail_[AOP_SER_PORTS];     // recent text per port for the watch match
    double lineT_[AOP_SER_PORTS] = {};
    quint64 count_[AOP_SER_PORTS] = {};
    QString all_;                     // everything shown, for Save
};
