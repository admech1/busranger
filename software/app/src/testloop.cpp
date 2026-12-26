#include "testloop.h"
#include <QComboBox>
#include <QDesktopServices>
#include <QUrl>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTableWidget>
#include <QTextStream>
#include <QVBoxLayout>
#include <cstring>
#include "railbox.h"

namespace {
QString testsDir() { return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/ATX OVP/tests"; }
QString reportsDir() { return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/ATX OVP/test-reports"; }
const char *kSerPort[5] = {"COM1", "COM2", "COM3", "COM4", "E9"};

const char *kExampleBoot =
    "# Boot check: power on with the standard sequence, POST must reach its last code and DOS must start.\n"
    "# Works in the simulator as it is; for a real machine change the codes / text to what it prints.\n"
    "fail on trip\n"
    "power off\n"
    "wait 2000\n"
    "power on\n"
    "expect power running 8000\n"
    "expect post 40 20000\n"
    "expect serial \"Starting MS-DOS\" 20000 COM1\n"
    "expect rail +5 4.75 5.25\n"
    "expect rail +12 11.4 12.6\n"
    "expect no_trip 2000\n"
    "log boot OK\n";
const char *kExampleSoak =
    "# Soak / intermittent-fault hunt: 10 warm resets, each must reach POST 40 again.\n"
    "power on\n"
    "expect post 40 30000\n"
    "repeat 10\n"
    "  reset 200\n"
    "  expect post 40 30000\n"
    "  expect no_trip 500\n"
    "end\n"
    "log soak done\n";
const char *kExampleIsaSoak =
    "# Reset burn-in with the ISA card only (no sense board): warm resets through the card's reset header (J_RST_MB).\n"
    "# Every boot must reach POST 00; the report lists how long each boot took. The 486 gives no beep after a warm\n"
    "# reset (2026-12-05), so the beep check is commented out - enable it for boards that beep on every boot.\n"
    "# 486 under test: 00 is its last POST code before INT 19h. Change the code for other BIOSes.\n"
    "repeat 20\n"
    "  mark boot\n"
    "  reset 300\n"
    "  expect post 00 30000\n"
    "  # expect beep 1S 5000\n"
    "  wait 3000\n"
    "end\n"
    "log ISA reset soak done\n";
const char *kExampleTestbus =
    "# TESTBUS.COM on the PC under test (DOS companion tool, tools/dos): run it from AUTOEXEC.BAT or by hand.\n"
    "# It writes POST codes A0..AF in order, runs a memory pattern test and reports on COM1 and port E9.\n"
    "# The card must capture exactly that - this checks the PC AND the card / software.\n"
    "expect post_seq A0 A1 A2 A3 A4 A5 A6 A7 A8 A9 AA AB AC AD AE AF 120000\n"
    "expect serial \"TESTBUS PASS\" 30000\n"
    "expect serial \"TESTBUS PASS\" 5000 E9\n";
}

// ---------------------------------------------------------------- parsing
QStringList TestLoop::tokens(const QString &line)
{
    QStringList t;
    static const QRegularExpression re("\"([^\"]*)\"|(\\S+)");
    auto it = re.globalMatch(line);
    while (it.hasNext()) {
        const auto m = it.next();
        t << (m.capturedStart(1) >= 0 ? m.captured(1) : m.captured(2));
    }
    return t;
}

QString TestLoop::parse(const QString &script, QVector<Step> *out)
{
    QVector<Step> st;
    int depth = 0, n = 0;
    for (const QString &raw : script.split('\n')) {
        n++;
        QString line = raw;
        const int hash = line.indexOf('#');
        if (hash >= 0 && line.left(hash).count('"') % 2 == 0) line = line.left(hash);
        line = line.trimmed();
        if (line.isEmpty()) continue;
        const QStringList t = tokens(line);
        Step s{t[0].toLower(), t.mid(1), n};
        static const QStringList known = {"power", "sequence", "reset", "wait", "expect", "log", "mark", "repeat", "end",
                                          "allow", "fail", "mount", "type"};
        if (!known.contains(s.cmd)) return QObject::tr("line %1: unknown command '%2'").arg(n).arg(s.cmd);
        if (s.cmd == "repeat") { depth++; if (s.a.isEmpty() || s.a[0].toInt() < 1) return QObject::tr("line %1: repeat needs a count").arg(n); }
        if (s.cmd == "end" && --depth < 0) return QObject::tr("line %1: 'end' without 'repeat'").arg(n);
        if (s.cmd == "power" && (s.a.isEmpty() || !QStringList{"on", "off", "cycle"}.contains(s.a[0].toLower())))
            return QObject::tr("line %1: power on|off|cycle").arg(n);
        if (s.cmd == "wait" && s.a.isEmpty()) return QObject::tr("line %1: wait <ms>").arg(n);
        if (s.cmd == "expect") {
            static const QStringList kinds = {"post", "post_seq", "serial", "beep", "no_beep", "no_trip", "rail", "power"};
            if (s.a.isEmpty() || !kinds.contains(s.a[0].toLower())) return QObject::tr("line %1: expect %2?").arg(n).arg(kinds.join('|'));
            if (s.a.size() < 2) return QObject::tr("line %1: expect %2 needs a value").arg(n).arg(s.a[0]);
            if (s.a[0].toLower() == "rail" && s.a.size() < 4) return QObject::tr("line %1: expect rail <name> <min> <max>").arg(n);
        }
        st << s;
    }
    if (depth) return QObject::tr("'repeat' without 'end'");
    if (out) *out = st;
    return {};
}

QString TestLoop::check(const QString &script, int *steps)
{
    QVector<Step> st;
    const QString e = parse(script, &st);
    if (steps) *steps = st.size();
    return e;
}

// ---------------------------------------------------------------- window
TestLoop::TestLoop(TestHooks hooks, QWidget *parent) : QDialog(parent), h_(std::move(hooks))
{
    setWindowTitle(tr("Test loop"));
    setWindowFlag(Qt::WindowMaximizeButtonHint);
    resize(1150, 760);
    auto *v = new QVBoxLayout(this);
    auto *top = new QHBoxLayout;
    scripts_ = new QComboBox;
    scripts_->setMinimumContentsLength(28);
    auto *load = new QPushButton(tr("Open..."));
    auto *save = new QPushButton(tr("Save as..."));
    auto *folder = new QPushButton(tr("Scripts folder"));
    top->addWidget(new QLabel(tr("Script")));
    top->addWidget(scripts_);
    top->addWidget(load);
    top->addWidget(save);
    top->addWidget(folder);
    top->addStretch(1);
    top->addWidget(new QLabel(tr("Runs")));
    repeats_ = new QSpinBox;
    repeats_->setRange(1, 10000);
    top->addWidget(repeats_);
    runBtn_ = new QPushButton(tr("Run"));
    runBtn_->setObjectName("primary");
    stopBtn_ = new QPushButton(tr("Stop"));
    stopBtn_->setEnabled(false);
    top->addWidget(runBtn_);
    top->addWidget(stopBtn_);
    v->addLayout(top);
    auto *split = new QHBoxLayout;
    edit_ = new QPlainTextEdit;
    QFont mf("Consolas");
    mf.setStyleHint(QFont::Monospace);
    edit_->setFont(mf);
    edit_->setLineWrapMode(QPlainTextEdit::NoWrap);
    split->addWidget(edit_, 2);
    table_ = new QTableWidget(0, 5);
    table_->setHorizontalHeaderLabels({tr("Line"), tr("Step"), tr("Result"), tr("ms"), tr("Detail")});
    table_->horizontalHeader()->setStretchLastSection(true);
    table_->verticalHeader()->hide();
    table_->setColumnWidth(0, 44);
    table_->setColumnWidth(1, 230);
    table_->setColumnWidth(2, 60);
    table_->setColumnWidth(3, 60);
    split->addWidget(table_, 3);
    v->addLayout(split, 1);
    state_ = new QLabel(tr("Commands: power on|off|cycle, sequence <name>, reset [ms], wait <ms>, expect post|post_seq|serial|"
                           "beep|no_beep|no_trip|rail|power ..., repeat <n> ... end, log, mark. See the examples."));
    state_->setWordWrap(true);
    v->addWidget(state_);

    timer_.setInterval(20);
    connect(&timer_, &QTimer::timeout, this, &TestLoop::tick);
    connect(runBtn_, &QPushButton::clicked, this, [this] {
        const QString err = check(edit_->toPlainText(), nullptr);
        if (!err.isEmpty()) { QMessageBox::warning(this, tr("Script"), err); return; }
        if (!h_.connected || !h_.connected()) { QMessageBox::warning(this, tr("Test loop"), tr("Connect first (or pick the simulator).")); return; }
        if (QMessageBox::question(this, tr("Run test"),
                                  tr("Run '%1' %2 time(s)?\n\nThe script switches the PC's power and resets it as written. "
                                     "Hardware trips and E-STOP (Esc) stay active.").arg(scriptName_).arg(repeats_->value()))
            != QMessageBox::Yes) return;
        runScript(edit_->toPlainText(), repeats_->value());
    });
    connect(stopBtn_, &QPushButton::clicked, this, [this] { stop(tr("stopped by the user")); });
    connect(scripts_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int i) {
        if (i < 0) return;
        QFile f(scripts_->itemData(i).toString());
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) { edit_->setPlainText(QString::fromUtf8(f.readAll())); scriptName_ = scripts_->itemText(i); }
    });
    connect(load, &QPushButton::clicked, this, [this] {
        const QString fn = QFileDialog::getOpenFileName(this, tr("Test script"), testsDir(), tr("Scripts (*.txt);;All (*)"));
        if (fn.isEmpty()) return;
        QFile f(fn);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) { edit_->setPlainText(QString::fromUtf8(f.readAll())); scriptName_ = QFileInfo(fn).baseName(); }
    });
    connect(save, &QPushButton::clicked, this, [this] {
        const QString fn = QFileDialog::getSaveFileName(this, tr("Save test script"), testsDir() + "/" + scriptName_ + ".txt",
                                                        tr("Scripts (*.txt)"));
        if (fn.isEmpty()) return;
        QFile f(fn);
        if (f.open(QIODevice::WriteOnly | QIODevice::Text)) f.write(edit_->toPlainText().toUtf8());
        scriptName_ = QFileInfo(fn).baseName();
        loadExamples();
    });
    connect(folder, &QPushButton::clicked, this, [] {
        QDir().mkpath(testsDir());
        QDesktopServices::openUrl(QUrl::fromLocalFile(testsDir()));
    });
    loadExamples();
}

void TestLoop::loadExamples()
{
    QDir().mkpath(testsDir());
    const struct { const char *name, *text; } ex[] = {{"example_boot_check", kExampleBoot}, {"example_soak_resets", kExampleSoak},
                                                     {"example_isa_reset_soak", kExampleIsaSoak},
                                                     {"example_testbus", kExampleTestbus}};
    for (const auto &e : ex) {
        QFile f(testsDir() + "/" + e.name + ".txt");
        if (!f.exists() && f.open(QIODevice::WriteOnly | QIODevice::Text)) f.write(e.text);
    }
    const QString cur = scripts_->currentText();
    scripts_->blockSignals(true);
    scripts_->clear();
    for (const QFileInfo &fi : QDir(testsDir()).entryInfoList({"*.txt"}, QDir::Files, QDir::Name))
        scripts_->addItem(fi.baseName(), fi.absoluteFilePath());
    scripts_->blockSignals(false);
    const int i = scripts_->findText(cur.isEmpty() ? "example_boot_check" : cur);
    scripts_->setCurrentIndex(i >= 0 ? i : 0);
    if (scripts_->currentIndex() >= 0) {
        QFile f(scripts_->currentData().toString());
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) { edit_->setPlainText(QString::fromUtf8(f.readAll())); scriptName_ = scripts_->currentText(); }
    }
}

// ---------------------------------------------------------------- running
void TestLoop::runScript(const QString &text, int repeats)
{
    steps_.clear();
    if (!parse(text, &steps_).isEmpty() || steps_.isEmpty()) return;
    runsWanted_ = repeats;
    runNo_ = 0;
    pass_ = fail_ = 0;
    allLog_.clear();
    table_->setRowCount(0);
    started_ = QDateTime::currentDateTime();
    running_ = true;
    runBtn_->setEnabled(false);
    stopBtn_->setEnabled(true);
    if (h_.log) h_.log("TEST", tr("Test '%1' started (%2 run(s))").arg(scriptName_).arg(repeats));
    start();
    timer_.start();
}

void TestLoop::start()
{
    clearSeen();
    runNo_++;
    pc_ = 0;
    loopStack_.clear();
    loopLeft_.clear();
    failOnTrip_ = true;
    runFailed_ = false;
    results_.clear();
    stepActive_ = false;
}

void TestLoop::stop(const QString &why)
{
    if (!running_) return;
    endRun(false, why);
    runsWanted_ = runNo_;   // no further runs
    if (running_) { running_ = false; timer_.stop(); }
}

// Observations (POST codes, serial text, beeps) accumulate from the last power / reset / sequence command, so an expect
// also sees what arrived just before it started. Trip and beep checks of a step only count what happens during it.
void TestLoop::clearSeen()
{
    post_.clear();
    for (auto &s : serial_) s.clear();
    beeps_.clear();
    beepMark_ = 0;
}

void TestLoop::beginStep()
{
    const Step &s = steps_[pc_];
    const QString a0 = s.a.value(0).toLower();
    if (s.cmd == "power" || s.cmd == "reset" || s.cmd == "sequence") clearSeen();
    tripMark_ = trips_;
    beepMark_ = beeps_.size();
    stepClock_.restart();
    stepActive_ = true;
    if (s.cmd == "power") {
        const bool already = a0 == "on" && power_ == AOP_PS_RUNNING;
        h_.power(a0 == "on" ? AOP_PWR_ON : a0 == "off" ? AOP_PWR_OFF : AOP_PWR_CYCLE);
        finishStep(true, already ? tr("already running - no new boot (use 'power cycle' or 'reset')") : QString());
    } else if (s.cmd == "sequence") {
        const QString e = h_.sequence(s.a.value(0), s.a.value(1).toLower() == "armed");
        finishStep(e.isEmpty(), e);
    } else if (s.cmd == "reset") {
        h_.reset(s.a.isEmpty() ? 200 : s.a[0].toInt());
        finishStep(true, {});
    } else if (s.cmd == "log" || s.cmd == "mark") {
        if (h_.log) h_.log(s.cmd == "mark" ? "MARK" : "TEST", s.a.join(' '));
        finishStep(true, s.a.join(' '));
    } else if (s.cmd == "allow" || s.cmd == "fail") {
        failOnTrip_ = s.cmd == "fail";
        finishStep(true, failOnTrip_ ? tr("any trip fails the run") : tr("trips allowed"));
    } else if (s.cmd == "repeat") {
        loopStack_ << pc_;
        loopLeft_ << s.a[0].toInt();
        finishStep(true, tr("%1 times").arg(s.a[0]));
    } else if (s.cmd == "end") {
        if (!loopStack_.isEmpty() && --loopLeft_.last() > 0) {
            stepActive_ = false;
            pc_ = loopStack_.last() + 1;
            return;
        }
        if (!loopStack_.isEmpty()) { loopStack_.removeLast(); loopLeft_.removeLast(); }
        stepActive_ = false;
        pc_++;
    } else if (s.cmd == "mount") {
        finishStep(false, tr("disk image mounting needs the Rev 3 floppy-controller emulation (R55)"));
    } else if (s.cmd == "type") {
        finishStep(false, tr("typing needs the keyboard emulator (R59, future job)"));
    }
}

void TestLoop::finishStep(bool pass, const QString &detail)
{
    const Step &s = steps_[pc_];
    const double ms = stepClock_.isValid() ? double(stepClock_.elapsed()) : 0;
    const QString txt = (s.cmd + " " + s.a.join(' ')).trimmed();
    results_ << Res{s.line, txt, pass ? "PASS" : "FAIL", detail, ms};
    const int r = table_->rowCount();
    table_->insertRow(r);
    auto it = [](const QString &t) { auto *i = new QTableWidgetItem(t); i->setFlags(i->flags() & ~Qt::ItemIsEditable); return i; };
    table_->setItem(r, 0, it(QString::number(s.line)));
    table_->setItem(r, 1, it(txt));
    auto *res = it(pass ? tr("PASS") : tr("FAIL"));
    res->setForeground(pass ? QColor("#3DBE5C") : QColor("#FF5C5C"));
    table_->setItem(r, 2, res);
    table_->setItem(r, 3, it(QString::number(ms, 'f', 0)));
    table_->setItem(r, 4, it(detail));
    table_->scrollToBottom();
    allLog_ << QString("run %1  line %2  %3  %4  %5 ms  %6").arg(runNo_).arg(s.line).arg(txt, pass ? "PASS" : "FAIL").arg(ms, 0, 'f', 0).arg(detail);
    stepActive_ = false;
    pc_++;
    if (!pass) endRun(false, tr("line %1: %2 - %3").arg(s.line).arg(txt, detail));
}

void TestLoop::endRun(bool pass, const QString &why)
{
    if (runFailed_ || !running_) return;
    runFailed_ = !pass;
    (pass ? pass_ : fail_)++;
    const QString msg = tr("Run %1/%2 %3%4").arg(runNo_).arg(runsWanted_).arg(pass ? tr("PASSED") : tr("FAILED"))
                            .arg(why.isEmpty() ? QString() : " - " + why);
    state_->setText(tr("%1   (total: %2 passed, %3 failed)").arg(msg).arg(pass_).arg(fail_));
    if (h_.log) h_.log("TEST", msg);
    allLog_ << msg;
    if (runNo_ < runsWanted_) { start(); return; }
    running_ = false;
    timer_.stop();
    runBtn_->setEnabled(true);
    stopBtn_->setEnabled(false);
    saveReport();
}

void TestLoop::tick()
{
    if (!running_) return;
    if (runFailed_ || pc_ >= steps_.size()) {
        if (!runFailed_) endRun(true, {});
        else if (runNo_ < runsWanted_) start();
        return;
    }
    if (!stepActive_) { beginStep(); if (!running_ || !stepActive_) return; }
    const Step &s = steps_[pc_];
    const qint64 el = stepClock_.elapsed();
    if (failOnTrip_ && trips_ > tripMark_ && !(s.cmd == "expect" && s.a[0].toLower() == "no_trip")) {
        finishStep(false, tr("trip during the step"));
        return;
    }
    if (s.cmd == "wait") { if (el >= s.a[0].toInt()) finishStep(true, {}); return; }
    if (s.cmd != "expect") return;
    const QString k = s.a[0].toLower();
    auto timeoutArg = [&](int idx, int def) { bool ok = false; const int v = s.a.value(idx).toInt(&ok); return ok ? v : def; };
    if (k == "post") {
        const int code = s.a[1].toInt(nullptr, 16), to = timeoutArg(2, 30000);
        if (post_.contains(code)) finishStep(true, tr("seen after %1 ms").arg(el));
        else if (el > to) {
            QStringList seen;
            for (int c : post_) seen << QString("%1").arg(c, 2, 16, QChar('0')).toUpper();
            finishStep(false, tr("not seen within %1 ms; last codes: %2").arg(to).arg(seen.mid(qMax(0, seen.size() - 8)).join(' ')));
        }
    } else if (k == "post_seq") {
        QVector<int> want;
        int to = 30000;
        for (int i = 1; i < s.a.size(); i++) {
            bool ok = false;
            const int v = s.a[i].toInt(&ok, 16);
            if (i == s.a.size() - 1 && s.a[i].size() > 2) { to = s.a[i].toInt(); break; }   // last arg with >2 digits = timeout
            if (ok) want << v;
        }
        int j = 0;
        for (int c : post_) if (j < want.size() && c == want[j]) j++;
        if (j == want.size()) finishStep(true, tr("all %1 codes in order").arg(want.size()));
        else if (el > to) finishStep(false, tr("%1 of %2 codes in order within %3 ms (next expected %4)").arg(j).arg(want.size()).arg(to)
                                                   .arg(QString("%1").arg(want.value(j), 2, 16, QChar('0')).toUpper()));
    } else if (k == "serial") {
        const QString text = s.a[1];
        const int to = timeoutArg(2, 30000);
        int port = -1;
        for (int p = 0; p < 5; p++) if (s.a.value(3).compare(kSerPort[p], Qt::CaseInsensitive) == 0) port = p;
        if (port < 0) for (int p = 0; p < 5; p++) if (s.a.value(2).compare(kSerPort[p], Qt::CaseInsensitive) == 0) port = p;
        bool hit = false;
        for (int p = 0; p < 5; p++) if ((port < 0 || port == p) && serial_[p].contains(text, Qt::CaseInsensitive)) hit = true;
        if (hit) finishStep(true, tr("seen after %1 ms").arg(el));
        else if (el > to) finishStep(false, tr("'%1' not seen within %2 ms").arg(text).arg(to));
    } else if (k == "beep") {
        const int to = timeoutArg(2, 30000);
        if (beeps_.contains(s.a[1].toUpper())) finishStep(true, {});
        else if (el > to) finishStep(false, tr("heard: %1").arg(beeps_.isEmpty() ? tr("nothing") : beeps_.join(", ")));
    } else if (k == "no_beep") {
        if (beeps_.size() > beepMark_) finishStep(false, tr("beeped: %1").arg(beeps_.mid(beepMark_).join(", ")));
        else if (el >= s.a[1].toInt()) finishStep(true, {});
    } else if (k == "no_trip") {
        if (trips_ > tripMark_) finishStep(false, tr("%1 trip(s)").arg(trips_ - tripMark_));
        else if (el >= s.a[1].toInt()) finishStep(true, {});
    } else if (k == "rail") {
        if (!haveRails_) { if (el > 3000) finishStep(false, tr("no rail readings")); return; }
        auto norm = [](QString x) { x = x.remove(' ').toUpper(); if (x.endsWith('V') && !x.contains("VSB")) x.chop(1); return x; };
        int r = -1;
        for (int i = 0; i < AOP_RAIL_COUNT; i++) if (norm(RailBox::railName(i)) == norm(s.a[1])) r = i;
        if (r < 0) { finishStep(false, tr("unknown rail '%1'").arg(s.a[1])); return; }
        const double lo = s.a[2].toDouble(), hi = s.a[3].toDouble(), v = rail_[r];
        finishStep(v >= lo && v <= hi, QString("%1 V").arg(v, 0, 'f', 3));
    } else if (k == "power") {
        static const QMap<QString, int> st = {{"idle", AOP_PS_IDLE}, {"running", AOP_PS_RUNNING}, {"manual", AOP_PS_MANUAL},
                                               {"pg_hold", AOP_PS_PG_HOLD}, {"tripped", AOP_PS_TRIPPED}, {"sequence", AOP_PS_SEQUENCE}, {"load_test", AOP_PS_LOAD_TEST}};
        const int want = st.value(s.a[1].toLower(), -99), to = timeoutArg(2, 10000);
        if (power_ == want) finishStep(true, tr("after %1 ms").arg(el));
        else if (el > to) finishStep(false, tr("power state %1 after %2 ms").arg(power_).arg(to));
    }
}

void TestLoop::onFrame(const Frame &f, double)
{
    auto take = [&](auto &out) {
        if (f.payload.size() < int(sizeof out)) return false;
        std::memcpy(&out, f.payload.constData(), sizeof out);
        return true;
    };
    switch (f.hdr.type) {
    case AOP_POST_CODE: { aop_post_code_t p; if (take(p)) post_ << p.value; break; }
    case AOP_SERIAL_DATA: {
        aop_serial_hdr_t h;
        if (!take(h) || h.port > 4) break;
        serial_[h.port] += QString::fromLatin1(f.payload.mid(int(sizeof h), h.count));
        if (serial_[h.port].size() > 8192) serial_[h.port] = serial_[h.port].right(4096);
        break;
    }
    case AOP_TRIP_EVENT: trips_++; break;
    case AOP_POWER_STATE: { aop_power_state_t s; if (take(s)) power_ = s.state; break; }
    case AOP_RAIL_SAMPLES: {
        aop_rail_samples_t s;
        if (take(s)) { for (int r = 0; r < AOP_RAIL_COUNT; r++) rail_[r] = s.mv[r] / 1000.0; haveRails_ = true; }
        break;
    }
    default: break;
    }
}

void TestLoop::saveReport()
{
    QDir().mkpath(reportsDir());
    const QString base = reportsDir() + "/" + started_.toString("yyyy-MM-dd_HHmmss") + "_" + scriptName_;
    QJsonArray steps;
    for (const QString &l : allLog_) steps.append(l);
    const QJsonObject o{{"script", scriptName_}, {"machine", h_.machine ? h_.machine() : QString()},
                        {"started", started_.toString(Qt::ISODate)}, {"runs", runNo_}, {"passed", pass_}, {"failed", fail_},
                        {"log", steps}, {"script_text", edit_->toPlainText()}};
    QFile j(base + ".json");
    if (j.open(QIODevice::WriteOnly)) j.write(QJsonDocument(o).toJson());
    QFile hfile(base + ".html");
    if (hfile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream t(&hfile);
        t << "<!doctype html><meta charset=utf-8><title>" << scriptName_.toHtmlEscaped() << "</title>"
          << "<style>body{font-family:sans-serif}pre{background:#f4f4f4;padding:8px}.f{color:#c00}.p{color:#1a7f37}</style>"
          << "<h2>Test '" << scriptName_.toHtmlEscaped() << "' - " << started_.toString("yyyy-MM-dd HH:mm") << "</h2>"
          << "<p>Machine: " << (h_.machine ? h_.machine().toHtmlEscaped() : QString()) << "<br>Runs: " << runNo_
          << ", <span class=p>passed " << pass_ << "</span>, <span class=f>failed " << fail_ << "</span></p><pre>";
        for (const QString &l : allLog_) t << l.toHtmlEscaped() << "\n";
        t << "</pre><h3>Script</h3><pre>" << edit_->toPlainText().toHtmlEscaped() << "</pre>";
    }
    if (h_.log) h_.log("TEST", tr("Report saved: %1.html").arg(QDir::toNativeSeparators(base)));
}
