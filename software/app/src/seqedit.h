// Programmed rail sequences (REQUESTS R2): editor + storage. The sense firmware validates and runs them.
#pragma once
#include <QDialog>
#include <QVector>
#include "atxovp_proto.h"

struct RailSequence {
    QString name;
    QVector<aop_seq_step_t> steps;
    bool nonStandard() const;          // some step leaves rails on without +5 V
    QString describe() const;          // one line per step, for the confirm dialog
    static QVector<RailSequence> load();   // user list (QSettings), built-in presets if empty
    static void save(const QVector<RailSequence> &list);
    static QString opName(int op);
    static QString maskText(uint8_t m);
};

class QTableWidget;
class QLineEdit;

class SequenceEditor : public QDialog {
    Q_OBJECT
public:
    SequenceEditor(const RailSequence &seq, QWidget *parent = nullptr);
    RailSequence result() const;
private:
    void addRow(const aop_seq_step_t &s);
    QTableWidget *t_ = nullptr;
    QLineEdit *name_ = nullptr;
};
