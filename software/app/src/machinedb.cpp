#include "machinedb.h"
#include <QDateTime>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>

bool MachineDb::open(const QString &path)
{
    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE");
    db.setDatabaseName(path);
    if (!db.open()) { err_ = db.lastError().text(); return false; }
    QSqlQuery q;
    q.exec("CREATE TABLE IF NOT EXISTS machine (id INTEGER PRIMARY KEY, name TEXT, board TEXT, cpu TEXT, bios TEXT,"
           " psu TEXT, notes TEXT)");
    q.exec("CREATE TABLE IF NOT EXISTS run (id INTEGER PRIMARY KEY, machine INTEGER, kind TEXT, started TEXT,"
           " summary TEXT)");
    q.exec("CREATE TABLE IF NOT EXISTS event (run INTEGER, t REAL, type TEXT, text TEXT)");
    return true;
}

QVector<Machine> MachineDb::machines()
{
    QVector<Machine> out;
    QSqlQuery q("SELECT id, name, board, cpu, bios, psu, notes FROM machine ORDER BY name");
    while (q.next())
        out.push_back({q.value(0).toInt(), q.value(1).toString(), q.value(2).toString(), q.value(3).toString(),
                       q.value(4).toString(), q.value(5).toString(), q.value(6).toString()});
    return out;
}

int MachineDb::save(const Machine &m)
{
    QSqlQuery q;
    if (m.id < 0)
        q.prepare("INSERT INTO machine (name, board, cpu, bios, psu, notes) VALUES (?,?,?,?,?,?)");
    else
        q.prepare("UPDATE machine SET name=?, board=?, cpu=?, bios=?, psu=?, notes=? WHERE id=?");
    for (const auto &v : {m.name, m.board, m.cpu, m.bios, m.psu, m.notes}) q.addBindValue(v);
    if (m.id >= 0) q.addBindValue(m.id);
    if (!q.exec()) { err_ = q.lastError().text(); return -1; }
    return m.id < 0 ? q.lastInsertId().toInt() : m.id;
}

void MachineDb::remove(int id)
{
    QSqlQuery q;
    q.prepare("DELETE FROM machine WHERE id=?");
    q.addBindValue(id);
    q.exec();
}

int MachineDb::startRun(int machineId, const QString &kind)
{
    QSqlQuery q;
    q.prepare("INSERT INTO run (machine, kind, started, summary) VALUES (?,?,?,'')");
    q.addBindValue(machineId);
    q.addBindValue(kind);
    q.addBindValue(QDateTime::currentDateTime().toString(Qt::ISODate));
    return q.exec() ? q.lastInsertId().toInt() : -1;
}

void MachineDb::addEvent(int runId, double t_s, const QString &type, const QString &text)
{
    if (runId < 0) return;
    QSqlQuery q;
    q.prepare("INSERT INTO event (run, t, type, text) VALUES (?,?,?,?)");
    q.addBindValue(runId); q.addBindValue(t_s); q.addBindValue(type); q.addBindValue(text);
    q.exec();
}

void MachineDb::finishRun(int runId, const QString &summary)
{
    if (runId < 0) return;
    QSqlQuery q;
    q.prepare("UPDATE run SET summary=? WHERE id=?");
    q.addBindValue(summary); q.addBindValue(runId);
    q.exec();
}

QVector<QVariantMap> MachineDb::runs(int machineId)
{
    QVector<QVariantMap> out;
    QSqlQuery q;
    q.prepare("SELECT id, kind, started, summary FROM run WHERE machine=? ORDER BY id DESC");
    q.addBindValue(machineId);
    q.exec();
    while (q.next())
        out.push_back({{"id", q.value(0)}, {"kind", q.value(1)}, {"started", q.value(2)}, {"summary", q.value(3)}});
    return out;
}
