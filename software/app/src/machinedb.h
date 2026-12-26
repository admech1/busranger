// Per-machine records and stored runs (SQLite file next to the user's documents).
#pragma once
#include <QString>
#include <QVector>
#include <QVariantMap>

struct Machine {
    int     id = -1;
    QString name, board, cpu, bios, psu, notes;
};

class MachineDb {
public:
    bool open(const QString &path);
    QString lastError() const { return err_; }
    QVector<Machine> machines();
    int  save(const Machine &m);          // insert or update, returns id
    void remove(int id);
    int  startRun(int machineId, const QString &kind);
    void addEvent(int runId, double t_s, const QString &type, const QString &text);
    void finishRun(int runId, const QString &summary);
    QVector<QVariantMap> runs(int machineId);
private:
    QString err_;
};
