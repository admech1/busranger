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
#include <QTemporaryDir>
#include <QFileInfo>
#include <QDoubleSpinBox>
#include <QThread>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QSplitter>
#include <QTableWidget>
#include <QTranslator>
#include "mainwindow.h"
#include "workspace.h"
#include "biostools.h"
#include "slotcom.h"
#include "mousecapture.h"
#include "cardpanels.h"
#include <QMouseEvent>
#include <QTcpSocket>
#include <QProcessEnvironment>
#include <QSettings>
#include "diskpanels.h"
#include "postlib.h"
#include "protdlg.h"
#include "radiopanel.h"
#include "ripplepanel.h"
#include "capturepanel.h"
#include "screenpanel.h"
#include "simulator.h"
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
        QPushButton#go:disabled, QPushButton#primary:disabled { background:#22262C; border-color:#33383F; color:#6B717A; }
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
        QSplitter::handle:hover { background:#2C3036; }
        QScrollBar:vertical { background:transparent; width:10px; margin:0; }
        QScrollBar:horizontal { background:transparent; height:10px; margin:0; }
        QScrollBar::handle { background:#3A3F47; border-radius:4px; margin:2px; }
        QScrollBar::handle:vertical { min-height:28px; }
        QScrollBar::handle:horizontal { min-width:28px; }
        QScrollBar::handle:hover { background:#5A616C; }
        QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { background:none; border:none; width:0; height:0; }
        QTreeWidget { background:#14161A; border:1px solid #2C3036; border-radius:6px; }
        QFrame#side { background:#1B1E22; border-right:1px solid #2C3036; }
        QScrollArea#sideScroll, QWidget#sideList { background:transparent; }
        QToolButton#segment { border-radius:0; padding:7px 6px; color:#8A9099; }
        QToolButton#segment:checked { background:#245C9E; border-color:#3D8BFD; color:white; font-weight:bold; }
        QToolButton#sideGroup { background:transparent; border:none; color:#8A9099; font-size:11px; font-weight:bold; text-align:left; padding:3px 0 1px 0; }
        QToolButton#sideGroup:hover { color:#E6E8EB; }
        QPushButton#sideName { background:transparent; border:none; font-weight:normal; border-radius:5px; text-align:left; padding:2px 6px; color:#C9CDD2; }
        QPushButton#sideName[later="true"] { color:#7E858E; }
        QPushButton#sideName:hover { background:#2A2E35; }
        QPushButton#sideName[on="true"] { color:white; background:#24303F; }
        QFrame#panel { background:#1F2227; border:1px solid #2C3036; border-radius:8px; }
        QFrame#panel[target="true"] { border:2px solid #3D8BFD; }
        QFrame#panel QScrollArea, QFrame#panel QScrollArea > QWidget > QWidget { background:transparent; }
        QFrame#panelBar { border-bottom:1px solid #2C3036; }
        QLabel#panelName { font-weight:bold; }
        QLabel#panelBadge { background:#7A5A00; color:#FFF4D0; border-radius:4px; padding:1px 6px; font-size:11px; font-weight:bold; }
        QToolButton#panelButton { background:transparent; border:none; color:#8A9099; padding:3px 7px; }
        QToolButton#panelButton:hover { background:#333842; color:white; }
        QLabel#empty { color:#8A9099; font-size:16px; }
        QLabel#notice { background:#3A2F10; color:#FFE9A8; border-radius:6px; padding:8px; }
        QLabel#pcState { color:#C9CDD2; font-weight:bold; padding-right:8px; }
        QPushButton#drive { text-align:left; padding:8px 12px; }
        QPushButton#drive:checked { border:2px solid #3D8BFD; background:#24303F; }
        QPushButton#estopSmall { background:#C62828; border:1px solid #FF6659; color:white; font-weight:bold; padding:6px 14px; }
        QPushButton#estopSmall:hover { background:#D84343; }
        QCheckBox::indicator { width:14px; height:14px; border:1px solid #5A616C; border-radius:3px; background:#14161A; }
        QCheckBox::indicator:checked { background:#3D8BFD; border-color:#3D8BFD; image:url(:/tick.png); }
        QCheckBox::indicator:disabled { border-color:#33383F; background:#1F2227; }
    )");
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName("ATX OVP");
    bool test = false;                                 // tests: settings of their own, empty at the start
    for (const QString &k : QProcessEnvironment::systemEnvironment().keys()) test = test || k.startsWith("ATXOVP_TEST_");
    QApplication::setApplicationName(test ? "ATX OVP Diagnostic-test" : "ATX OVP Diagnostic");   // keep: settings + %APPDATA% folder (ROM images) use it
    if (test) QSettings().clear();
    QApplication::setApplicationDisplayName("BUSRANGER");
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
            {   // Temperature limits through the dialog, the sensors' text, then a real shutdown in the simulator
                QByteArray sensors;
                aop_temp_limits_t lim{};
                int trips = 0;
                auto c = QObject::connect(&link, &Link::frameReceived, &app, [&](const Frame &f) {
                    if (f.hdr.type == AOP_TEMP_SENSORS) sensors = f.payload;
                    if (f.hdr.type == AOP_TEMP_LIMITS) std::memcpy(&lim, f.payload.constData(), sizeof lim);
                    if (f.hdr.type == AOP_TRIP_EVENT) { aop_trip_event_t e; std::memcpy(&e, f.payload.constData(), sizeof e); trips += e.cause == 10; }
                });
                QPushButton *sl = nullptr;
                for (auto *b : dlg.findChildren<QPushButton *>()) if (b->text() == "Send limits") sl = b;
                auto *tb = dlg.findChild<QDoubleSpinBox *>("limitBoard"), *tp = dlg.findChild<QDoubleSpinBox *>("limitProbe");
                auto *on = dlg.findChild<QCheckBox *>("limitProbeOn");
                const bool t0 = !sl->isEnabled();
                dlg.readAll(); settle();
                const bool t1 = sl->isEnabled() && tb->value() == 95.0 && tp->value() == 85.0 && on->isChecked();
                tb->setValue(70); on->setChecked(false); sl->click(); settle();
                const bool t2 = lim.board_c10 == 700 && lim.probe_c10 == AOP_TEMP_NONE && (lim.state & AOP_TLS_STORED) && !tp->isEnabled();
                on->setChecked(true); tp->setValue(60.5); sl->click(); settle();
                const bool t3 = lim.probe_c10 == 605;
                tb->setRange(0, 200); tb->setValue(120); sl->click(); settle();
                const bool t4 = (lim.state & AOP_TLS_REFUSED) && lim.board_c10 == 700;
                for (int i = 0; i < 20 && sensors.isEmpty(); i++) settle();
                const QString txt = MainWindow::probeText(sensors, 60);
                std::printf("%s\n", txt.toUtf8().constData());
                const bool t5 = txt.contains("28-0316a2794bff") && txt.contains("28-00000c5d901c") && txt.contains("60.5");
                aop_temp_sensors_t h{};
                h.status = AOP_TS_LINE_LOW | AOP_TS_PARASITE; h.count = 1; h.lim.state = AOP_TLS_VALID | AOP_TLS_BAD; h.lim.board_c10 = 950; h.lim.probe_c10 = 850;
                aop_temp_sensor_t s{}; s.flags = AOP_TSF_LOST; s.c10 = AOP_TEMP_NONE;
                const QString bad = MainWindow::probeText(QByteArray(reinterpret_cast<const char *>(&h), sizeof h) + QByteArray(reinterpret_cast<const char *>(&s), sizeof s), 60);
                const bool t6 = bad.contains("NOT ANSWERING") && bad.contains("stuck low") && bad.contains("three wires") && bad.contains("LIMITS LOST");
                aop_temp_limits_t low{}; low.cmd = 1; low.board_c10 = 950; low.probe_c10 = 300;
                link.send(AOP_NODE_SENSE, AOP_TEMP_LIMITS, &low, sizeof low);
                const uint8_t pwr = AOP_PWR_ON;
                link.send(AOP_NODE_SENSE, AOP_POWER_CMD, &pwr, 1);
                for (int i = 0; i < 120 && !trips; i++) settle();
                // The option: a lost sensor only warns, then switches the PC off
                auto *lo = dlg.findChild<QCheckBox *>("limitLostOff");
                const bool l0 = lo->isEnabled() && !lo->isChecked() && !(lim.options & AOP_TLO_LOST_OFF);
                tb->setRange(40, 95); tb->setValue(95); tp->setValue(85); sl->click(); settle();
                link.sim()->setSensorLost(true);
                link.send(AOP_NODE_SENSE, AOP_POWER_CMD, &pwr, 1);
                for (int i = 0; i < 60; i++) settle();
                const bool l1 = trips == 1;
                aop_temp_limits_t lo1{}; lo1.cmd = 1; lo1.board_c10 = 950; lo1.probe_c10 = 850; lo1.options = AOP_TLO_SET | AOP_TLO_LOST_OFF;
                link.send(AOP_NODE_SENSE, AOP_TEMP_LIMITS, &lo1, sizeof lo1);
                for (int i = 0; i < 60 && trips < 2; i++) settle();
                const bool l2 = trips == 2 && lo->isChecked() && ProtectionDialog::limitText(lim).contains("stops answering");
                link.sim()->setSensorLost(false);
                for (int i = 0; i < 30; i++) settle();
                lo->setChecked(false); sl->click(); settle();
                const bool lostOk = l0 && l1 && l2 && !(lim.options & AOP_TLO_LOST_OFF);
                std::printf("lost sensor: %d %d %d, option %d\n", l0, l1, l2, lim.options);
                trips--;
                std::printf("temperature: %d %d %d %d %d %d %d, shutdowns %d\n", t0, t1, t2, t3, t4, t5, t6, trips);
                ok &= t0 && t1 && t2 && t3 && t4 && t5 && t6 && trips == 1 && lostOk;
                QObject::disconnect(c);
            }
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
    // Test hook: panels in every arrangement, disk images through the panels, and the simulated PC reading its floppy (exit code 1 if not)
    if (qEnvironmentVariableIsSet("ATXOVP_TEST_UI")) {
        static int bad = 0;
        static const auto check = [](const char *what, bool ok) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); std::fflush(stdout); bad += !ok; };
        auto *ws = w.findChild<Workspace *>();
        auto *fp = w.findChild<FloppyPanel *>();
        auto *hp = w.findChild<HddPanel *>();
        auto *srv = w.findChild<DiskServer *>();
        auto *hs = w.findChild<HddServer *>();
        auto *com = w.findChild<SlotCom *>();
        auto *re = w.findChild<RomEmu *>();
        auto *mc = w.findChild<MouseCapture *>();
        auto *su = w.findChild<StartUp *>();
        auto *sock = new QTcpSocket(&w);
        auto *dbg = w.findChild<FloppyDebug *>();
        static QTemporaryDir dir;
        fp->box()->quiet = hp->box()->quiet = true;
        const auto inMain = [&w](Panel *p) { return p->window() == &w && p->isVisible(); };
        QTimer::singleShot(300, &w, [=, &w] {
            // ---- panels
            const QStringList all = ws->ids();
            const QSize before = w.size();
            ws->setTabs(false);
            for (int n = 0; n <= all.size(); n++) {
                ws->applyLayout(all.mid(0, n));
                QApplication::processEvents();
                int seen = 0;
                for (const QString &id : all) seen += inMain(ws->panel(id));
                if (w.size() != before) { check(qPrintable(QString("window size with %1 panels: %2 x %3, was %4 x %5").arg(n).arg(w.width()).arg(w.height()).arg(before.width()).arg(before.height())), false); break; }
                if (seen != n) check(qPrintable(QString("side by side with %1 panels shows %2").arg(n).arg(seen)), false);
            }
            check("side by side: every number of panels, the window keeps its size", w.size() == before);
            ws->setTabs(true);
            for (const QString &id : all) {
                ws->show(id);
                int seen = 0;
                for (const QString &x : all) seen += inMain(ws->panel(x));
                if (seen != 1 || !inMain(ws->panel(id))) check(qPrintable("tab " + id), false);
            }
            check("tabs: one at a time", w.size() == before);
            ws->applyLayout({"screen", "floppy", "hdd"});
            ws->setOwnWindow("floppy", true);
            ws->setOwnWindow("hdd", true);
            check("floppy and hard disk in their own windows", ws->panel("floppy")->isWindow() && ws->panel("floppy")->isVisible() && ws->panel("hdd")->isWindow() && ws->panel("hdd")->isVisible() && inMain(ws->panel("screen")));
            ws->setTabs(false);
            check("they stay open when the main window changes", ws->panel("floppy")->isVisible() && ws->panel("hdd")->isVisible());
            ws->panel("floppy")->close();
            for (int i = 0; i < 50 && ws->isOpen("floppy"); i++) { QThread::msleep(10); QApplication::processEvents(); }   // Windows closes it a moment later
            check("closing the window closes the panel", !ws->isOpen("floppy") && ws->isOpen("hdd"));
            ws->setOwnWindow("hdd", false);
            ws->show("floppy");
            check("back in the main window", inMain(ws->panel("hdd")) && inMain(ws->panel("floppy")));
            emit ws->panel("screen")->maxWanted();
            check("one panel large", inMain(ws->panel("screen")) && !ws->panel("hdd")->isVisible());
            emit ws->panel("screen")->maxWanted();
            emit ws->panel("screen")->dropped("hdd");
            check("two panels change places", ws->openPanels() == QStringList({"hdd", "screen", "floppy"}) && inMain(ws->panel("hdd")));
            for (const QString &p : ws->presets()) { ws->applyPreset(p); if (ws->openPanels().isEmpty()) check(qPrintable("layout " + p), false); }
            check("ready-made layouts", true);
            // ---- images
            QDir(dir.path()).mkpath("in/SUB");
            const auto put = [](const QString &n, int len) { QFile f(dir.path() + "/" + n); if (f.open(QIODevice::WriteOnly)) f.write(QByteArray(len, 'x').replace(0, n.size(), n.toLatin1())); };
            const auto get = [](const QString &n) { QFile f(dir.path() + "/" + n); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
            put("in/README.TXT", 3000); put("in/SUB/DEEP.DAT", 70000); put("A long name.txt", 10); put("big.bin", 2000000); put("huge.bin", 3000000); put("bios32.bin", 32768);
            const QStringList from{dir.path() + "/in/README.TXT", dir.path() + "/in/SUB"};
            QString err;
            check("folder to floppy image, smallest size", makeImage(dir.path() + "/a.img", false, 0, "TEST", from, false, &err) && QFileInfo(dir.path() + "/a.img").size() == 360 * 1024);
            check("too much for a floppy: refused, nothing left behind", !makeImage(dir.path() + "/no.img", false, 0, "", {dir.path() + "/huge.bin"}, false, &err) && !err.isEmpty() && !QFile::exists(dir.path() + "/no.img") && !QFile::exists(dir.path() + "/no.img.part"));
            check("folder to hard disk image", makeImage(dir.path() + "/h.img", true, 0, "", from, false, &err) && QFileInfo(dir.path() + "/h.img").size() > 20000000);
            fp->insert(0, dir.path() + "/a.img");
            hp->open(dir.path() + "/h.img");
            check("both listed", fp->box()->names() == QStringList({"SUB", "README.TXT"}) && hp->box()->names() == fp->box()->names());
            check("file into the hard disk image", hp->box()->addFiles({dir.path() + "/big.bin"}) && hp->box()->names().contains("BIG.BIN"));
            check("big file does not fit on the floppy: disk unchanged", !fp->box()->addFiles({dir.path() + "/big.bin"}) && fp->box()->names().size() == 2);
            QDir(dir.path()).mkpath("out");
            check("taken out again, the same", hp->box()->takeOut({"SUB", "README.TXT", "BIG.BIN"}, dir.path() + "/out") && get("out/SUB/DEEP.DAT") == get("in/SUB/DEEP.DAT") && get("out/README.TXT") == get("in/README.TXT") && get("out/BIG.BIN") == get("big.bin"));
            srv->setProtected(0, true);
            check("no operating system on it: not made a start disk, and says why", !hp->box()->makeBootable() && hp->box()->error.contains("KERNEL.SYS"));
            put("KERNEL.SYS", 46000);
            check("FreeDOS put on it: a start disk by itself", hp->box()->addFiles({dir.path() + "/KERNEL.SYS"}) && get("h.img").mid(0, 4) == QByteArray::fromHex("fa31c08e") && get("h.img").contains("No KERNEL.SYS"));
            check("write protected: refused", !fp->box()->addFiles({dir.path() + "/A long name.txt"}));
            srv->setProtected(0, false);
            fp->insert(1, dir.path() + "/a.img");
            check("the same disk in both drives: refused", srv->file(1).isEmpty());
            fp->insert(1, dir.path() + "/big.bin");
            check("not a floppy image: refused", srv->file(1).isEmpty());
            fp->select(0);
            for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == "Connect") b->click();
            ws->applyPreset("Use the PC");
            // ---- BIOS tools: the simulated chip while the PC is off, then a changed copy next to it
            auto *bt = w.findChild<BiosTools *>();
            auto *vb = w.findChild<VideoBios *>();
            const auto powerOn = [&w] { for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == "Power ON") b->click(); };
            QObject::connect(bt, &BiosTools::read, &w, [=](int side, bool ok) {
                if (side == 1) { check("chip not read while the PC is on", !ok && bt->file(1).data.size() == 65536); return; }
                check("BIOS chip read through the ROM cable", ok && bt->file(0).data.size() == 65536 && bt->file(0).kind() == BiosFile::System && bt->file(0).date() == "12/29/26");
                QByteArray d = bt->file(0).data;
                bt->set(1, "copy", d);
                check("two the same", bt->result().contains("identical"));
                d[0x1234] = char(d[0x1234] ^ 1);
                bt->set(1, "changed", d);
                check("one byte changed: found", bt->result().contains("1 bytes are different"));
                powerOn();
            });
            QTimer::singleShot(400, &w, [=] { bt->readChip(0, 64); });
            // ---- video BIOS: three good ones and a bad one, load the second
            static int loads = 0;
            for (int i = 0; i < 4; i++) {
                QByteArray d(32768, char(i));
                d[0] = 0x55; d[1] = char(0xAA); d[2] = 64;
                BiosFile s; s.data = d;
                d[100] = char(d[100] - s.sum8() + (i == 3));
                QFile f(dir.path() + QString("/uitest_%1.bin").arg(i));
                if (f.open(QIODevice::WriteOnly)) f.write(d);
            }
            const QStringList had = vb->names();
            vb->addFiles({dir.path() + "/uitest_0.bin", dir.path() + "/uitest_1.bin", dir.path() + "/uitest_2.bin", dir.path() + "/uitest_3.bin"});
            check("video BIOS list: the good ones are in, the bad one is not", vb->names().contains("uitest_0.bin") && vb->names().contains("uitest_2.bin") && !vb->names().contains("uitest_3.bin"));
            vb->select("uitest_1.bin");
            QObject::connect(vb, &VideoBios::done, &w, [=](bool ok) {
                loads++;
                check("video BIOS loaded into the card", ok);
                for (int i = 0; i < 3; i++) if (!had.contains(QString("uitest_%1.bin").arg(i))) QFile::remove(VideoBios::folder() + QString("/uitest_%1.bin").arg(i));
                bt->readChip(1, 64);
            });
            // ---- the simulated PC uses the drive
            auto *poll = new QTimer(&w);
            QObject::connect(poll, &QTimer::timeout, &w, [=, &w, n = 0, step = 0, img = QByteArray()]() mutable {
                if (++n > 300) { check(qPrintable(QString("the simulated PC used the drives in time (step %1)").arg(step)), false); QApplication::exit(1); return; }
                if (step == 0 && srv->state() == DiskServer::Off) { srv->setRunning(true); step = 1; }
                else if (step == 1 && srv->running() && !loads && !vb->busy()) vb->start();
                else if (step == 1 && loads && srv->running() && dbg->reads() > 70 && srv->status().reads > 60) {
                    check(qPrintable(QString("the simulated PC reads drive A, no errors (%1 read, %2 errors)").arg(srv->status().reads).arg(srv->status().errors)), srv->status().reads > 60 && srv->status().errors == 0);
                    check("file added while the PC has the disk", fp->box()->addFiles({dir.path() + "/A long name.txt"}) && fp->box()->names().size() == 3);
                    // what the card would send: write, then read the same sector back
                    Frame f{};
                    f.hdr.src = AOP_NODE_ISA; f.hdr.type = AOP_DISK_WRITE;
                    const aop_disk_data_t d{0, 0, 700};
                    f.payload = QByteArray(reinterpret_cast<const char *>(&d), sizeof d) + QByteArray(512, 'W');
                    srv->onFrame(f);
                    check("sector written by the PC is in the file", get("a.img").mid(700 * 512, 512) == QByteArray(512, 'W'));
                    srv->setProtected(0, true);
                    f.payload.replace(int(sizeof d), 512, QByteArray(512, 'V'));
                    srv->onFrame(f);
                    check("not when it is write protected", get("a.img").mid(700 * 512, 512) == QByteArray(512, 'W'));
                    srv->setRunning(false);
                    step = 2;
                } else if (step == 2 && srv->state() == DiskServer::Off) {
                    check("drives taken away", true);
                    img = get("h.img");
                    hs->setRunning(true);
                    step = 3;
                } else if (step == 3 && hs->inUse() && hs->status().reads > 230 && hs->status().writes == 1) {
                    check("the simulated PC reads and writes the hard disk, no errors, the image is as it was", hs->status().errors == 0 && get("h.img") == img);
                    check("files not changed while the PC uses the disk", !hp->box()->addFiles({dir.path() + "/A long name.txt"}) && get("h.img") == img);
                    QString e;
                    check("not swapped, not write protected, not taken away meanwhile", !hs->open(dir.path() + "/a.img", &e) && !e.isEmpty() && !hs->setReadOnly(true) && (hs->setRunning(false), hs->inUse()));
                    com->setOn(true);
                    step = 5;
                } else if (step == 5 && com->running()) {
                    QByteArray t;
                    for (int i = 0; i < 100; i++) t += "Line " + QByteArray::number(i) + "\r";
                    com->sendText(t);
                    com->setNet(true, 0);
                    sock->connectToHost(QHostAddress::LocalHost, quint16(com->netPort()));
                    step = 6;
                } else if (step == 6 && com->received().endsWith("Line 99\n")) {
                    check("serial port: 100 lines there and back, whole and in order", com->received().count('\n') == 100 && com->received().startsWith("Line 0\nLine 1\n"));
                    sock->readAll();
                    sock->write("telnet");
                    step = 7;
                } else if (step == 7 && sock->bytesAvailable() >= 6) {
                    check("serial port for other programs", sock->readAll() == "telnet");
                    com->setNet(false, 0);
                    check("hard disk still there after the serial port was switched on", hs->inUse());
                    mc->setOn(true, 0);
                    step = 10;
                } else if (step == 10 && mc->driver()) {
                    ws->show("screen");
                    QApplication::processEvents();
                    auto *sv = w.findChild<ScreenView *>();
                    w.findChild<ScreenPanel *>()->takeKeyboard();
                    // moves as the window system would report them: 40 right and 25 down, then a click
                    const auto ev = [sv](QEvent::Type t, QPoint d, Qt::MouseButton b, Qt::MouseButtons bs) {
                        const QPoint g = sv->mapToGlobal(sv->rect().center()) + d;
                        QMouseEvent e(t, sv->mapFromGlobal(g), g, b, bs, Qt::NoModifier);
                        QApplication::sendEvent(sv, &e);
                    };
                    ev(QEvent::MouseMove, {0, 0}, Qt::NoButton, Qt::NoButton);
                    ev(QEvent::MouseMove, {30, 10}, Qt::NoButton, Qt::NoButton);
                    ev(QEvent::MouseMove, {40, 25}, Qt::NoButton, Qt::NoButton);
                    ev(QEvent::MouseButtonPress, {40, 25}, Qt::RightButton, Qt::RightButton);
                    ev(QEvent::MouseButtonRelease, {40, 25}, Qt::RightButton, Qt::NoButton);
                    sv->setActive(false);
                    ev(QEvent::MouseMove, {90, 90}, Qt::NoButton, Qt::NoButton);      // given back: must not count
                    su->save(1);
                    step = 11;
                } else if (step == 11 && !su->message().isEmpty()) {
                    auto *sim = w.findChild<Simulator *>();
                    check(qPrintable(QString("mouse: movement and right button reach the card (%1, %2, %3)").arg(sim->mouseX).arg(sim->mouseY).arg(sim->mouseB)), sim->mouseX == 40 && sim->mouseY == 25 && sim->mouseB == 2);
                    check("start-up settings kept in the card", sim->saved == 1);
                    check("floppy, hard disk and mouse settings do not disturb each other", hs->inUse() && !com->running() && mc->driver());
                    for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == "PC off") b->click();
                    step = 4;
                } else if (step == 4 && hs->state() == HddServer::Armed) {
                    check("PC off: files can be changed again, the disk stays ready", hp->box()->addFiles({dir.path() + "/A long name.txt"}) && hs->state() == HddServer::Armed);
                    re->load(dir.path() + "/bios32.bin");
                    re->use();
                    step = 8;
                } else if (step == 8 && re->status().state == AOP_RS_IDLE) {
                    re->use();                        // the PC may have been running down still
                } else if (step == 8 && re->status().state == AOP_RS_WAIT) {
                    check("stand-in BIOS: 32 KB in the card and armed", re->status().size == 32768 && re->status().crc32 == BiosFile{"", get("bios32.bin")}.crc32());
                    re->realChip();
                    step = 9;
                } else if (step == 9 && re->status().state == AOP_RS_IDLE) {
                    check("back to the real chip", true);
                    auto *ds = w.findChild<DiskServer *>();
                    QString e;
                    ds->insert(0, dir.path() + "/a.img", &e);
                    hs->open(dir.path() + "/h.img", &e);
                    const QString fa = ds->file(0), fh = hs->file();
                    ds->eject(0);
                    const QString last = QSettings().value("floppy/last0").toString();
                    hs->open({}, nullptr);
                    QSettings().setValue("floppy/last0", fa);      // as if the program had been closed with both in
                    QSettings().setValue("hdd/last", fh);
                    w.autoStart();
                    check("the last disks go back in at the next start", last.isEmpty() && !fa.isEmpty() && !fh.isEmpty() && ds->file(0) == fa && hs->file() == fh);
                    std::printf("panel and disk test: %s\n", bad ? "FAIL" : "ok");
                    std::fflush(stdout);
                    QApplication::exit(bad ? 1 : 0);
                }
            });
            poll->start(200);
        });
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
        if (qEnvironmentVariableIsSet("ATXOVP_SCREENSHOT_PANELS"))   // e.g. floppy,hdd or tabs:floppy,hdd
            QTimer::singleShot(200, &w, [&w] {
                QString l = qEnvironmentVariable("ATXOVP_SCREENSHOT_PANELS");
                auto *ws = w.findChild<Workspace *>();
                ws->setTabs(l.startsWith("tabs:"));
                ws->applyLayout(l.remove("tabs:").split(','));
            });
        if (qEnvironmentVariableIsSet("ATXOVP_SCREENSHOT_BIOS")) {   // a.bin|b.bin in the BIOS tools, video BIOS files after them
            const QStringList l = qEnvironmentVariable("ATXOVP_SCREENSHOT_BIOS").split('|');
            for (int i = 0; i < 2 && i < l.size(); i++) w.findChild<BiosTools *>()->load(i, l[i]);
            w.findChild<VideoBios *>()->addFiles(l.mid(2));
        }
        if (qEnvironmentVariableIsSet("ATXOVP_SCREENSHOT_DISK")) {   // this image in drive A, given to the PC, and in the hard disk panel
            QTimer::singleShot(250, &w, [&w] {
                w.findChild<FloppyPanel *>()->insert(0, qEnvironmentVariable("ATXOVP_SCREENSHOT_DISK"));
                w.findChild<HddPanel *>()->open(qEnvironmentVariable("ATXOVP_SCREENSHOT_HDD"));
            });
            QTimer::singleShot(4000, &w, [&w] { w.findChild<DiskServer *>()->setRunning(true); });
        }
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
