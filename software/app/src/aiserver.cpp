#include "aiserver.h"
#include <QDateTime>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>
#include <memory>

namespace {
constexpr int kHead = 16 * 1024, kBody = 12 * 1024 * 1024, kConns = 24, kCalls = 12;
qint64 nowMs() { return QDateTime::currentMSecsSinceEpoch(); }
bool same(const QByteArray &a, const QByteArray &b)    // takes as long for a nearly right key as for a wrong one
{
    if (a.size() != b.size()) return false;
    unsigned d = 0;
    for (int i = 0; i < a.size(); i++) d |= unsigned(uchar(a[i]) ^ uchar(b[i]));
    return !d;
}
bool local(QByteArray host)
{
    if (const int c = host.lastIndexOf(':'); c >= 0) host.truncate(c);
    return host == "127.0.0.1" || host == "localhost";
}
QByteArray compact(const QJsonObject &o) { return QJsonDocument(o).toJson(QJsonDocument::Compact); }
}

AiServer::AiServer(QObject *parent) : QObject(parent), srv_(new QTcpServer(this))
{
    askEnd_.setSingleShot(true);
    connect(&askEnd_, &QTimer::timeout, this, [this] {
        const auto d = std::move(ask_.done);
        ask_ = {};
        emit questionChanged();
        if (d) d(AiResult::fail("The user did not answer the question in the app within 60 seconds, so nothing was done. Don't repeat the request; ask the user in the chat."));
    });
    connect(srv_, &QTcpServer::newConnection, this, [this] {
        while (QTcpSocket *s = srv_->nextPendingConnection()) {
            if (conn_.size() >= kConns) { s->abort(); s->deleteLater(); continue; }
            Conn c;
            c.idle = new QTimer(s);
            c.idle->setSingleShot(true);
            c.idle->start(60000);
            connect(c.idle, &QTimer::timeout, s, [this, s] { if (!conn_[s].busy) s->abort(); });
            conn_[s] = c;
            connect(s, &QTcpSocket::readyRead, this, [this, s] { read(s); });
            connect(s, &QTcpSocket::disconnected, this, [this, s] { gone(s); });
        }
    });
}

bool AiServer::start(quint16 port, QString *err)
{
    stop();
    key();
    if (!srv_->listen(QHostAddress::LocalHost, port)) { if (err) *err = srv_->errorString(); emit changed(); return false; }
    emit changed();
    return true;
}

void AiServer::stop()
{
    const bool was = srv_->isListening();
    srv_->close();
    const auto l = conn_.keys();
    for (QTcpSocket *s : l) s->abort();                // gone() also withdraws its question
    if (asking()) reply(false);
    until_.clear();
    if (was) emit changed();
}

bool AiServer::running() const { return srv_->isListening(); }
quint16 AiServer::port() const { return srv_->serverPort(); }

QString AiServer::key(bool fresh)
{
    if (qEnvironmentVariableIsSet("ATXOVP_TEST_AI")) return "test-key";
    QSettings s;
    QString k = s.value("ai/key").toString();
    if (k.size() < 32 || fresh) {
        quint32 r[5];
        QRandomGenerator::system()->fillRange(r);
        k = QString::fromLatin1(QByteArray(reinterpret_cast<const char *>(r), sizeof r).toHex());
        s.setValue("ai/key", k);
    }
    return k;
}

const QStringList &AiServer::groups()
{
    static const QStringList g{"reset", "keys", "disks", "power_off", "power_on"};
    return g;
}

AiServer::Perm AiServer::perm(const QString &g) const
{
    const int p = QSettings().value("ai/may/" + g, int(Ask)).toInt();
    return g == "power_on" ? (p == Off ? Off : Ask) : p == Off || p == Allow ? Perm(p) : Ask;
}

void AiServer::setPerm(const QString &g, Perm p)
{
    QSettings().setValue("ai/may/" + g, int(p));
    until_.remove(g);
    emit changed();
}

AiServer::Perm AiServer::now(const QString &g) const
{
    const Perm p = perm(g);
    if (p == Off || held_) return p == Off ? Off : Ask;
    return p == Allow || until_.value(g) > nowMs() ? Allow : Ask;
}

void AiServer::powerOnFree(int minutes)
{
    if (minutes > 0) { until_["power_on"] = nowMs() + qint64(minutes) * 60000; held_ = false; } else until_.remove("power_on");
    emit changed();
}
int AiServer::powerOnLeft() const { return int(std::max<qint64>(0, until_.value("power_on") - nowMs() + 999) / 1000); }

void AiServer::hold()
{
    held_ = true;
    until_.clear();
    if (asking()) reply(false);                        // asked before the stop: the answer would be to another situation
    emit changed();
}

void AiServer::call(const QString &tool, const QJsonObject &args, const QString &client, QTcpSocket *from, Done done)
{
    const QString who = client.isEmpty() ? QString("AI") : client;
    const Done fin = [this, tool, args, who, done](const AiResult &r) {
        emit called(who, tool, args, r.ok, r.error);
        done(r);
    };
    const AiTool *t = aiTool(tool);
    if (!t) { fin(AiResult::fail("no tool with this name")); return; }
    if (const QString e = aiCheckArgs(*t, args); !e.isEmpty()) { fin(AiResult::fail(e)); return; }
    QString group, text;
    if (const QString e = look(tool, args, &group, &text); !e.isEmpty()) { fin(AiResult::fail(e)); return; }
    const auto go = [this, fin](const QString &tl, const QJsonObject &a) {
        if (open_ >= kCalls && tl != "emergency_stop") { fin(AiResult::fail("too many calls at once")); return; }
        open_++;
        auto once = std::make_shared<bool>(false);
        run(tl, a, [this, fin, once](const AiResult &r) { if (*once) return; *once = true; open_--; fin(r); });
    };
    if (group.isEmpty() || group == "stop") { go(tool, args); return; }
    switch (now(group)) {
    case Off: fin(AiResult::fail(QString("The user has switched '%1' off for AI assistants. Only the user can change that, in the app's panel 'AI assistants'.").arg(group))); return;
    case Allow: go(tool, args); return;
    case Ask: break;
    }
    if (asking()) { fin(AiResult::fail("Another question is still waiting for the user in the app. Wait for that answer first.")); return; }
    ask_ = {tool, group, text, who, args, from, from != nullptr, [this, fin, go, tool, args](const AiResult &r) {
        if (!r.ok) { fin(r); return; }
        QString g, q;                                  // things may have changed while the question was open
        if (const QString e = look(tool, args, &g, &q); !e.isEmpty()) { fin(AiResult::fail(e)); return; }
        go(tool, args);
    }};
    askEnd_.start(60000);
    emit questionChanged();
}

void AiServer::reply(bool yes, bool ten)
{
    if (!asking()) return;
    askEnd_.stop();
    const Question q = ask_;
    ask_ = {};
    emit questionChanged();
    if (yes) {
        held_ = false;
        if (ten && q.group != "power_on") until_[q.group] = nowMs() + 600000;
        emit changed();
    }
    q.done(yes ? AiResult() : AiResult::fail("The user said no in the app. Nothing was done. Don't repeat the request; ask the user in the chat."));
}

// ---------------------------------------------------------------- HTTP
void AiServer::gone(QTcpSocket *s)
{
    if (!conn_.remove(s)) return;
    if (asking() && ask_.hasFrom && (ask_.from == s || !ask_.from)) reply(false);   // whoever asked is not there any more
    s->deleteLater();
}

void AiServer::read(QTcpSocket *s)
{
    if (!conn_.contains(s)) return;
    Conn &c = conn_[s];
    c.in += s->read(kHead + kBody + 1 - c.in.size());
    if (c.busy) return;
    const int e = c.in.indexOf("\r\n\r\n");
    if (e < 0) { if (c.in.size() > kHead) { send(s, 431, {}); s->disconnectFromHost(); } return; }
    const QList<QByteArray> lines = c.in.left(e).split('\n');
    const QList<QByteArray> first = lines[0].trimmed().split(' ');
    QMap<QByteArray, QByteArray> h;
    for (int i = 1; i < lines.size(); i++) {
        const int k = lines[i].indexOf(':');
        if (k > 0) h[lines[i].left(k).trimmed().toLower()] = lines[i].mid(k + 1).trimmed();
    }
    const auto refuse = [&](int code) { send(s, code, {}); s->disconnectFromHost(); };
    if (first.size() != 3 || e > kHead) { refuse(400); return; }
    // Who may talk to us is settled before the body is taken: this computer, no web page, the right key
    if (!local(h.value("host")) || h.contains("origin")) { refuse(403); return; }
    if (h.contains("transfer-encoding")) { refuse(411); return; }
    bool ok = true;
    const int len = h.contains("content-length") ? h.value("content-length").toInt(&ok) : 0;
    if (!ok || len < 0) { refuse(400); return; }
    if (len > kBody) { refuse(413); return; }
    if (!same(h.value("authorization"), "Bearer " + key().toLatin1())) { refuse(401); return; }
    if (h.value("expect").toLower() == "100-continue" && c.in.size() == e + 4 && len) { s->write("HTTP/1.1 100 Continue\r\n\r\n"); return; }
    if (c.in.size() < e + 4 + len) return;
    const QByteArray body = c.in.mid(e + 4, len);
    c.in.remove(0, e + 4 + len);
    c.busy = true;
    serve(s, first[0], first[1], h, body);
}

void AiServer::send(QTcpSocket *s, int code, const QByteArray &body, const char *type)
{
    static const QMap<int, const char *> txt{{200, "OK"}, {202, "Accepted"}, {400, "Bad Request"}, {401, "Unauthorized"}, {403, "Forbidden"}, {404, "Not Found"}, {405, "Method Not Allowed"},
                                             {411, "Length Required"}, {413, "Content Too Large"}, {431, "Request Header Fields Too Large"}};
    s->write("HTTP/1.1 " + QByteArray::number(code) + " " + txt.value(code, "Error") + "\r\nContent-Type: " + type + "\r\nContent-Length: " + QByteArray::number(body.size()) +
             "\r\nCache-Control: no-store\r\n" + (code == 401 ? "WWW-Authenticate: Bearer\r\n" : code == 405 ? "Allow: POST\r\n" : "") + "\r\n" + body);
    if (!conn_.contains(s)) return;
    Conn &c = conn_[s];
    c.busy = false;
    c.idle->start(60000);
    if (!c.in.isEmpty()) QTimer::singleShot(0, s, [this, s] { read(s); });
}

void AiServer::serve(QTcpSocket *s, const QByteArray &method, const QByteArray &path, const QMap<QByteArray, QByteArray> &h, const QByteArray &body)
{
    const QPointer<QTcpSocket> p(s);
    const QJsonDocument doc = QJsonDocument::fromJson(body);
    if (path == "/mcp") {
        if (method != "POST") { send(s, 405, {}); return; }
        if (doc.isNull()) { send(s, 400, compact(AiMcp::error({}, -32700, "not JSON"))); return; }
        AiMcp::Request r;
        QJsonObject reply;
        int code;
        switch (AiMcp::handle(doc.isObject() ? QJsonValue(doc.object()) : QJsonValue(doc.array()), &h, &r, &reply, &code)) {
        case AiMcp::Nothing: send(s, code, {}); return;
        case AiMcp::Reply: if (r.msg["method"].toString() == "initialize") client_ = r.client; send(s, code, compact(reply)); return;
        case AiMcp::Call: break;
        }
        call(r.tool, r.args, r.client.isEmpty() ? client_ : r.client, s, [this, p, r](const AiResult &a) { if (p && conn_.contains(p)) send(p, 200, compact(AiMcp::answer(r, a))); });
        return;
    }
    if (method == "GET" && path == "/describe") { send(s, 200, aiCardText().toUtf8(), "text/markdown; charset=utf-8"); return; }
    if (method == "GET" && path == "/tools") {
        QJsonArray l;
        for (const AiTool &t : aiTools()) l << QJsonObject{{"name", t.name}, {"group", t.group}, {"description", t.text}, {"arguments", t.schema}};
        send(s, 200, compact({{"tools", l}}));
        return;
    }
    if (path.startsWith("/tool/")) {
        const QString tool = QString::fromLatin1(path.mid(6));
        if (method != "POST") { send(s, 405, {}); return; }
        if (!aiTool(tool)) { send(s, 404, compact(AiResult::fail("no tool with this name; GET /tools lists them").json())); return; }
        if (!body.trimmed().isEmpty() && !doc.isObject()) { send(s, 400, compact(AiResult::fail("the arguments must be a JSON object").json())); return; }
        QString who = QString::fromUtf8(h.value("x-ai-name")).left(40);
        if (who.isEmpty()) who = QString::fromLatin1(h.value("user-agent")).section('/', 0, 0).left(40);
        call(tool, doc.object(), who, s, [this, p](const AiResult &a) { if (p && conn_.contains(p)) send(p, 200, compact(a.json())); });
        return;
    }
    send(s, 404, {});
}
