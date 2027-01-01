// The door for AI assistants: a small HTTP server on this computer only (127.0.0.1), with a key.
//   POST /mcp          Model Context Protocol, for Claude, Grok and every other program that speaks it
//   GET  /tools, GET /describe, POST /tool/NAME with JSON arguments     the same tools for everything else (curl, scripts)
// It also keeps the rules: what an AI may do by itself, what the user is asked first, and what is off.
#pragma once
#include <QHash>
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <functional>
#include "aimcp.h"

class QTcpServer;
class QTcpSocket;

class AiServer : public QObject {
    Q_OBJECT
public:
    enum Perm { Off, Ask, Allow };
    using Done = std::function<void(const AiResult &)>;
    explicit AiServer(QObject *parent = nullptr);
    bool start(quint16 port, QString *err);
    void stop();
    bool running() const;
    quint16 port() const;
    static QString key(bool fresh = false);            // made at the first use, kept in the settings
    static const QStringList &groups();                // "reset", "keys", "disks", "power_off", "power_on"
    Perm perm(const QString &group) const;             // as set by the user; power_on never more than Ask
    void setPerm(const QString &group, Perm p);
    Perm now(const QString &group) const;              // with the time limits and the hold after an E-STOP
    void powerOnFree(int minutes);                     // the user's box: power on without a question for so long; 0 = ask again
    int powerOnLeft() const;                           // seconds; ends early with an E-STOP, a trip, or the app
    void hold();                                       // E-STOP or a trip: nothing runs without a question until the user agrees to something
    bool held() const { return held_; }
    // Filled in by the app
    // look: checks a call before anyone is asked. Returns an error text, or sets the group it needs and the question for the user.
    std::function<QString(const QString &tool, const QJsonObject &args, QString *group, QString *question)> look;
    std::function<void(const QString &tool, const QJsonObject &args, Done done)> run;
    void call(const QString &tool, const QJsonObject &args, const QString &client, QTcpSocket *from, Done done);
    // The one open question
    bool asking() const { return bool(ask_.done); }
    QString question() const { return ask_.text; }
    QString askingClient() const { return ask_.client; }
    bool canTenMinutes() const { return ask_.group != "power_on"; }
    void reply(bool yes, bool tenMinutes = false);
signals:
    void questionChanged();
    void changed();                                    // started, stopped, permissions
    void called(const QString &client, const QString &tool, const QJsonObject &args, bool ok, const QString &error);
private:
    struct Conn { QByteArray in; bool busy = false; QTimer *idle = nullptr; };
    struct Question { QString tool, group, text, client; QJsonObject args; QPointer<QTcpSocket> from; bool hasFrom = false; Done done; };
    void read(QTcpSocket *s);
    void serve(QTcpSocket *s, const QByteArray &method, const QByteArray &path, const QMap<QByteArray, QByteArray> &h, const QByteArray &body);
    void send(QTcpSocket *s, int code, const QByteArray &body, const char *type = "application/json");
    void gone(QTcpSocket *s);
    QTcpServer *srv_;
    QHash<QTcpSocket *, Conn> conn_;
    Question ask_;
    QTimer askEnd_;
    QMap<QString, qint64> until_;                      // group -> end of the 10 minutes
    bool held_ = false;
    int open_ = 0;                                     // calls that run
    QString client_;                                   // name from an older client's "initialize"
};
