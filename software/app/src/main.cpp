#include <QApplication>
#include <QIcon>
#include <QPalette>
#include <QStyleFactory>
#include <QScreen>
#include <QTimer>
#include <QSettings>
#include <QTabWidget>
#include <QPushButton>
#include <QCheckBox>
#include <QDir>
#include <QThread>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QSplitter>
#include <QTableWidget>
#include <QTranslator>
#include "mainwindow.h"
#include "postlib.h"
#include "protdlg.h"
#include "radiopanel.h"
#include "ripplepanel.h"
#include "capturepanel.h"
#include "screenpanel.h"
#include <cstddef>
#include <cstdio>
#include <cstring>

// English wording of yes / no in the whole GUI (user 2026-12-22, decision 60): yes = "nah yeah", no = "yeah nah".
// This covers the standard dialog buttons; the Y and N keys still work.
class YeahNah : public QTranslator {
public:
    using QTranslator::QTranslator;
    bool isEmpty() const override { return false; }
    QString translate(const char *context, const char *source, const char *, int) const override
    {
        if (qstrcmp(context, "QPlatformTheme")) return {};
        if (!qstrcmp(source, "&Yes")) return QStringLiteral("Nah &yeah");
        if (!qstrcmp(source, "&No")) return QStringLiteral("Yeah &nah");
        if (!qstrcmp(source, "Yes to &All")) return QStringLiteral("Nah yeah to &all");
        if (!qstrcmp(source, "N&o to All")) return QStringLiteral("Yeah nah t&o all");
        return {};
    }
};

// Dark instrument-style theme (REQUESTS R29). Colours are tokens here so a light theme can be added later.
static void applyTheme(QApplication &app)
{
    app.setStyle(QStyleFactory::create("Fusion"));
    QPalette p;
    const QColor bg(0x17, 0x19, 0x1D), panel(0x1F, 0x22, 0x27), base(0x14, 0x16, 0x1A), text(0xE6, 0xE8, 0xEB),
        muted(0x8A, 0x90, 0x99), accent(0x3D, 0x8B, 0xFD);
    p.setColor(QPalette::Window, bg);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, base);
    p.setColor(QPalette::AlternateBase, panel);
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::Button, panel);
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::Highlight, accent);
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::ToolTipBase, panel);
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::PlaceholderText, muted);
    p.setColor(QPalette::Mid, QColor(0x3A, 0x3F, 0x47));
    p.setColor(QPalette::Midlight, QColor(0x2C, 0x30, 0x36));
    p.setColor(QPalette::Disabled, QPalette::Text, muted);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, muted);
    app.setPalette(p);
    app.setStyleSheet(R"(
        QWidget { font-size: 13px; }
        QFrame#card { background:#1F2227; border:1px solid #2C3036; border-radius:8px; }
        QLabel#cardTitle { color:#8A9099; font-size:11px; font-weight:bold; letter-spacing:1px; }
        QLabel#muted { color:#8A9099; }
        QLabel#postBig { font-family:Consolas,'DejaVu Sans Mono',monospace; font-size:88px; font-weight:bold;
                         color:#FFC94D; background:#14161A; border-radius:6px; padding:4px; }
        QLabel#postDesc { font-size:15px; color:#E6E8EB; min-height:22px; }
        QLabel#state { font-size:18px; font-weight:bold; padding:8px; border-radius:6px; background:#2A2D33; }
        QLabel#state[level="good"] { background:#1E5631; color:#E8FFE8; }
        QLabel#state[level="bad"]  { background:#8B1A1A; color:#FFE8E8; }
        QLabel#state[level="busy"] { background:#7A5A00; color:#FFF4D0; }
        QLabel#state[level="idle"] { background:#2A2D33; color:#C9CDD2; }
        QLabel#vital { font-size:15px; font-weight:bold; }
        QLabel#chip { border-radius:10px; padding:3px 10px; margin-left:6px; background:#2A2D33; color:#8A9099; }
        QLabel#chip[state="ok"]   { background:#1E5631; color:#E8FFE8; }
        QLabel#chip[state="warn"] { background:#7A5A00; color:#FFF4D0; }
        QLabel#chip[state="bad"]  { background:#8B1A1A; color:#FFE8E8; }
        QPushButton, QToolButton { background:#2A2E35; border:1px solid #3A3F47; border-radius:5px; padding:5px 10px; }
        QPushButton:hover, QToolButton:hover { background:#333842; }
        QPushButton:pressed, QToolButton:pressed { background:#22252B; }
        QPushButton#primary, QPushButton#go { background:#245C9E; border-color:#3D8BFD; color:white; font-weight:bold; }
        QPushButton#go:hover, QPushButton#primary:hover { background:#2C6CB8; }
        QPushButton#arm { background:#5A4300; border-color:#B07800; color:#FFE9A8; font-weight:bold; }
        QPushButton#arm[armed="true"] { background:#C98A00; color:black; }
        QPushButton#estop { background:#C62828; border:2px solid #FF6659; color:white; font-size:22px; font-weight:bold;
                            border-radius:10px; }
        QPushButton#estop:hover { background:#D84343; }
        QPushButton#estop:pressed { background:#8E0000; }
        QToolButton#railToggle { font-weight:bold; }
        QToolButton#railToggle:checked { background:#245C9E; border-color:#3D8BFD; color:white; }
        QToolButton#railToggle[live="true"] { border:2px solid #4CAF50; }
        QTableWidget { gridline-color:#2C3036; background:#14161A; border:none; }
        QHeaderView::section { background:#1F2227; color:#8A9099; border:none; border-bottom:1px solid #2C3036; padding:4px; }
        QTabWidget::pane { border:1px solid #2C3036; border-radius:6px; top:-1px; }
        QTabBar::tab { background:#1F2227; color:#8A9099; padding:7px 14px; border-top-left-radius:6px; border-top-right-radius:6px; }
        QTabBar::tab:selected { background:#2A2E35; color:#E6E8EB; }
        QToolBar { background:#1B1E22; border-bottom:1px solid #2C3036; spacing:6px; padding:4px; }
        QStatusBar { background:#1B1E22; color:#C9CDD2; }
        QComboBox { background:#2A2E35; border:1px solid #3A3F47; border-radius:5px; padding:4px 8px; }
        QPlainTextEdit { font-family:Consolas,'DejaVu Sans Mono',monospace; background:#14161A; }
        QSplitter::handle { background:#17191D; width:4px; }
    )");
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName("ATX OVP");
    QApplication::setApplicationName("ATX OVP Diagnostic");   // keep: settings + %APPDATA% folder (ROM images) use it
    QApplication::setApplicationDisplayName("ISA Debug Card");   // user 2026-12-05
    QApplication::setWindowIcon(QIcon(":/isadebug.png"));
    YeahNah wording(&app);
    app.installTranslator(&wording);
    applyTheme(app);
    if (qEnvironmentVariableIsSet("ATXOVP_SCREENSHOT_CUSTOM"))   // R48 check: preselect custom plot inputs
        QSettings().setValue("graph/custom", qEnvironmentVariable("ATXOVP_SCREENSHOT_CUSTOM").split('|'));
    if (qEnvironmentVariableIsSet("ATXOVP_TEST_EXTRACT")) {   // R54 check: draft table from a text PDF -> stdout
        int n = 0;
        const QString csv = PostLibrary::extractDraft(qEnvironmentVariable("ATXOVP_TEST_EXTRACT"), &n);
        printf("%d lines\n%s", n, csv.toUtf8().constData());
        return 0;
    }
    if (qEnvironmentVariableIsSet("ATXOVP_TEST_KBD")) return RadioPanel::selfTest();
    // Test hook: sense rev 15 scaling (against fw-sense/src/board.h) and the load test through the simulator
    if (qEnvironmentVariableIsSet("ATXOVP_TEST_SENSE")) {
        SimLink link;
        ProtectionDialog dlg;
        RipplePanel pan;
        aop_thresholds_t thr{};
        int keepState = -1;
        QString now;
        QObject::connect(&link, &Link::frameReceived, &app, [&](const Frame &f) {
            dlg.onFrame(f);
            pan.onFrame(f);
            if (f.hdr.type == AOP_THRESHOLDS) std::memcpy(&thr, f.payload.constData(), sizeof thr);
            if (f.hdr.type == AOP_THRESHOLDS && f.payload.size() >= int(sizeof(aop_thresholds2_t))) keepState = uint8_t(f.payload[int(offsetof(aop_thresholds2_t, state))]);
        });
        dlg.setLink(&link);
        pan.setLink(&link);
        link.open();
        for (auto *b : dlg.findChildren<QPushButton *>()) if (b->text() == "Send to board") { b->click(); std::printf("sent\n"); }   // default values (thresholds and crowbar tabs)
        pan.startLoadTest();
        QTimer::singleShot(1500, &app, [&] {
            const uint16_t want[6] = {2200, 2875, 2469, 1350, 1500, 1500};
            bool ok = true;
            for (int i = 0; i < 6; i++) { std::printf("threshold %d: %u mV, firmware default %u\n", i, thr.comp_mv[i], want[i]); ok &= thr.comp_mv[i] == want[i]; }
            // Option "keep after a restart": box, request and answer, then an answer from firmware without it
            auto *keep = dlg.findChild<QCheckBox *>("keepThresholds");
            QPushButton *send = nullptr;
            for (auto *b : keep->parentWidget()->findChildren<QPushButton *>()) if (b->text() == "Send to board") send = b;   // same tab as the box
            const auto settle = [] { for (int i = 0; i < 20; i++) { QApplication::processEvents(); QThread::msleep(5); } };
            const bool k0 = keep && keep->isEnabled() && !keep->isChecked();
            keep->setChecked(true); keepState = -1; send->click(); settle();
            const bool k1 = keepState == (AOP_THS_VALID | AOP_THS_KEEP | AOP_THS_MATCH) && keep->isChecked();
            keep->setChecked(false); keepState = -1; send->click(); settle();
            const bool k2 = keepState == AOP_THS_VALID && !keep->isChecked();
            Frame old;
            old.hdr.src = AOP_NODE_SENSE; old.hdr.type = AOP_THRESHOLDS;
            old.payload = QByteArray(reinterpret_cast<const char *>(want), sizeof want);
            dlg.onFrame(old);
            const bool k3 = !keep->isEnabled() && !keep->isChecked();
            std::printf("keep option: off at first %d, stored %d, forgotten %d, older firmware %d (last answer %02X)\n", k0, k1, k2, k3, unsigned(keepState));
            ok &= k0 && k1 && k2 && k3;
            const QString t = pan.resultText();
            std::printf("%s\n", t.toUtf8().constData());
            ok &= t.count("source resistance") == 3;
            aop_sense_status_t st{};
            st.parts = AOP_SPART_EXP | AOP_SPART_EXP2 | AOP_SPART_INA;
            st.flags = AOP_SSF_VALID;
            ok &= MainWindow::senseWarnings(st).isEmpty();
            st.flags |= AOP_SSF_PSU_BAD;
            std::printf("%s\n", MainWindow::senseWarnings(st).join(" | ").toUtf8().constData());
            ok &= MainWindow::senseWarnings(st).join("").contains("minimum load", Qt::CaseInsensitive);
            st.flags = AOP_SSF_VALID | AOP_SSF_THR_BAD;
            ok &= MainWindow::senseWarnings(st).join("").contains("trip points", Qt::CaseInsensitive);
            ok &= ProtectionDialog::scaleFor(1).ocPinPerA == 200.0;   // Rev A boards keep their own scale
            std::printf("sense test: %s\n", ok ? "ok" : "FAIL");
            std::fflush(stdout);
            QApplication::exit(ok ? 0 : 1);
        });
        return app.exec();
    }
    if (qEnvironmentVariableIsSet("ATXOVP_SCREENSHOT_LIB")) PostLibrary::setFolder(qEnvironmentVariable("ATXOVP_SCREENSHOT_LIB"));
    MainWindow w;
    if (qEnvironmentVariableIsSet("ATXOVP_SCREENSHOT_SIZE")) {   // e.g. 1280x720 to check small screens
        const QStringList wh = qEnvironmentVariable("ATXOVP_SCREENSHOT_SIZE").split('x');
        if (wh.size() == 2) w.resize(wh[0].toInt(), wh[1].toInt());
    }
    w.show();
    if (qEnvironmentVariableIsSet("ATXOVP_TEST_SCRIPT")) {   // headless test loop (R56), source = simulator by default
        const int runs = qEnvironmentVariableIntValue("ATXOVP_TEST_RUNS") ? qEnvironmentVariableIntValue("ATXOVP_TEST_RUNS") : 1;
        QTimer::singleShot(300, &w, [&w, runs] { w.runTestHeadless(qEnvironmentVariable("ATXOVP_TEST_SCRIPT"), runs); });
        return app.exec();
    }
    // Test hook: the simulated PC's screen must arrive in the Screen window (prints it, exit code 1 if not)
    if (qEnvironmentVariableIsSet("ATXOVP_TEST_SCREEN")) {
        QTimer::singleShot(300, &w, [&w] {
            w.findChild<QSplitter *>("mainSplit")->setSizes({0, 1200, 320});   // a saved layout with the POST boxes closed
            w.findChild<QSplitter *>("postSplit")->setSizes({0, 800});
            for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == "Connect") b->click();
        });
        QTimer::singleShot(800, &w, [&w] {
            for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == "Power ON") b->click();
        });
        // Wait for the DOS prompt, then check the page; the window must have opened by itself
        auto *poll = new QTimer(&w);
        QObject::connect(poll, &QTimer::timeout, &w, [&w, n = 0]() mutable {
            auto *s = w.findChild<ScreenPanel *>();
            const QStringList l = s->text().split('\n');
            const bool ready = l.size() == 26 && l[22] == "A:\\>";
            if (!ready && ++n < 125) return;
            const QString pic = qEnvironmentVariable("ATXOVP_TEST_SCREEN");
            // POST codes: all of them in the log, each with a meaning, the big one in full view, and the last one under the screen
            auto *log = w.findChild<QTableWidget *>("postLog");
            auto *big = w.findChild<QLabel *>("postBig"), *desc = w.findChild<QLabel *>("postDesc");
            int codes = 0, bare = 0;
            for (int r = 0; r < log->rowCount(); r++) {
                if (!log->item(r, 2) || log->item(r, 2)->text().size() != 2) continue;   // a beep line
                codes++;
                bare += !log->item(r, 3) || log->item(r, 3)->text().isEmpty();
            }
            bool under = false;
            for (auto *l : s->findChildren<QLabel *>()) under |= l->text().contains(desc->text().toHtmlEscaped());
            bool bios = false;
            for (auto *l : w.findChildren<QLabel *>()) if (l->property("role") == "biosGuess") bios = l->text().contains("BIOS detected: SIMULATED BIOS v1.00") && l->text().contains("100 %");
            const bool post = bios && codes == 41 && !bare && big->text() == "00" && desc->text() == "POST finished, starting DOS" && under &&
                              big->visibleRegion().boundingRect().height() >= 95 && big->visibleRegion().boundingRect().width() >= 150;
            const QRect room = w.screen()->availableGeometry();
            const bool fits = room.contains(w.frameGeometry());
            std::printf("window %d x %d (at least %d x %d) on %d x %d, scale %.2f: %s\n", w.width(), w.height(), w.minimumSizeHint().width(), w.minimumSizeHint().height(),
                        room.width(), room.height(), w.devicePixelRatioF(), fits ? "fits" : "TOO BIG");
            std::printf("POST codes: %d, without meaning %d, big code %s in %d x %d, log %d wide, BIOS detected %d: %s\n", codes, bare, qPrintable(big->text()),
                        big->visibleRegion().boundingRect().width(), big->visibleRegion().boundingRect().height(), log->width(), bios, post ? "ok" : "FAIL");
            // Tables for real BIOSes beside the program, if this copy has them: makers, codes, beeps
            bool tables = true;
            const QString lib = QCoreApplication::applicationDirPath() + "/post-codes";
            if (QDir(lib).exists()) {
                QStringList got;
                for (const PostRef &r : PostLibrary::scan(lib)) {
                    got << QString("%1 %2+%3").arg(r.vendor).arg(r.codes.size()).arg(r.beepCodes.size());
                    for (const auto &m : r.codes) tables &= !m.first.isEmpty();
                }
                for (const char *v : {"Award", "AMI", "Phoenix", "IBM"}) tables &= !got.filter(QString(v) + " ").isEmpty();
                std::printf("code tables (codes+beeps): %s: %s\n", qPrintable(got.join(", ")), tables ? "ok" : "FAIL");
            }
            const bool ok = ready && post && tables && s->isVisible() && s->windowTitle().startsWith("SIMULATED") && l[0].endsWith("SIMULATED PC  BIOS v1.00") &&
                            l[3] == QString::fromUtf16(u"  \u2551 Memory   \u2551 65536K \u2551") && l[12] == "A:\\>dir" && l[24].isEmpty();
            if (pic.endsWith(".png")) { s->resize(980, 800); s->grab().save(pic); }
            std::printf("%s\nscreen test: %s\n", l.join('\n').toUtf8().constData(), ok ? "ok" : "FAIL");
            std::fflush(stdout);
            QApplication::exit(ok ? 0 : 1);
        });
        poll->start(200);
        return app.exec();
    }
    // Test hook: fast capture window with the simulated card; stops at POST code 0Dh. A .png name saves a picture of it
    if (qEnvironmentVariableIsSet("ATXOVP_TEST_CAPTURE")) {
        auto *c = w.findChild<CapturePanel *>();
        c->show();
        for (auto *b : c->findChildren<QComboBox *>()) if (b->findText("Simulated card") >= 0) b->setCurrentIndex(b->findText("Simulated card"));
        for (auto *b : c->findChildren<QCheckBox *>()) if (b->text() == "Line changes" || b->text() == "Stop at address") b->setChecked(true);
        for (auto *e : c->findChildren<QLineEdit *>()) if (e->text() == "80") e->setText("3DA");       // a port that is read all the time
        c->start();
        QTimer::singleShot(3000, &w, [c] {
            const QString pic = qEnvironmentVariable("ATXOVP_TEST_CAPTURE");
            if (pic.endsWith(".png")) c->grab().save(pic);
            CapStore &s = c->store();
            const bool ok = !c->running() && s.frozen && s.cyc.end() == s.hit + 1001 && s.cyc.at(s.hit).addr == 0x3DA && s.st.end() >= 3 * s.cyc.end() &&
                            s.lost == 0 && c->listed() == int(s.cyc.end());
            std::printf("%llu cycles, %d listed\nfast capture window test: %s\n", static_cast<unsigned long long>(s.cyc.end()), c->listed(), ok ? "ok" : "FAIL");
            std::fflush(stdout);
            QApplication::exit(ok ? 0 : 1);
        });
        return app.exec();
    }
    // Test hook for screenshot reviews: ATXOVP_SCREENSHOT=<file.png> connects the simulator, powers on,
    // waits ATXOVP_SCREENSHOT_MS (default 6000) and saves the window.
    const QString shot = qEnvironmentVariable("ATXOVP_SCREENSHOT");
    if (!shot.isEmpty()) {
        const int ms = qEnvironmentVariableIntValue("ATXOVP_SCREENSHOT_MS") ? qEnvironmentVariableIntValue("ATXOVP_SCREENSHOT_MS") : 6000;
        QTimer::singleShot(300, &w, [&w] {
            for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == "Connect") b->click();
        });
        QTimer::singleShot(800, &w, [&w] {
            for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == "Power ON") b->click();
        });
        const bool la = qEnvironmentVariableIsSet("ATXOVP_SCREENSHOT_LA");   // grab the logic analyser instead
        if (qEnvironmentVariableIsSet("ATXOVP_SCREENSHOT_LIB"))
            QTimer::singleShot(1500, &w, [&w] {
                for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == "Code library...") b->click();
            });
        const int bt = qEnvironmentVariableIntValue("ATXOVP_SCREENSHOT_BT");
        if (qEnvironmentVariableIsSet("ATXOVP_SCREENSHOT_TAB"))   // show a named centre tab before the grab
            QTimer::singleShot(ms - 300, &w, [&w] {
                const QString name = qEnvironmentVariable("ATXOVP_SCREENSHOT_TAB");
                for (auto *t : w.findChildren<QTabWidget *>())
                    for (int i = 0; i < t->count(); i++) if (t->tabText(i) == name) t->setCurrentIndex(i);
            });
        if (qEnvironmentVariableIsSet("ATXOVP_SCREENSHOT_RIPPLE"))   // R53 check
            QTimer::singleShot(ms - 1500, &w, [&w] {
                for (auto *t : w.findChildren<QTabWidget *>())
                    for (int i = 0; i < t->count(); i++) if (t->tabText(i) == "Ripple") t->setCurrentIndex(i);
                for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == "Measure ripple") b->click();
            });
        if (qEnvironmentVariableIsSet("ATXOVP_SCREENSHOT_RUNS")) {   // R47 check: two warm resets, side-by-side tab
            for (int k : {ms / 3, 2 * ms / 3})
                QTimer::singleShot(k, &w, [&w] {
                    for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == "Warm reset PC") b->click();
                });
            QTimer::singleShot(ms - 300, &w, [&w] {
                for (auto *t : w.findChildren<QTabWidget *>())
                    for (int i = 0; i < t->count(); i++) if (t->tabText(i) == "Side by side") t->setCurrentIndex(i);
            });
        }  // grab the board test (1-4 = tab)
        if (bt) {
            QTimer::singleShot(1000, &w, [&w, bt] {
                for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == "Board test") b->click();
                for (auto *top : QApplication::topLevelWidgets())
                    if (top->isVisible() && top->windowTitle().startsWith("Board test")) {
                        for (auto *t : top->findChildren<QTabWidget *>()) t->setCurrentIndex(bt - 1);
                        for (auto *b : top->findChildren<QPushButton *>()) if (b->text() == "Run bench sequence") b->click();
                        if (bt == 4) for (auto *b : top->findChildren<QPushButton *>()) if (b->text() == "Start stream") b->click();
                    }
            });
        }
        if (la) {
            QTimer::singleShot(ms - 2500, &w, [&w] {
                for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == "Logic analyser") b->click();
            });
            QTimer::singleShot(ms - 2400, &w, [] {
                for (auto *top : QApplication::topLevelWidgets())
                    if (top->isVisible() && top->windowTitle().startsWith("Logic"))
                        for (auto *b : top->findChildren<QPushButton *>()) if (b->text() == "Run") b->click();
            });
        }
        QTimer::singleShot(ms, &w, [&w, shot, la] {
            QWidget *target = &w;
            for (auto *top : QApplication::topLevelWidgets())
                if (top->isVisible() && (top->windowTitle().startsWith(la ? "Logic" : "Board test") ||
                                         top->windowTitle().startsWith("POST code library"))) target = top;
            target->grab().save(shot);
            QApplication::quit();
        });
    }
    return app.exec();
}
