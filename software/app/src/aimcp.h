// What an AI assistant can ask the app for (the tools), and the Model Context Protocol around it. No window and no network here:
// used by the app's own server (aiserver) and by the small console program busranger-ai.
// Speaks MCP 2026-07-28 (no handshake) and the older versions with "initialize".
#pragma once
#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QVector>

struct AiTool {
    QString name, group, title, text;                 // group: "" = only reads, "stop" = always allowed, else the permission it needs
    QJsonObject schema;
};
const QVector<AiTool> &aiTools();
const AiTool *aiTool(const QString &name);
QString aiCheckArgs(const AiTool &t, const QJsonObject &args);   // "" = fits the schema (names, types, choices, required ones)
QString aiCardText();                                  // the description for an AI (ai/BUSRANGER_FOR_AI.md)

struct AiResult {
    bool ok = true;
    QString error;
    QJsonObject data;
    QByteArray png;
    static AiResult fail(const QString &e) { AiResult r; r.ok = false; r.error = e; return r; }
    QJsonObject json() const;                          // for programs without MCP; the picture as base64
    static AiResult fromJson(const QJsonObject &o);
};

namespace AiMcp {
enum Kind { Reply, Nothing /* a notification */, Call };
struct Request { QJsonObject msg; QString tool; QJsonObject args; QString client; };
// head: HTTP headers in lower case, or nullptr on stdio. http: status to send with the reply.
Kind handle(const QJsonValue &in, const QMap<QByteArray, QByteArray> *head, Request *r, QJsonObject *reply, int *http);
QJsonObject answer(const Request &r, const AiResult &a);
QJsonObject error(const QJsonValue &id, int code, const QString &text);
}
