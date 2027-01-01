// busranger-ai: the way in for AI assistants that start a local program or can only run commands. It talks to the open BUSRANGER app.
//   busranger-ai mcp                       Model Context Protocol on stdin and stdout, for example for the Claude desktop app
//   busranger-ai describe | tools          the card's description, the list of tools
//   busranger-ai TOOL [name=value ...]     one call; or the arguments as one JSON object; the answer is JSON
//   busranger-ai ... --save FILE.png       the picture of read_screen into a file
#include <QCoreApplication>
#include <QFile>
#include <QHash>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QSettings>
#include <cstdio>
#include <iostream>
#include <string>
#include <thread>
#include "aimcp.h"
#ifdef Q_OS_WIN
#include <fcntl.h>
#include <io.h>
#endif

namespace {
QNetworkReply *post(QNetworkAccessManager &net, const QString &tool, const QJsonObject &args, const QString &who)
{
    QSettings s;                                       // the app's own: port and key
    const QString url = qEnvironmentVariable("BUSRANGER_URL", QString("http://127.0.0.1:%1").arg(s.value("ai/port", 8390).toInt()));
    QNetworkRequest r(QUrl(url + "/tool/" + tool));
    r.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    r.setRawHeader("Authorization", "Bearer " + qEnvironmentVariable("BUSRANGER_KEY", s.value("ai/key").toString()).toLatin1());
    r.setRawHeader("X-AI-Name", who.isEmpty() ? QByteArray("AI") : who.toUtf8());
    return net.post(r, QJsonDocument(args).toJson(QJsonDocument::Compact));
}
AiResult read(QNetworkReply *r)
{
    const QJsonDocument d = QJsonDocument::fromJson(r->readAll());
    const int code = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (code == 200 && d.isObject()) return AiResult::fromJson(d.object());
    if (code == 401) return AiResult::fail("The app refused the key. The user can switch 'AI assistants' off and on in the app.");
    if (d.isObject() && d.object().contains("error")) return AiResult::fail(d.object()["error"].toString());
    return AiResult::fail("The BUSRANGER app does not answer. Ask the user to open it and tick 'Let AI assistants connect' in the panel 'AI assistants'.");
}
void put(const QJsonObject &o)
{
    const QByteArray b = QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n';
    std::fwrite(b.constData(), 1, size_t(b.size()), stdout);
    std::fflush(stdout);
}

int mcp(QCoreApplication &app)
{
    static QNetworkAccessManager net;
    net.setProxy(QNetworkProxy::NoProxy);
    static QHash<QString, QNetworkReply *> open;       // by request id, for a cancel
    static QString client;
    static bool ended = false;
    const auto idOf = [](const QJsonValue &v) { return QString::fromUtf8(QJsonDocument(QJsonArray{v}).toJson(QJsonDocument::Compact)); };
    const auto line = [&app, idOf](const QByteArray &l) {
        if (l.trimmed().isEmpty()) return;
        const QJsonDocument d = QJsonDocument::fromJson(l);
        if (d.isNull()) { put(AiMcp::error({}, -32700, "not JSON")); return; }
        AiMcp::Request r;
        QJsonObject reply;
        switch (AiMcp::handle(d.isObject() ? QJsonValue(d.object()) : QJsonValue(d.array()), nullptr, &r, &reply, nullptr)) {
        case AiMcp::Nothing:
            if (r.msg["method"].toString() == "notifications/cancelled")
                if (auto *x = open.take(idOf(r.msg["params"].toObject()["requestId"]))) { x->setProperty("cancelled", true); x->abort(); }   // the app withdraws its question
            return;
        case AiMcp::Reply: if (r.msg["method"].toString() == "initialize") client = r.client; put(reply); return;
        case AiMcp::Call: break;
        }
        QNetworkReply *n = post(net, r.tool, r.args, r.client.isEmpty() ? client : r.client);
        const QString id = idOf(r.msg["id"]);
        open[id] = n;
        QObject::connect(n, &QNetworkReply::finished, &app, [n, r, id] {
            if (!n->property("cancelled").toBool()) { open.remove(id); put(AiMcp::answer(r, read(n))); }
            n->deleteLater();
            if (ended && open.isEmpty()) QCoreApplication::quit();
        });
    };
    std::thread([&app, line] {
        std::string s;
        while (std::getline(std::cin, s)) QMetaObject::invokeMethod(&app, [line, b = QByteArray::fromStdString(s)] { line(b); }, Qt::QueuedConnection);
        QMetaObject::invokeMethod(&app, [] { ended = true; if (open.isEmpty()) QCoreApplication::quit(); }, Qt::QueuedConnection);
    }).detach();
    return app.exec();
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("ATX OVP");
    QCoreApplication::setApplicationName("ATX OVP Diagnostic");   // the app's settings
#ifdef Q_OS_WIN
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    QStringList a = app.arguments().mid(1);
    QString save;
    if (const int i = int(a.indexOf("--save")); i >= 0 && i + 1 < a.size()) { save = a[i + 1]; a.remove(i, 2); }
    const QString cmd = a.value(0);
    if (cmd == "mcp") return mcp(app);
    if (cmd == "describe") { std::printf("%s", aiCardText().toUtf8().constData()); return 0; }
    if (cmd == "tools") {
        for (const AiTool &t : aiTools()) {
            std::printf("%s%s\n    %s\n", qPrintable(t.name), t.group.isEmpty() ? "" : qPrintable("   [" + t.group + "]"), t.text.toUtf8().constData());
            const QJsonObject p = t.schema["properties"].toObject();
            const QJsonArray need = t.schema["required"].toArray();
            for (auto i = p.begin(); i != p.end(); ++i) {
                QStringList e;
                for (const auto &x : i.value().toObject()["enum"].toArray()) e << x.toString();
                std::printf("      %s%s: %s%s\n", qPrintable(i.key()), need.contains(i.key()) ? " (needed)" : "", i.value().toObject()["description"].toString().toUtf8().constData(), e.isEmpty() ? "" : qPrintable(" [" + e.join(", ") + "]"));
            }
        }
        return 0;
    }
    const AiTool *t = aiTool(cmd);
    if (!t) { std::fprintf(stderr, "usage: busranger-ai describe | tools | mcp | TOOL [name=value ...] [--save FILE.png]\n"); return 2; }
    QJsonObject args;
    if (a.size() == 2 && a[1].trimmed().startsWith('{')) {
        QJsonParseError e;
        const QJsonDocument d = QJsonDocument::fromJson(a[1].toUtf8(), &e);
        if (!d.isObject()) { std::fprintf(stderr, "arguments: %s\n", qPrintable(e.errorString())); return 2; }
        args = d.object();
    } else for (const QString &x : a.mid(1)) {
        const QString k = x.section('=', 0, 0), val = x.section('=', 1), type = t->schema["properties"].toObject()[k].toObject()["type"].toString();
        if (!x.contains('=')) { std::fprintf(stderr, "'%s' is not name=value\n", qPrintable(x)); return 2; }
        bool ok = true;
        if (type == "integer") args[k] = val.toInt(&ok);
        else if (type == "boolean") { args[k] = val == "true"; ok = val == "true" || val == "false"; }
        else if (type == "array") { const auto d = QJsonDocument::fromJson(val.toUtf8()); args[k] = d.array(); ok = d.isArray(); }
        else args[k] = val;
        if (!ok) { std::fprintf(stderr, "%s: wrong value\n", qPrintable(k)); return 2; }
    }
    if (const QString e = aiCheckArgs(*t, args); !e.isEmpty()) { std::fprintf(stderr, "%s\n", qPrintable(e)); return 2; }
    QNetworkAccessManager net;
    net.setProxy(QNetworkProxy::NoProxy);
    QNetworkReply *r = post(net, cmd, args, qEnvironmentVariable("BUSRANGER_AI_NAME", "command line"));
    QObject::connect(r, &QNetworkReply::finished, &app, &QCoreApplication::quit);
    app.exec();
    AiResult res = read(r);
    if (!save.isEmpty() && !res.png.isEmpty()) {
        QFile f(save);
        if (f.open(QIODevice::WriteOnly) && f.write(res.png) == res.png.size()) { res.data["picture"] = save; res.png.clear(); }
    }
    put(res.json());
    return res.ok ? 0 : 1;
}
