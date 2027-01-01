#include <QApplication>
#include <QIcon>
#include <QPalette>
#include <QStyleFactory>
#include <QScreen>
#include <QTimer>
#include <QSettings>
#include <QTabWidget>
#include <QtEndian>
#include <QPushButton>
#include <QCheckBox>
#include <QDir>
#include <QCryptographicHash>
#include <QTemporaryDir>
#include <QFileInfo>
#include <QDoubleSpinBox>
#include <QThread>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QSplitter>
#include <QTableWidget>
#include <QAction>
#include <QMessageBox>
#include <QShortcut>
#include <QTranslator>
#include "adaptors.h"
#include "aibridge.h"
#include "mainwindow.h"
#include "logicview.h"
#include "isasignals.h"
#include "diskactivity.h"
#include "floppylines.h"
#include "floppytest.h"
#include "faultpanel.h"
#include "folderdisk.h"
#include "keylayout.h"
#include "floppyrec.h"
#include "analyzer.h"
#include "workspace.h"
#include "biostools.h"
#include "slotcom.h"
#include "onscreen.h"
#include "cardmenu.h"
#include "docspanel.h"
#include "mousecapture.h"
#include "cardpanels.h"
#include "netpanel.h"
#include <QMouseEvent>
#include <QTcpSocket>
#include <QProcessEnvironment>
#include <QSettings>
#include "diskpanels.h"
#include "softlib.h"
#include "sidpanel.h"
#include "sidcompare.h"
#include <QEventLoop>
#include <QScrollArea>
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

// Instrument-style theme (REQUESTS R29). Dark is the default; View > Light theme picks the light one (ui/theme).
// Font sizes are in pt, so they follow the screen's scaling and the Windows text size.
void applyBusRangerTheme(QApplication &app, bool light)
{
    app.setStyle(QStyleFactory::create("Fusion"));
    QPalette p;
    if (!light) {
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
    } else {
    const QColor bg(0xF3, 0xF4, 0xF6), panel(0xFF, 0xFF, 0xFF), base(0xFF, 0xFF, 0xFF), text(0x1C, 0x1F, 0x24),
        muted(0x5C, 0x63, 0x70), accent(0x2F, 0x6F, 0xD6);
    p.setColor(QPalette::Window, bg);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, base);
    p.setColor(QPalette::AlternateBase, QColor(0xF0, 0xF2, 0xF5));
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::Button, QColor(0xE6, 0xE9, 0xED));
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::Highlight, accent);
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::ToolTipBase, QColor(0xFF, 0xFB, 0xE6));
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::PlaceholderText, muted);
    p.setColor(QPalette::Mid, QColor(0xB8, 0xBE, 0xC7));
    p.setColor(QPalette::Midlight, QColor(0xD0, 0xD4, 0xDA));
    p.setColor(QPalette::Disabled, QPalette::Text, muted);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, muted);
    }
    app.setPalette(p);
    static const char *const darkCss = R"(
        QWidget { font-size: 9.75pt; }
        QFrame#card { background:#1F2227; border:1px solid #2C3036; border-radius:8px; }
        QLabel#cardTitle { color:#8A9099; font-size: 8.25pt; font-weight:bold; letter-spacing:1px; }
        QLabel#muted { color:#8A9099; }
        QLabel#postBig { font-family:Consolas,'DejaVu Sans Mono',monospace; font-size: 66pt; font-weight:bold;
                         color:#FFC94D; background:#14161A; border-radius:6px; padding:4px; }
        QLabel#postDesc { font-size: 11.25pt; color:#E6E8EB; min-height:22px; }
        QLabel#state { font-size: 13.5pt; font-weight:bold; padding:8px; border-radius:6px; background:#2A2D33; }
        QLabel#state[level="good"] { background:#1E5631; color:#E8FFE8; }
        QLabel#state[level="bad"]  { background:#8B1A1A; color:#FFE8E8; }
        QLabel#state[level="busy"] { background:#7A5A00; color:#FFF4D0; }
        QLabel#state[level="idle"] { background:#2A2D33; color:#C9CDD2; }
        QLabel#vital { font-size: 11.25pt; font-weight:bold; }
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
        QPushButton#estop { background:#C62828; border:2px solid #FF6659; color:white; font-size: 16.5pt; font-weight:bold;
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
        QToolButton#sideGroup { background:transparent; border:none; color:#8A9099; font-size: 8.25pt; font-weight:bold; text-align:left; padding:3px 0 1px 0; }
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
        QLabel#panelBadge { background:#7A5A00; color:#FFF4D0; border-radius:4px; padding:1px 6px; font-size: 8.25pt; font-weight:bold; }
        QToolButton#panelButton { background:transparent; border:none; color:#8A9099; padding:3px 7px; }
        QToolButton#panelButton:hover { background:#333842; color:white; }
        QLabel#empty { color:#8A9099; font-size: 12pt; }
        QLabel#notice { background:#3A2F10; color:#FFE9A8; border-radius:6px; padding:8px; }
        QLabel#pcState { color:#C9CDD2; font-weight:bold; padding-right:8px; }
        QPushButton#drive { text-align:left; padding:8px 12px; }
        QPushButton#drive:checked { border:2px solid #3D8BFD; background:#24303F; }
        QPushButton#estopSmall { background:#C62828; border:1px solid #FF6659; color:white; font-weight:bold; padding:6px 14px; }
        QPushButton#estopSmall:hover { background:#D84343; }
        QCheckBox::indicator, QTreeView::indicator { width:14px; height:14px; border:1px solid #5A616C; border-radius:3px; background:#14161A; }
        QCheckBox::indicator:checked, QTreeView::indicator:checked { background:#3D8BFD; border-color:#3D8BFD; image:url(:/tick.png); }
        QCheckBox::indicator:disabled, QTreeView::indicator:disabled { border-color:#33383F; background:#1F2227; }
    )";
    static const char *const lightCss = R"(
        QWidget { font-size: 9.75pt; }
        QFrame#card { background:#FFFFFF; border:1px solid #D0D4DA; border-radius:8px; }
        QLabel#cardTitle { color:#5C6370; font-size: 8.25pt; font-weight:bold; letter-spacing:1px; }
        QLabel#muted { color:#5C6370; }
        QLabel#postBig { font-family:Consolas,'DejaVu Sans Mono',monospace; font-size: 66pt; font-weight:bold;
                         color:#FFC94D; background:#FFFFFF; border-radius:6px; padding:4px; }
        QLabel#postDesc { font-size: 11.25pt; color:#1C1F24; min-height:22px; }
        QLabel#state { font-size: 13.5pt; font-weight:bold; padding:8px; border-radius:6px; background:#E3E6EA; }
        QLabel#state[level="good"] { background:#1E5631; color:#E8FFE8; }
        QLabel#state[level="bad"]  { background:#8B1A1A; color:#FFE8E8; }
        QLabel#state[level="busy"] { background:#7A5A00; color:#FFF4D0; }
        QLabel#state[level="idle"] { background:#E3E6EA; color:#2B2F36; }
        QLabel#vital { font-size: 11.25pt; font-weight:bold; }
        QLabel#chip { border-radius:10px; padding:3px 10px; margin-left:6px; background:#E3E6EA; color:#5C6370; }
        QLabel#chip[state="ok"]   { background:#1E5631; color:#E8FFE8; }
        QLabel#chip[state="warn"] { background:#7A5A00; color:#FFF4D0; }
        QLabel#chip[state="bad"]  { background:#8B1A1A; color:#FFE8E8; }
        QPushButton, QToolButton { background:#E6E9ED; border:1px solid #B8BEC7; border-radius:5px; padding:5px 10px; }
        QPushButton:hover, QToolButton:hover { background:#D8DCE2; }
        QPushButton:pressed, QToolButton:pressed { background:#CCD1D8; }
        QPushButton#primary, QPushButton#go { background:#245C9E; border-color:#3D8BFD; color:white; font-weight:bold; }
        QPushButton#go:hover, QPushButton#primary:hover { background:#2C6CB8; }
        QPushButton#go:disabled, QPushButton#primary:disabled { background:#E3E6EA; border-color:#C5CAD1; color:#8A9099; }
        QPushButton#arm { background:#5A4300; border-color:#B07800; color:#FFE9A8; font-weight:bold; }
        QPushButton#arm[armed="true"] { background:#C98A00; color:black; }
        QPushButton#estop { background:#C62828; border:2px solid #FF6659; color:white; font-size: 16.5pt; font-weight:bold;
                            border-radius:10px; }
        QPushButton#estop:hover { background:#D84343; }
        QPushButton#estop:pressed { background:#8E0000; }
        QToolButton#railToggle { font-weight:bold; }
        QToolButton#railToggle:checked { background:#245C9E; border-color:#3D8BFD; color:white; }
        QToolButton#railToggle[live="true"] { border:2px solid #4CAF50; }
        QTableWidget { gridline-color:#D0D4DA; background:#FFFFFF; border:none; }
        QHeaderView::section { background:#FFFFFF; color:#5C6370; border:none; border-bottom:1px solid #D0D4DA; padding:4px; }
        QTabWidget::pane { border:1px solid #D0D4DA; border-radius:6px; top:-1px; }
        QTabBar::tab { background:#FFFFFF; color:#5C6370; padding:7px 14px; border-top-left-radius:6px; border-top-right-radius:6px; }
        QTabBar::tab:selected { background:#E6E9ED; color:#1C1F24; }
        QToolBar { background:#E9EBEE; border-bottom:1px solid #D0D4DA; spacing:6px; padding:4px; }
        QStatusBar { background:#E9EBEE; color:#2B2F36; }
        QComboBox { background:#E6E9ED; border:1px solid #B8BEC7; border-radius:5px; padding:4px 8px; }
        QPlainTextEdit { font-family:Consolas,'DejaVu Sans Mono',monospace; background:#FFFFFF; }
        QSplitter::handle { background:#F3F4F6; width:4px; }
        QSplitter::handle:hover { background:#D0D4DA; }
        QScrollBar:vertical { background:transparent; width:10px; margin:0; }
        QScrollBar:horizontal { background:transparent; height:10px; margin:0; }
        QScrollBar::handle { background:#B8BEC7; border-radius:4px; margin:2px; }
        QScrollBar::handle:vertical { min-height:28px; }
        QScrollBar::handle:horizontal { min-width:28px; }
        QScrollBar::handle:hover { background:#9AA1AB; }
        QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { background:none; border:none; width:0; height:0; }
        QTreeWidget { background:#FFFFFF; border:1px solid #D0D4DA; border-radius:6px; }
        QFrame#side { background:#E9EBEE; border-right:1px solid #D0D4DA; }
        QScrollArea#sideScroll, QWidget#sideList { background:transparent; }
        QToolButton#segment { border-radius:0; padding:7px 6px; color:#5C6370; }
        QToolButton#segment:checked { background:#245C9E; border-color:#3D8BFD; color:white; font-weight:bold; }
        QToolButton#sideGroup { background:transparent; border:none; color:#5C6370; font-size: 8.25pt; font-weight:bold; text-align:left; padding:3px 0 1px 0; }
        QToolButton#sideGroup:hover { color:#1C1F24; }
        QPushButton#sideName { background:transparent; border:none; font-weight:normal; border-radius:5px; text-align:left; padding:2px 6px; color:#2B2F36; }
        QPushButton#sideName[later="true"] { color:#7A808A; }
        QPushButton#sideName:hover { background:#E6E9ED; }
        QPushButton#sideName[on="true"] { color:#1C1F24; background:#D6E4F7; }
        QFrame#panel { background:#FFFFFF; border:1px solid #D0D4DA; border-radius:8px; }
        QFrame#panel[target="true"] { border:2px solid #3D8BFD; }
        QFrame#panel QScrollArea, QFrame#panel QScrollArea > QWidget > QWidget { background:transparent; }
        QFrame#panelBar { border-bottom:1px solid #D0D4DA; }
        QLabel#panelName { font-weight:bold; }
        QLabel#panelBadge { background:#7A5A00; color:#FFF4D0; border-radius:4px; padding:1px 6px; font-size: 8.25pt; font-weight:bold; }
        QToolButton#panelButton { background:transparent; border:none; color:#5C6370; padding:3px 7px; }
        QToolButton#panelButton:hover { background:#D8DCE2; color:#1C1F24; }
        QLabel#empty { color:#5C6370; font-size: 12pt; }
        QLabel#notice { background:#3A2F10; color:#FFE9A8; border-radius:6px; padding:8px; }
        QLabel#pcState { color:#2B2F36; font-weight:bold; padding-right:8px; }
        QPushButton#drive { text-align:left; padding:8px 12px; }
        QPushButton#drive:checked { border:2px solid #3D8BFD; background:#D6E4F7; }
        QPushButton#estopSmall { background:#C62828; border:1px solid #FF6659; color:white; font-weight:bold; padding:6px 14px; }
        QPushButton#estopSmall:hover { background:#D84343; }
        QCheckBox::indicator, QTreeView::indicator { width:14px; height:14px; border:1px solid #9AA1AB; border-radius:3px; background:#FFFFFF; }
        QCheckBox::indicator:checked, QTreeView::indicator:checked { background:#3D8BFD; border-color:#3D8BFD; image:url(:/tick.png); }
        QCheckBox::indicator:disabled, QTreeView::indicator:disabled { border-color:#C5CAD1; background:#FFFFFF; }
    
        QToolButton#eventFilter { padding:2px 8px; color:#5C6370; }
        QToolButton#eventFilter:checked { background:#D6E4F7; border-color:#2F6FD6; color:#1C1F24; font-weight:bold; }
    )";
    QString sheet = QString::fromUtf8(light ? lightCss : darkCss);
    if (!light) sheet += QStringLiteral("\n        QToolButton#eventFilter { padding:2px 8px; color:#8A9099; }\n        QToolButton#eventFilter:checked { background:#24303F; border-color:#3D8BFD; color:white; font-weight:bold; }\n");
    app.setStyleSheet(sheet);
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName("ATX OVP");
    bool test = false;                                 // tests: settings of their own, empty at the start
    for (const QString &k : QProcessEnvironment::systemEnvironment().keys()) test = test || k.startsWith("ATXOVP_TEST_");
    QApplication::setApplicationName(test ? "ATX OVP Diagnostic-test" : "ATX OVP Diagnostic");   // keep: settings + %APPDATA% folder (ROM images) use it
    if (test) QSettings().clear();
    AdaptorBox::quiet = test || qEnvironmentVariableIsSet("ATXOVP_SCREENSHOT");
    QApplication::setApplicationDisplayName("BUSRANGER");
    QApplication::setWindowIcon(QIcon(":/isadebug.png"));
    YeahNah wording(&app);
    QTranslator deQt, de;
    const QString lang = qEnvironmentVariable("ATXOVP_LANG", QSettings().value("ui/language", "en").toString());
    if (lang == "de" && deQt.load(":/i18n/qtbase_de.qm") && de.load(":/i18n/busranger_de.qm")) {
        app.installTranslator(&deQt);
        app.installTranslator(&de);
    } else app.installTranslator(&wording);
    const QString theme = qEnvironmentVariable("ATXOVP_THEME", QSettings().value("ui/theme", "dark").toString());
    applyBusRangerTheme(app, theme == "light");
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
                sensors.clear();                             // not one from before the new limits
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
    OnScreen onScreen;
    w.show();
    if (qEnvironmentVariableIsSet("ATXOVP_TEST_SCRIPT")) {   // headless test loop (R56), source = simulator by default
        const int runs = qEnvironmentVariableIntValue("ATXOVP_TEST_RUNS") ? qEnvironmentVariableIntValue("ATXOVP_TEST_RUNS") : 1;
        QTimer::singleShot(300, &w, [&w, runs] { w.runTestHeadless(qEnvironmentVariable("ATXOVP_TEST_SCRIPT"), runs); });
        return app.exec();
    }
    // Test hook for tests/test_ai.py: the simulated card, the AI server on this port, and the questions answered in this order,
    // such as ATXOVP_TEST_AI=8391:ynt (yes, no, ten minutes, f = tick the box for power on and yes; "-" = no answer). ATXOVP_TEST_AI_SHOT=x.png saves the window at the first question.
    if (qEnvironmentVariableIsSet("ATXOVP_TEST_AI")) {
        const QString p = qEnvironmentVariable("ATXOVP_TEST_AI");
        QSettings().setValue("ai/port", p.section(':', 0, 0).toInt());
        QSettings().setValue("ai/folder", qEnvironmentVariable("ATXOVP_TEST_AI_DIR", QDir::tempPath() + "/busranger-ai"));
        QTimer::singleShot(200, &w, [&w, p] {
            for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == MainWindow::tr("Connect")) b->click();
            w.findChild<Workspace *>()->applyLayout({"ai", "screen", "post"});
            w.findChild<QCheckBox *>("aiOn")->click();
            auto *srv = w.findChild<AiServer *>();
            QObject::connect(srv, &AiServer::questionChanged, &w, [&w, srv, left = p.section(':', 1)]() mutable {
                if (!srv->asking()) return;
                std::printf("QUESTION %s wants to %s\n", qPrintable(srv->askingClient()), srv->question().toUtf8().constData());
                std::fflush(stdout);
                const QChar a = left.isEmpty() ? QChar('-') : left[0];
                left.remove(0, 1);
                if (a == '-') return;
                QTimer::singleShot(900, &w, [&w, a] {
                    if (const QString pic = qEnvironmentVariable("ATXOVP_TEST_AI_SHOT"); !pic.isEmpty() && !QFileInfo::exists(pic)) w.grab().save(pic);
                    if (a == 'f') w.findChild<QCheckBox *>("aiFree")->click();   // the box for power on, then yes
                    w.findChild<QPushButton *>(a == 'y' || a == 'f' ? "aiYes" : a == 't' ? "aiTen" : "aiNo")->click();
                });
            });
        });
        return app.exec();
    }
    // Test hook: the simulated PC's screen must arrive in the Screen window (prints it, exit code 1 if not)
    if (qEnvironmentVariableIsSet("ATXOVP_TEST_SCREEN")) {
        QTimer::singleShot(300, &w, [&w] {
            for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == MainWindow::tr("Connect")) b->click();
        });
        QTimer::singleShot(800, &w, [&w] {
            for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == MainWindow::tr("Power ON")) b->click();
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
        {   // ---- adaptor pictures: once at first use, then only from the menu
            check("adaptor pinouts agree with the floppy lines and are complete", AdaptorBox::check().isEmpty());
            const auto box = [&w] { auto *d = w.findChild<AdaptorBox *>(); return d && d->isVisible() ? d : nullptr; };
            const auto shut = [&w](bool yes) { auto *d = w.findChild<AdaptorBox *>(); if (!d) return; yes ? d->accept() : d->reject(); delete w.findChild<AdaptorBox *>(); };
            const auto side = [ws](const QString &t) { for (auto *b : ws->findChildren<QPushButton *>("sideName")) if (b->text() == t) b->click(); };
            int went = 0;
            AdaptorBox::first(&w, AdaptorBox::Tap, [&went] { went++; });
            check("tests: no adaptor picture by itself", went == 1 && !box());
            AdaptorBox::quiet = false;
            side(ws->panel("input")->title);
            check("keyboard panel clicked: the keyboard module's picture", box() && box()->which() == AdaptorBox::Keyboard);
            shut(true);
            side(ws->panel("input")->title);
            check("clicked again: no picture", !box());
            AdaptorBox::first(&w, AdaptorBox::Dip28, [&went] { went++; });
            check("BIOS chip: the picture comes before the reading", box() && went == 1);
            shut(false);
            check("not now: nothing is read", went == 1);
            AdaptorBox::first(&w, AdaptorBox::Dip32, [&went] { went++; });
            const bool long32 = box() && box()->which() == AdaptorBox::Dip32;
            shut(true);
            AdaptorBox::first(&w, AdaptorBox::Dip32, [&went] { went++; });
            check("connected: it goes on, and the next time without a picture", long32 && went == 3 && !box());
            for (auto *a : w.findChildren<QAction *>()) if (a->text() == AdaptorBox::name(AdaptorBox::Keyboard)) a->trigger();
            check("the menu always shows it", box() && box()->which() == AdaptorBox::Keyboard);
            shut(true);
            AdaptorBox::forget();
            check("each picture once more", !AdaptorBox::seen(AdaptorBox::Keyboard));
            AdaptorBox::quiet = true;
        }
        auto *hp = w.findChild<HddPanel *>();
        auto *srv = w.findChild<DiskServer *>();
        auto *hs = w.findChild<HddServer *>();
        auto *act = w.findChild<DiskActivity *>();
        auto *com = w.findChild<SlotCom *>();
        auto *re = w.findChild<RomEmu *>();
        auto *mc = w.findChild<MouseCapture *>();
        auto *mn = w.findChild<CardMenu *>();
        auto *net = w.findChild<NetSetup *>();
        auto *rp = w.findChild<RadioPanel *>();
        const auto sm = [&w] { return w.findChild<Simulator *>(); };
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
            check("own windows are drawn", ws->panel("floppy")->updatesEnabled() && ws->panel("hdd")->updatesEnabled());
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
            {   // the language, and the question about the keyboard that comes with German
                const auto pick = [&w](const char *lang, const char *first) {
                    QStringList seen;
                    QTimer t;
                    QObject::connect(&t, &QTimer::timeout, &w, [&] {
                        auto *q = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                        if (!q) return;
                        seen << q->text();
                        for (auto *b : q->buttons()) if (b->text().startsWith(first) || b->text() == "Later" || b->text().startsWith("Sp")) { b->click(); return; }
                        q->reject();
                    });
                    t.start(20);
                    for (auto *a : w.findChildren<QAction *>()) if (a->text() == lang) a->trigger();
                    return seen;
                };
                const QStringList no = pick("Deutsch", "Nein");
                const bool kept = kl::mine() == kl::US;
                pick("English", "Yes");
                const QStringList yes = pick("Deutsch", "Ja");
                check("German asks about QWERTZ and changes the keyboard only after yes", no.size() == 2 && no[0].contains("QWERTZ") && kept && yes.size() == 2 && kl::mine() == kl::German && kl::testPc() == kl::US && QSettings().value("ui/language") == "de");
                pick("English", "Yes");
                check("back to English and QWERTY", kl::mine() == kl::US && QSettings().value("ui/language") == "en");
                QTranslator t;
                check("German texts are built in", t.load(":/i18n/busranger_de.qm") && t.translate("MainWindow", "PC on") == "PC ein");
            }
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
            {
                const QRect main(0, 0, 1920, 1040), left(-2560, -200, 2560, 1400);
                const auto fits = [](const QRect &f, const QVector<QRect> &r) { const QRect t = fitOnScreen(f, r); for (const QRect &x : r) if (x.contains(t)) return t; return QRect(); };
                check("window half off the left edge, title above the top: all of it on the screen", fits({-900, -40, 1600, 980}, {main}) == QRect(0, 0, 1600, 980));
                check("window on a second monitor stays there; it is gone: main monitor", fits({-2000, 0, 1600, 980}, {main, left}) == QRect(-2000, 0, 1600, 980) && fits({-2000, 0, 1600, 980}, {main}) == QRect(160, 30, 1600, 980));
                check("window bigger than the screen gets smaller", fits({100, 100, 3000, 2000}, {main}) == main);
                const QRect was = w.geometry();
                w.move(-700, -60);
                OnScreen::place(&w);
                check("the real window is moved back", w.screen()->availableGeometry().contains(w.frameGeometry()));
                w.setGeometry(was);
            }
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
            for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == MainWindow::tr("Connect")) b->click();
            ws->applyPreset("Use the PC");
            // ---- BIOS tools: the simulated chip while the PC is off, then a changed copy next to it
            auto *bt = w.findChild<BiosTools *>();
            auto *vb = w.findChild<VideoBios *>();
            const auto powerOn = [&w] { for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == MainWindow::tr("Power ON")) b->click(); };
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
                if (loads++) return;
                check("video BIOS loaded into the card", ok);
                for (int i = 0; i < 3; i++) if (!had.contains(QString("uitest_%1.bin").arg(i))) QFile::remove(VideoBios::folder() + QString("/uitest_%1.bin").arg(i));
                bt->readChip(1, 64);
            });
            // ---- the simulated PC uses the drive
            auto *poll = new QTimer(&w);
            QObject::connect(poll, &QTimer::timeout, &w, [=, &w, n = 0, step = 0, menuBefore = 0, img = QByteArray()]() mutable {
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
                    check("activity numbers: floppy read, one sector written, one refused", act->bytes(DiskActivity::A, false) > 60 * 512 && act->bytes(DiskActivity::A, true) == 512 && act->errors(DiskActivity::A) == 1);
                    srv->setRunning(false);
                    step = 2;
                } else if (step == 2 && srv->state() == DiskServer::Off) {
                    check("drives taken away", true);
                    img = get("h.img");
                    hs->setRunning(true);
                    step = 3;
                } else if (step == 3 && hs->inUse() && hs->status().reads > 230 && hs->status().writes == 1) {
                    check("the simulated PC reads and writes the hard disk, no errors, the image is as it was", hs->status().errors == 0 && get("h.img") == img);
                    check("activity numbers: hard disk", act->bytes(DiskActivity::Hdd, false) > 230 * 512 && act->bytes(DiskActivity::Hdd, true) == 512 && !act->errors(DiskActivity::Hdd));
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
                    for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == MainWindow::tr("PC off")) b->click();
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
                    // the card's BIOS menu and the video BIOSes in the card (place 1 is filled from step 1)
                    vb->addFiles({dir.path() + "/uitest_0.bin", dir.path() + "/uitest_2.bin"});
                    vb->select("uitest_0.bin");
                    check("the card's video BIOSes are listed", vb->inCard() && QString(vb->inCard()->slot[0].name) == "uitest 1" && !vb->inCard()->slot[1].name[0]);
                    vb->startAt(-1);
                    step = 12;
                } else if (step == 12 && !vb->busy()) {
                    check("second video BIOS goes into a free place and is chosen", QString(vb->inCard()->slot[1].name) == "uitest 0" && vb->inCard()->chosen == 1);
                    vb->rename(1, QString::fromUtf8("Grün & a much too long name"));
                    step = 13;
                } else if (step == 13 && !vb->busy()) {
                    check("renamed: plain letters, at most 24", QString::fromLatin1(vb->inCard()->slot[1].name, 24) == "Gr?n & a much too long n");
                    vb->startAt(-1);                  // the same file again: only chosen, not stored twice
                    step = 14;
                } else if (step == 14 && !vb->busy()) {
                    check("the same file is not stored twice", !vb->inCard()->slot[2].name[0]);
                    vb->removeFromCard(1);
                    step = 15;
                } else if (step == 15 && !vb->busy()) {
                    check("the chosen one can't be deleted", vb->inCard()->slot[1].name[0]);
                    for (int i : {0, 2}) QFile::remove(VideoBios::folder() + QString("/uitest_%1.bin").arg(i));
                    menuBefore = mn->ready() ? mn->value(CardMenu::Serial) : -1;
                    check(qPrintable(QString("menu lines as the card has them (%1 %2 %3 %4 %5)").arg(mn->ready()).arg(mn->value(CardMenu::Video)).arg(menuBefore).arg(mn->value(CardMenu::Floppy)).arg(mn->value(CardMenu::Hdd))), mn->ready() && mn->value(CardMenu::Video) == 1 && menuBefore == 1 && mn->value(CardMenu::Floppy) == 0 && mn->value(CardMenu::Hdd) == 3);
                    mn->setOn(true);
                    mn->choose(CardMenu::Video, 0);
                    mn->choose(CardMenu::Boot, 1);
                    mn->choose(CardMenu::Hdd, 2);
                    mn->choose(CardMenu::Serial, 3);
                    mn->choose(CardMenu::Floppy, 0);
                    mn->choose(CardMenu::Screens, 2);
                    mn->save();
                    step = 16;
                } else if (step == 16 && !mn->busy()) {
                    check(qPrintable("saved: " + mn->message()), mn->message().startsWith("Saved") && w.findChild<Simulator *>()->saved == 1);
                    n = 0;
                    step = 17;
                } else if (step == 17 && n > 30) {     // asked again meanwhile: these are the card's values, not the boxes'
                    check("the card has the new lines", !mn->edited() && mn->value(CardMenu::Video) == 0 && mn->value(CardMenu::Boot) == 1 && mn->value(CardMenu::Hdd) == 2 && mn->value(CardMenu::Serial) == 3 && mn->value(CardMenu::Floppy) == 0 && mn->value(CardMenu::Screens) == 2);
                    com->setOn(false);           // another panel's change must not switch the menu off
                    mn->key('X'); mn->key(2); mn->key(5);
                    n = 0;
                    step = 18;
                } else if (step == 18 && n > 30) {
                    check("menu keys reach the card", w.findChild<Simulator *>()->menuKeys == QByteArray("X\x02\x05"));
                    check("the menu stays on when another panel changes something", mn->value(CardMenu::Serial) == 0 && mn->isOn());
                    // documentation: imported, refused
                    {
                        auto *dp = w.findChild<DocsPanel *>();
                        put("notes.txt", 100); put("board.exe", 100); put("fake.pdf", 100);
                        const int k = int(DocsPanel::kinds().indexOf("Schematics"));
                        QDir(DocsPanel::folder(k)).removeRecursively();
                        const QStringList no = dp->import(k, {dir.path() + "/notes.txt", dir.path() + "/board.exe", dir.path() + "/fake.pdf"});
                        check("documentation: text file in, other types and a false PDF refused", dp->count(k) == 1 && no.size() == 2 && !dp->count(k + 1));
                        QDir(DocsPanel::folder(k)).removeRecursively();
                    }
                    // the simulated PC starts with the card's own BIOS
                    w.findChild<Simulator *>()->newCard(true);
                    for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == MainWindow::tr("PC on")) b->click();
                    n = 0;
                    step = 19;
                } else if (step == 19 && sm()->cardBios().stage() == CardBiosSim::First) {
                    check("simulated PC: card BIOS screen first", !sm()->cardPicture().isNull());
                    w.findChild<ScreenPanel *>()->takeKeyboard();
                    rp->remoteTap(0, 0x1B);           // X, as typed into the picture
                    step = 20;
                } else if (step == 20 && sm()->cardBios().stage() == CardBiosSim::Menu) {
                    for (uint8_t u : {0x4F, 0x51, 0x51, 0x51, 0x51, 0x4F, 0x52, 0x52, 0x52, 0x52, 0x52, 0x52}) rp->remoteTap(0, u);   // plain video BIOS, floppy on, six up: Save and restart
                    n = 0;
                    step = 21;
                } else if (step == 21 && n > 5 && n < 40 && sm()->cardBios().set().floppy == 1) {
                    check("X menu: lines changed with the keyboard", sm()->cardBios().set().video == 1);
                    rp->remoteTap(0, 0x28);
                    n = 40;
                    step = 22;
                } else if (step == 22 && n > 80) {
                    check("saved there, seen here", mn->value(CardMenu::Video) == 1 && mn->value(CardMenu::Floppy) == 1 && sm()->cardBios().stage() != CardBiosSim::Menu);
                    check("network: short line, address by DHCP", net->line() == "Ethernet 192.168.1.77 (DHCP)" && net->good());
                    net->useFixed("192.168.1.50", "255.255.255.0", "192.168.2.1");
                    n = 0;
                    step = 23;
                } else if (step == 23 && n > 5) {
                    check("impossible gateway refused", net->message().contains("gateway") && net->line().contains("(DHCP)"));
                    net->useFixed("192.168.1.50", "255.255.255.0", "192.168.1.1");
                    n = 0;
                    step = 24;
                } else if (step == 24 && n > 5) {
                    check("fixed address", net->line() == "Ethernet 192.168.1.50 (fixed)");
                    net->useAutomatic();
                    net->join("simulated-2", "wrong password");
                    n = 0;
                    step = 25;
                } else if (step == 25 && n > 30) {
                    check("Wi-Fi: a wrong password is told, no second address", net->line() == "Ethernet 192.168.1.77 (DHCP)" && [net] { for (auto *l : net->findChildren<QLabel *>()) if (l->text().contains("password was not accepted")) return true; return false; }());
                    net->join("simulated-2", "right password");
                    n = 0;
                    step = 26;
                } else if (step == 26 && n > 30) {
                    check("Wi-Fi joined: both addresses", net->line() == "Ethernet 192.168.1.77 (DHCP)   Wi-Fi 192.168.1.88 (DHCP)" && w.findChild<QPushButton *>("netLine")->text() == net->line());
                    check("the password is in no text of the window", [net] { for (auto *l : net->findChildren<QLineEdit *>()) if (l->text().contains("password")) return false; return true; }());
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
    // Test hook: the floppy cable by hand and the trigger pins in the logic analyser, with the simulated card
    // test software: the library, adding, the disks made from it
    if (qEnvironmentVariableIsSet("ATXOVP_TEST_LIBRARY")) {
        int bad = 0;
        const auto check = [&bad](const char *what, bool ok) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); std::fflush(stdout); bad += !ok; };
        QTemporaryDir dir;
        const auto put = [&](const QString &n, const QByteArray &d) { QFile f(dir.path() + "/" + n); return f.open(QIODevice::WriteOnly) && f.write(d) == d.size(); };
        const auto read = [](const QString &f) { QFile q(f); return q.open(QIODevice::ReadOnly) ? q.readAll() : QByteArray("?"); };
        const auto on = [](const QString &image, const char *name) {
            FatImage im; std::string e; std::vector<FatEntry> l; std::vector<uint8_t> d;
            if (im.open(std::filesystem::path(image.toStdU16String()), false, e) && im.list(FatImage::Root, l, e)) for (const auto &x : l) if (x.name == name) im.read(x, d, e);
            return QByteArray(reinterpret_cast<const char *>(d.data()), qsizetype(d.size()));
        };
        QDir(SoftLib::folder()).removeRecursively();
        auto *lib = w.findChild<SoftLib *>();
        auto *fp = w.findChild<FloppyPanel *>();
        auto *hp = w.findChild<HddPanel *>();
        fp->box()->quiet = hp->box()->quiet = true;
        QString err;
        const auto id = [&](const QString &name) { for (const auto &i : lib->items()) if (i.name == name) return i.id; return QString("-"); };
        const qsizetype own = lib->items().size();
        check("seven entries come with the app", own == 7);
        check("nothing ticked: refused", !lib->give(&err) && !err.isEmpty());
        lib->tick({"BRDISK.COM", "TESTBUS.COM"});
        check("two programs onto a floppy", lib->give(&err));
        const QString f1 = fp->box()->file();
        check("smallest size, in drive A", QFileInfo(f1).size() == 360 * 1024 && f1.startsWith(SoftLib::disks()));
        check("the programs are on it, unchanged", on(f1, "BRDISK.COM") == read(":/library/BRDISK.COM") && on(f1, "TESTBUS.COM").size() > 100 && on(f1, "TESTDISK.TXT").contains("BRDISK"));
        check("the floppy panel is open", w.findChild<Workspace *>()->isOpen("floppy"));
        const QByteArray was = read(f1);
        check("again: a new file, the first stays", lib->give(&err) && fp->box()->file() != f1 && read(f1) == was);
        put("CDROM.SYS", QByteArray(9000, 's')); put("tool.zip", "PK"); put("game.img", QByteArray(720 * 1024, 'i')); put("disk.ima", QByteArray(5000, 'x'));
        QDir(dir.path()).mkpath("DIAG/SUB"); put("DIAG/RUN.EXE", QByteArray(400000, 'r')); put("DIAG/SUB/A.DAT", "a");
        check("driver, folder and image added", lib->add({dir.path() + "/CDROM.SYS", dir.path() + "/DIAG", dir.path() + "/game.img"}, &err) && lib->items().size() == own + 3);
        check("ZIP: refused with a reason", !lib->add({dir.path() + "/tool.zip"}, &err) && err.contains("tool.zip") && !err.isEmpty() && lib->items().size() == own + 3);
        check("a folder that holds the library: refused", !lib->add({QFileInfo(SoftLib::folder()).path()}, &err) && lib->items().size() == own + 3);
        check("a missing file: refused", !lib->add({dir.path() + "/none.com"}, &err));
        SoftLib::Kind kd = SoftLib::Program, ki = SoftLib::Program;
        for (const auto &i : lib->items()) { if (i.name == "CDROM") kd = i.kind; if (i.name == "game") ki = i.kind; }
        check("kinds recognised", kd == SoftLib::Driver && ki == SoftLib::Disk);
        lib->describe(id("CDROM"), "CD driver", "for the test drive");
        { SoftLib again(fp, hp); bool f = false; for (const auto &i : again.items()) f |= i.name == "CD driver" && i.note == "for the test drive" && i.size == 9000; check("kept for the next start", f && again.items().size() == own + 3); }
        lib->tick({id("CD driver"), id("DIAG")});
        check("folder and driver: next size up", lib->give(&err) && QFileInfo(fp->box()->file()).size() == 720 * 1024 && fp->box()->names().contains("DIAG") && on(fp->box()->file(), "CDROM.SYS").size() == 9000 && on(fp->box()->file(), "TESTDISK.TXT").contains("DEVICE=CDROM.SYS"));
        lib->setTarget(true, false);
        check("the same onto a hard disk", lib->give(&err) && hp->box()->names().contains("DIAG") && on(hp->box()->file(), "CDROM.SYS").size() == 9000);
        check("no DOS in the library: can't be asked to start the PC", !lib->hasDos());
        lib->tick({id("game"), "BRDISK.COM"});
        check("image together with others: refused", !lib->give(&err));
        lib->tick({id("game")});
        check("a disk image: drive A gets a copy", lib->give(&err) && fp->box()->file().endsWith("game.img") && !fp->box()->file().startsWith(dir.path()) && read(fp->box()->file()) == read(dir.path() + "/game.img"));
        const QString k = qEnvironmentVariable("ATXOVP_TEST_LIBRARY");   // a folder with FreeDOS's two files, or 1 = stand-ins
        QString dos = k;
        if (!QFile::exists(k + "/KERNEL.SYS")) { dos = dir.path(); put("KERNEL.SYS", QByteArray(46000, 'k')); put("COMMAND.COM", QByteArray(66000, 'c')); }
        check("FreeDOS: one entry from two files", lib->add({dos + "/KERNEL.SYS", dos + "/COMMAND.COM"}, &err) && lib->hasDos() && lib->items().size() == own + 4);
        lib->tick({"BRDISK.COM"});
        for (int hard = 0; hard < 2; hard++) {
            lib->setTarget(hard, true);
            const bool ok = lib->give(&err);
            const QString f = hard ? hp->box()->file() : fp->box()->file();
            const QByteArray d = read(f);
            check(hard ? "hard disk that starts the PC" : "floppy that starts the PC", ok && d.contains("No KERNEL.SYS") && on(f, "AUTOEXEC.BAT").contains("ECHO OFF") && on(f, "COMMAND.COM") == read(dos + "/COMMAND.COM"));
            if (QFile::exists(k + "/KERNEL.SYS")) { const QString to = QString("/tmp/lib_%1.img").arg(hard ? "hard" : "floppy"); QFile::remove(to); QFile::copy(f, to); }
        }
        put("BIG.EXE", QByteArray(3000000, 'b'));
        lib->add({dir.path() + "/BIG.EXE"}, &err);
        lib->setTarget(false, false);
        lib->tick({id("BIG")});
        const QStringList before = QDir(SoftLib::disks()).entryList(QDir::Files);
        check("too much for a floppy: refused, nothing left behind", !lib->give(&err) && !err.isEmpty() && QDir(SoftLib::disks()).entryList(QDir::Files) == before);
        QDir(dir.path()).mkpath("two"); put("two/BRDISK.COM", "other");
        lib->add({dir.path() + "/two/BRDISK.COM"}, &err);
        lib->tick({"BRDISK.COM", id("BRDISK")});
        check("two with the same name: refused", !lib->give(&err) && !err.isEmpty());
        check("what comes with the app can't be removed", !lib->remove("BRDISK.COM"));
        const QString gone = id("BIG");
        check("removed, with its copy; the user's file stays", lib->remove(gone) && !QFile::exists(SoftLib::folder() + "/" + gone) && QFile::exists(dir.path() + "/BIG.EXE"));
        QDir(SoftLib::folder()).removeRecursively();
        std::printf("%d failed\n", bad);
        return bad ? 1 : 0;
    }
    // Test hook: a folder as a hard disk, read by the simulated PC
    if (qEnvironmentVariableIsSet("ATXOVP_TEST_FOLDER")) {
        QTemporaryDir dir;
        const QString root = dir.path() + "/share";
        QDir().mkpath(root + "/GAMES/old");
        const auto put = [&](const QString &n, const QByteArray &d) { QFile f(root + "/" + n); return f.open(QIODevice::WriteOnly) && f.write(d) == d.size(); };
        const auto get = [&](const QString &n) { QFile f(root + "/" + n); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("?"); };
        put("README.TXT", "first"); put("GAMES/A long name.dat", QByteArray(300000, 'g')); put("GAMES/old/EMPTY", {}); put("desktop.ini", "x");
        auto *hs = w.findChild<HddServer *>();
        auto *hp = w.findChild<HddPanel *>();
        auto *fd = hp->folder();
        hp->box()->quiet = true;
        const auto act = [&w](const QString &t) { for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == t) { b->click(); return; } };
        // a file as the test PC finds it on its disk
        const auto onDisk = [&hs](const char *name) {
            FatImage im; std::string e; std::vector<FatEntry> l; std::vector<uint8_t> d;
            if (im.open(std::filesystem::path(hs->file().toStdU16String()), false, e) && im.list(FatImage::Root, l, e)) for (const auto &x : l) if (x.name == name) im.read(x, d, e);
            return QByteArray(reinterpret_cast<const char *>(d.data()), qsizetype(d.size()));
        };
        int step = 0, n = 0, bad = 0;
        QString first, used;
        QByteArray was;
        const auto check = [&bad](const char *what, bool ok) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); std::fflush(stdout); bad += !ok; };
        QString err;
        check("the folder with the app's own copies: refused", !fd->use(QFileInfo(FolderDisk::place()).path(), &err) && !err.isEmpty());
        check("no such folder: refused", !fd->use(dir.path() + "/none", &err));
        check("folder taken", hp->useFolder(root));
        const auto got = [&](const QString &n) { QFile f(fd->saves() + "/" + n); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("?"); };
        bool late = false;
        // the PC writes files: made in a second image, and the sectors that differ sent as the card sends them
        const auto pcWrites = [&](const QList<QPair<QString, QByteArray>> &files, const char *folder) {
            const QString t = dir.path() + "/pc.img", one = dir.path() + "/one";
            QFile::remove(t); QFile::copy(hs->file(), t);
            { FatImage im; std::string e; uint32_t made; im.open(std::filesystem::path(t.toStdU16String()), true, e);
              for (const auto &x : files) { QFile f(one); if (f.open(QIODevice::WriteOnly)) f.write(x.second); f.close(); im.add(FatImage::Root, std::filesystem::path(one.toStdU16String()), x.first.toStdString(), false, e); }
              if (folder) im.makeFolder(FatImage::Root, folder, false, made, e); }
            QFile a(hs->file()), b(t);
            if (!a.open(QIODevice::ReadOnly) || !b.open(QIODevice::ReadOnly)) return;
            for (uint32_t l = 0; !b.atEnd(); l++) {
                const QByteArray s = b.read(512);
                if (s == a.read(512)) continue;
                aop_hdd_data_t d{};
                d.lba = l;
                Frame f{};
                f.hdr.src = AOP_NODE_ISA; f.hdr.type = AOP_HDD_WRITE;
                f.payload = QByteArray(reinterpret_cast<const char *>(&d), sizeof d) + s;
                hs->onFrame(f);
            }
        };
        QTimer tm;
        QObject::connect(&tm, &QTimer::timeout, &w, [&] {
            if (++n > 400) { check(qPrintable(QString("in time (step %1)").arg(step)), false); QApplication::exit(1); return; }
            const auto next = [&] { step++; n = 0; };
            switch (step) {
            case 0: if (fd->shown()) {
                        check("copy made: names, a folder, no desktop.ini", hp->box()->names().size() == 2 && onDisk("README.TXT") == "first" && fd->files() == 3 && fd->leftOut().isEmpty());
                        check("the PC may write; there is no folder for its files yet", !hs->readOnly() && !QFileInfo::exists(fd->saves()));
                        act(MainWindow::tr("Connect"));
                        next();
                    } break;
            case 1: if (hs->state() == HddServer::Off) { hs->setRunning(true); act(MainWindow::tr("Power ON")); next(); } break;
            case 2: if (hs->inUse() && hs->status().reads > 100) {
                        check("the simulated PC reads it, no errors", hs->status().errors == 0);
                        first = hs->file();
                        pcWrites({{"README.TXT", "changed by the PC"}, {"DUMP.BIN", QByteArray(9000, 'D')}}, "LOGS");
                        next();
                    } break;
            case 3: if (!fd->saving() && fd->saved() == 2) {
                        check("the PC's files are in the second folder", got("README.TXT") == "changed by the PC" && got("DUMP.BIN") == QByteArray(9000, 'D') && QFileInfo(fd->saves() + "/LOGS").isDir() && QDir(fd->saves()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).size() == 3);
                        check("the folder itself is as it was", get("README.TXT") == "first" && !QFileInfo::exists(root + "/DUMP.BIN"));
                        check("saving is no change of the folder", !fd->waiting() && !fd->working());
                        QFile f(fd->saves() + "/README.TXT");
                        if (f.open(QIODevice::WriteOnly)) f.write("mine, by hand");
                        f.close();
                        pcWrites({{"README.TXT", "the PC once more"}}, nullptr);
                        next();
                    } break;
            case 4: if (!fd->saving() && fd->saved() == 3) {
                        check("a saved file the user changed is not written over", got("README.TXT") == "mine, by hand" && got("README (2).TXT") == "the PC once more");
                        QFile::remove(fd->saves() + "/README.TXT"); QFile::remove(fd->saves() + "/README (2).TXT");
                        put("GAMES/old/EMPTY", "e");
                        next();
                    } break;
            case 5: if (fd->waiting()) {
                        pcWrites({{"LATE.TXT", "just before the restart"}}, nullptr);
                        late = true;
                        put("README.TXT", "second one"); put("NEW.TXT", "n");
                        next();
                    } break;
            case 6: if (fd->waiting() && !fd->saving() && n > 60) { check("written just before the restart: saved", late && got("LATE.TXT") == "just before the restart"); check("folder changed: the PC keeps the old copy while it runs", hs->file() == first && onDisk("README.TXT") == "the PC once more"); next(); } break;
            case 7: if (n == 20) check("still the old copy", hs->file() == first && fd->waiting());
                    if (n == 21) emit hp->restartWanted();
                    if (n > 21 && !fd->waiting()) { check("after the PC's restart: the new copy", hs->file() != first && onDisk("README.TXT") == "second one"); check("with everything the PC saved before", onDisk("LATE.TXT") == "just before the restart" && onDisk("DUMP.BIN").size() == 9000); next(); } break;
            case 8: if (hs->inUse() && n > 60) {
                        // the card says that the PC had already started with the older copy
                        const QString now = hs->file();
                        aop_hdd_status_t s = hs->status();
                        const QByteArray p = QFileInfo(first).absoluteFilePath().toUtf8();
                        s.disk.sectors = uint32_t(QFileInfo(first).size() / 512);
                        s.disk.id = aop_crc32(reinterpret_cast<const uint8_t *>(p.constData()), size_t(p.size()), 0) ^ s.disk.sectors;
                        s.in_use = 1;
                        Frame f{};
                        f.hdr.src = AOP_NODE_ISA; f.hdr.type = AOP_HDD_STATUS;
                        f.payload = QByteArray(reinterpret_cast<const char *>(&s), sizeof s);
                        hs->onFrame(f);
                        check("a PC that still uses the older copy keeps getting it", hs->file() == first && first != now);
                        next();
                    } break;
            case 9: if (!hs->inUse() || hs->file() == first) break;     // the real status is back
                    used = hs->file();
                    hs->setLink(nullptr);                            // the cable is pulled out while the PC runs, and the folder changes twice
                    put("ONE.TXT", "1"); next(); break;
            case 10: if (hs->file() != used) {
                        QFile q(used); q.open(QIODevice::ReadOnly);
                        was = QCryptographicHash::hash(q.readAll(), QCryptographicHash::Sha1);
                        put("TWO.TXT", "2"); next();
                    } break;
            case 11: if (n > 150) {
                        QFile q(used); q.open(QIODevice::ReadOnly);
                        check("card unplugged: the copy the PC was reading is not touched", QCryptographicHash::hash(q.readAll(), QCryptographicHash::Sha1) == was && hs->file() != used);
                        act(MainWindow::tr("Disconnect")); act(MainWindow::tr("Connect")); next();
                    } break;
            case 12: if (n == 20) act(MainWindow::tr("Power OFF"));
                    if (n > 20 && onDisk("TWO.TXT") == "2") { check("card back, PC off: the newest copy", hs->file() == used); next(); } break;
            case 13: if (n == 1) act(MainWindow::tr("Power OFF"));
                    if (!hs->inUse() && n > 20 && !fd->waiting()) {
                        check("PC off: the newer copy again", onDisk("NEW.TXT") == "n");
                        const QString keep = fd->saves();
                        pcWrites({{"QUIT.TXT", "q"}}, nullptr);
                        { FolderDisk two(hs); }                      // as after a crash: another one finds the mark and saves
                        check("app killed before it saved: done at the next start", QFileInfo(keep + "/QUIT.TXT").size() == 1 && fd->saving());
                        fd->stop();
                        check("written just before the app closes: saved", QFileInfo(keep + "/QUIT.TXT").size() == 1 && !fd->saving());
                        QSettings().setValue("hdd/folder", root);
                        fd->resume();
                        check("next start of the app: the same folder", fd->folder() == root && fd->shown());
                        QDir(root).removeRecursively(); next();
                    } break;
            case 14: if (!fd->error().isEmpty()) {
                        check("folder gone: told, the last copy stays", onDisk("NEW.TXT") == "n");
                        QDir().mkpath(dir.path() + "/big");
                        QFile b(dir.path() + "/big/BIG.BIN");
                        check("a folder that is too large", b.open(QIODevice::WriteOnly) && b.resize(600ll << 20) && hp->useFolder(dir.path() + "/big"));
                        next();
                    } break;
            case 15: if (!fd->error().isEmpty()) {
                        check(qPrintable("told, and the folder before is not shown in its place: " + fd->error()), hs->file().isEmpty() && !fd->shown());
                        QFile b(dir.path() + "/big/BIG.BIN");
                        if (b.open(QIODevice::WriteOnly)) b.write("small now");
                        next();
                    } break;
            case 16: if (fd->shown()) {
                        check("smaller again: taken by itself", onDisk("BIG.BIN") == "small now" && fd->error().isEmpty());
                        used = hs->file();
                        Frame f{};                                   // the PC wipes the partition table
                        f.hdr.src = AOP_NODE_ISA; f.hdr.type = AOP_HDD_WRITE;
                        f.payload = QByteArray(int(sizeof(aop_hdd_data_t)) + 512, char(0));
                        hs->onFrame(f);
                        next();
                    } break;
            case 17: if (hs->file() != used && fd->shown()) {
                        check("disk wiped by the PC: kept aside, and a new copy", onDisk("BIG.BIN") == "small now" && QFileInfo::exists(FolderDisk::place() + "/unreadable.img") && QFile(dir.path() + "/big/BIG.BIN").size() == 9);
                        QString e;
                        hs->open({}, &e); next();
                    } break;
            case 18: if (n > 5) { check("closed: the folder is no longer used", fd->folder().isEmpty() && QSettings().value("hdd/folder").toString().isEmpty());
                        std::printf("folder disk test: %s\n", bad ? "FAIL" : "ok"); std::fflush(stdout); QApplication::exit(bad ? 1 : 0); } break;
            }
        });
        tm.start(100);
        return app.exec();
    }
    // Test hook: the SID tester with every simulated chip, and above all: when 12 V may be switched on
    if (qEnvironmentVariableIsSet("ATXOVP_TEST_SID")) {
        int bad = 0;
        QStringList failed;
        const auto check = [&](const QString &what, bool ok) { if (!ok) failed << what; std::printf("%s %s\n", ok ? "ok  " : "FAIL", qPrintable(what)); std::fflush(stdout); bad += !ok; };
        const auto states = [](const SidTest &t) { QString s; for (const auto &l : t.lines()) s += "GBLS"[l.state]; return s; };
        for (int chip = 0; chip < SidSim::COUNT; chip++) for (int say = 0; say < 3; say++) for (int yes = 0; yes < 2; yes++) {
            SidSim b(chip);
            bool asked = false;
            QString s, text;
            {
                SidTest t(&b, SidTest::Say(say));
                SidTest::Next n;
                int guard = 0;
                while ((n = t.step()) != SidTest::Done && ++guard < 50) if (n == SidTest::Ask12) { asked = true; t.answer12(yes); }
                s = states(t);
                for (const auto &l : t.lines()) text += l.what + ": " + l.text + "\n";
                text += t.verdict();
            }
            const bool old = chip == SidSim::Good6581 || chip == SidSim::Silent2 || chip == SidSim::NoEnvelope3 || chip == SidSim::NoJumper, may = old && say == SidTest::Is6581;
            const QString who = QString("%1, user says %2, %3").arg(SidSim::name(chip)).arg(say).arg(yes ? "yes" : "no");
            check(who + ": 12 V only when all three agree", asked == may && b.highest() == ((chip >= SidSim::ChipTurned && chip != SidSim::Empty) || chip == SidSim::Shorted || chip == SidSim::Unplugged ? 0 : (may && yes && chip != SidSim::NoJumper) || chip == SidSim::Wrong12 ? 12 : 9));
            check(who + ": off at the end, or the user is told", (b.volts() == 0 && b.millivolts() < 100) != (chip == SidSim::BenchOn || chip == SidSim::StaysOn) && text.contains("PULL THE USB PLUG") == (b.millivolts() >= 1000));
            check(who + ": lines never used without supply", !b.drivenOff());
            const bool full = may && yes;
            QString want;
            switch (chip) {
            case SidSim::Good6581: want = QString(say == 2 ? "GGL" : "GGG") + (full ? "GGGGGGGG" : "GGS"); break;
            case SidSim::Good8580: want = QString(say == 1 ? "GGL" : "GGG") + "GGGGGGG"; break;
            case SidSim::StaysOn: want = QString(say == 1 ? "GGL" : "GGG") + "GGGGGGGB"; break;
            case SidSim::Silent2: want = QString(say == 2 ? "GGL" : "GGG") + (full ? "GGGGBGGG" : "GGS"); break;
            case SidSim::NoFilter: want = QString(say == 1 ? "GGL" : "GGG") + "GGGGGBG"; break;
            case SidSim::NoEnvelope3: want = QString(say == 2 ? "GGL" : "GGG") + (full ? "GGBGGGGG" : "GBS"); break;
            case SidSim::NoJumper: want = QString(say == 2 ? "GGL" : "GGG") + (full ? "LGGS" : "GGS"); break;
            case SidSim::StuckD3: case SidSim::Dead: case SidSim::Empty: want = "GB"; break;
            default: want = "B";
            }
            if (chip < SidSim::CardTurned) want = chip == SidSim::Shorted || chip == SidSim::ChipTurned || chip == SidSim::BenchOn ? "GB" : "GG" + want;
            check(who + ": nothing driven unless the card is the right way round", !b.drivenBlind());
            if (chip >= SidSim::CardTurned) check(who + ": refuses and says why", text.contains("Nothing was switched on") && text.contains(chip == SidSim::CardTurned ? "WRONG WAY ROUND" : chip == SidSim::CardOut ? "not plugged into" : "not clear") && text.endsWith("Not started."));
            if (chip == SidSim::ChipTurned || chip == SidSim::ChipMissed) check(who + ": check pin 1", text.contains("Check pin 1"));
            if (chip == SidSim::ChipTurned || chip == SidSim::Shorted) check(who + ": never switched on", b.highest() == 0 && text.contains("Nothing was switched on") && text.endsWith("Not started."));
            check(who + ": never says that the chip is the right way round", !text.contains("Chip: It is the right") && text.contains("No sign of a backwards chip") == s.startsWith("GG"));
            check(who + ": verdict", s == want);
            if (s != want) std::printf("%s, not %s\n", qPrintable(s), qPrintable(want));
            if (say == 1 && yes) std::printf("%s\n", qPrintable(text));
            if (chip == SidSim::Wrong12) check(who + ": danger is told", text.contains("DANGER, switched off") && text.endsWith("the supply is not right."));
            if (chip == SidSim::High9 || chip == SidSim::ChipMissed) check(who + ": says it was switched off", text.contains("Switched off"));
            if (chip == SidSim::StaysOn) check(who + ": the board is blamed, not the chip", text.contains("The board has a fault"));
            if (chip == SidSim::StuckD3) check(who + ": names the line", text.contains("D3 always low (pin 18)"));
        }
        int right = 0;
        for (int v = 0; v < 16; v++) right += SidTest::seat({SidLines{!!(v & 1), !!(v & 2), !!(v & 4), !!(v & 8)}}) == SidTest::Right;
        check("only one of the 16 line states is the right way round", right == 1 && SidTest::seat({}) != SidTest::Right);
        check("one different read: not clear", SidTest::seat({SidLines{false, false, false, true}, SidLines{false, true, false, true}}) == SidTest::Unclear);
        auto *p = w.findChild<SidPanel *>();
        w.findChild<Workspace *>()->applyLayout({"sid"});
        const auto press = [&w](const char *text) { for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == text) { b->click(); return; } };
        const auto wait = [](int ms) { QEventLoop l; QTimer::singleShot(ms, &l, &QEventLoop::quit); l.exec(); };
        const auto done = [&] { for (int i = 0; i < 600 && p->running(); i++) wait(100); return !p->running(); };
        p->setReady(true);
        p->start();
        check("without the simulated card: does not start", !p->running());
        press("Connect");
        wait(1500);
        p->choose(SidTest::Is6581, SidSim::Good6581);
        p->start();
        check("not before the box is ticked", !p->running());
        for (auto *c : p->findChildren<QCheckBox *>()) {
            if (c->text().contains("record")) continue;
            p->setReady(true); c->setChecked(false); p->start();
            check("both boxes are needed: " + c->text(), !p->running());
        }
        p->setReady(false);
        for (auto *b : p->findChildren<QComboBox *>()) {
            const int was = b->currentIndex();
            for (const int d : {-120, 120}) { QWheelEvent e(QPointF(5, 5), b->mapToGlobal(QPointF(5, 5)), {}, {0, d}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false); QApplication::sendEvent(b, &e); if (b->currentIndex() != was) break; }
            check("the wheel does not change: " + b->currentText(), b->currentIndex() == was);
        }
        int asked = 0;
        p->allow12 = [&asked] { asked++; return true; };
        p->setReady(true); p->start();
        check("runs in the panel, asks once, good", p->running() && done() && asked == 1 && p->report().contains("The chip is good") && p->highest() == 12);
        p->start();
        check("next chip: has to be ticked again", !p->running());
        p->choose(SidTest::Is6581, SidSim::Good8580); p->setReady(true); p->start();
        check("8580 sold as a 6581: no question, no 12 V", done() && asked == 1 && p->highest() == 9 && p->report().contains("may be false"));
        p->allow12 = [p] { p->stop(); return true; };
        p->choose(SidTest::Is6581, SidSim::Good6581); p->setReady(true); p->start();
        check("switched off during the question: no 12 V", done() && p->highest() == 9 && p->report().contains("Stopped before"));
        for (const bool esc : {true, false}) {                    // the real question: Esc is E-STOP, "no" goes on at 9 V
            p->allow12 = nullptr;
            int seen = 0, stops = 0;
            QTimer t;
            QObject::connect(&t, &QTimer::timeout, &w, [&] {
                auto *b = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                if (!b || seen++) return;
                if (esc) QMetaObject::invokeMethod(b->findChild<QShortcut *>(), "activated"); else b->button(QMessageBox::No)->click();
            });
            const auto c = QObject::connect(p, &SidPanel::estopWanted, &w, [&stops] { stops++; });
            t.start(300);
            p->choose(SidTest::Is6581, SidSim::Good6581); p->setReady(true); p->start();
            check(esc ? "Esc in the 12 V question: E-STOP, chip off" : "No in the 12 V question: goes on at 9 V", done() && seen && stops == int(esc) && p->highest() == 9 && p->report().contains("Stopped before") == esc);
            QObject::disconnect(c);
        }
        p->choose(SidTest::Is8580, SidSim::Good8580); p->setReady(true); p->start(); wait(400);
        check("E-STOP switches the chip off", p->running());
        press("E-STOP (Esc)");
        check("E-STOP: off, and it says so", !p->running() && p->report().contains("Stopped before"));
        p->setReady(true);
        check("next chip: the old result is gone", !p->report().contains("Stopped before") && !p->report().contains("Supply"));
        p->start(); wait(200);
        w.findChild<Workspace *>()->show("power");
        w.findChild<Workspace *>()->setOwnWindow("sid", true);
        wait(100);
        check("another panel or its own window: test goes on", p->running() && p->isVisible());
        w.findChild<Workspace *>()->setOwnWindow("sid", false);
        w.findChild<Workspace *>()->close("sid");
        wait(50);
        check("page closed: test ends", !p->running());
        w.findChild<Workspace *>()->show("sid");
        p->setReady(true); p->start(); wait(200); press("Disconnect");
        check("disconnected: test ends", !p->running());
        for (int width : {300, 420, 560, 700, 760, 820, 900, 1200}) {   // the warnings complete at every width the page can have
            QScrollArea a;
            SidPanel q;
            a.setWidgetResizable(true);
            a.setWidget(&q);
            a.resize(width, 600);
            a.show();
            for (int i = 0; i < 40 && (i < 1 || q.width() > a.viewport()->width()); i++) wait(50);
            check(QString("%1 wide: nothing cut off (%2)").arg(width).arg(q.width()), q.width() <= a.viewport()->width() || width < 560);
            a.takeWidget();
        }
        check("the test run is the list of SID chip compare", SidRun::hash() == 0x07da5628 && SidRun::run().samples == 1466767);
        {
            SidSim b(SidSim::Good8580);
            SidTest t(&b, SidTest::Is8580, true);
            for (int i = 0; i < 200 && t.step() != SidTest::Done; i++) if (i == 40) check("recording: the chip has power, 9 V", t.recording() && b.volts() == 9);
            check("recording: whole run, chip off after it", t.takeSound().size() == size_t(SidRun::run().samples) && !b.volts() && !b.drivenOff() && t.takeSound().empty());
        }
        auto *box = w.findChild<SidBox *>();
        auto *cat = box->catalog();
        const auto ready = [&] { for (int i = 0; i < 600 && cat->busy(); i++) wait(100); wait(100); return !cat->busy(); };
        box->showTab(1);
        check("demo chips are ready", ready() && cat->chips().size() == 6 && cat->chips()[5]->ready);
        box->compare("demo1", "demo6");
        check("dead voice is named: " + box->summary().simplified(), box->summary().contains("Voice 3 is dead on B"));
        box->compare("demo4", "demo5");
        check("near twins: " + box->summary().simplified(), box->summary().contains("Hard to tell apart"));
        box->compare("demo1", "demo4");
        check("6581 and 8580: " + box->summary().simplified(), box->summary().contains("Obviously different") && box->summary().contains("Filtered sounds are brighter on B"));
        QString file;
        box->ask = [&file](SidChip &c) { file = c.type + " " + c.caps; c.name = "My \"first\" chip"; c.caps = "22n"; return true; };
        press("Connect");
        wait(1500);
        box->showTab(0);
        p->allow12 = [] { return true; };
        p->choose(SidTest::Is6581, SidSim::Good6581); p->setSwitch(""); p->setReady(true); p->start();
        check("not before the switch position is chosen", !p->running());
        for (auto t : {SidTest::Unknown, SidTest::Is8580}) {
            p->choose(t, SidSim::Good8580); p->setSwitch("470p"); p->setReady(true); p->start();
            check("switch all OFF without a 6581: refused", !p->running());
        }
        {
            int q = 0;
            p->allow12 = [&q] { q++; return true; };
            p->choose(SidTest::Is6581, SidSim::Good6581); p->setSwitch("22n"); p->setReady(true); p->start();
            check("6581 with the switch all ON: 9 V, no question", done() && !q && p->highest() == 9 && p->report().contains("set all four levers OFF and test again"));
        }
        p->choose(SidTest::Is6581, SidSim::Good6581); p->setReady(true); p->setRecord(true); p->start();
        check("recorded through the page", done() && p->report().contains("test run is recorded") && p->highest() == 12);
        wait(300);
        check("asks for the name, with type and capacitors: " + file, file == "6581 470p" && ready() && cat->chips().size() == 7 && cat->chips()[0]->name == "My \"first\" chip" && cat->chips()[0]->ready);
        const QString id = cat->chips()[0]->id;
        {
            SidChip c = *cat->find(id);
            c.caps = "470p";
            check("a 6581 with 470 pF is as in a C64", SidCatalog::sameFilter(*cat->find("demo1"), c));
        }
        box->compare("demo1", id);
        check("other capacitors: filter left out: " + box->summary().simplified(), !box->summary().contains("Filtered sounds") && !box->summary().contains("Resonance") && !SidCatalog::sameFilter(*cat->find("demo1"), *cat->find(id)));
        {
            SidCatalog again;                                // as after the next start
            again.load();
            for (int i = 0; i < 600 && again.busy(); i++) wait(100);
            const auto c = again.find(id);
            check("kept on the disk", c && c->ready && c->pcm == cat->find(id)->pcm && c->name == "My \"first\" chip" && c->caps == "22n");
        }
        for (const char *b : {"Hear A", "Hear B", "Hear B", "Stop"}) { press(b); wait(150); }   // sound itself can't be checked here
        check("listening does not get in the way", !box->summary().isEmpty());
        QTemporaryDir dir;
        QString err;
        const auto put = [&dir](const QString &n, const QByteArray &d) { QFile f(dir.filePath(n)); f.open(QIODevice::WriteOnly); f.write(d); return f.fileName(); };
        {   // a recording with silence before it, stereo, 48 kHz, 24 bits, as a sound card makes it
            const auto &src = cat->find("demo2")->pcm;
            std::vector<float> x(30000, 0.f);
            for (qint16 v : src) x.push_back(v / 32767.f);
            x = SidRun::resample(x, 44100.0 * 44100 / 48000);
            QByteArray d;
            for (float v : x) for (int c = 0; c < 2; c++) { const int q = int(v * 8000000); d += char(q); d += char(q >> 8); d += char(q >> 16); }
            QByteArray h(44, 0);
            const auto u32 = [&h](int at, quint32 v) { qToLittleEndian(v, h.data() + at); };
            memcpy(h.data(), "RIFF", 4); u32(4, quint32(36 + d.size())); memcpy(h.data() + 8, "WAVEfmt ", 8); u32(16, 16); u32(20, 1 | 2 << 16); u32(24, 48000); u32(28, 48000 * 6); u32(32, 6 | 24 << 16); memcpy(h.data() + 36, "data", 4); u32(40, quint32(d.size()));
            box->ask = [](SidChip &c) { c.caps = "c64"; return true; };
            check("import of a WAV recording " + err, box->importFile(put("Sound card.wav", h + d), &err) && ready());
            box->compare("demo2", cat->chips()[1]->id);
            check("it is the same chip: " + cat->chips()[1]->name + " " + box->summary().simplified(), box->summary().contains("Hard to tell apart") && cat->chips()[1]->name == "Sound card");
            check("cut short: refused", !box->importFile(put("short.wav", h + d.left(d.size() / 2)), &err) && err.contains("stops"));
            check("silence: refused", !box->importFile(put("silent.wav", h + QByteArray(d.size(), 0)), &err) && err.contains("beeps"));
            check("not a WAV: refused", !box->importFile(put("x.wav", "hello"), &err) && !err.isEmpty());
            const auto &q = cat->find("demo3")->pcm;
            const QByteArray raw = QByteArray(reinterpret_cast<const char *>(q.data()), qsizetype(q.size() * 2)).toBase64();
            err.clear();
            check("backup of SID chip compare", box->importFile(put("b.json", "{\"app\":\"sid-chip-compare\",\"version\":1,\"chips\":[{\"id\":\"c1\",\"name\":\"Old one\",\"model\":\"6581\",\"pcm\":\"" + raw + "\"}]}"), &err) && ready() && cat->chips()[2]->name == "Old one" && cat->chips()[2]->pcm == q);
            check("other JSON: refused", !box->importFile(put("c.json", "{\"app\":\"x\"}"), &err) && err.contains("not a backup"));
        }
        check("demo chips can't be deleted, own ones can", !cat->remove("demo1", &err) && cat->remove(id, &err) && !QFile::exists(SidCatalog::folder() + "/" + id + ".wav") && !cat->find(id));
        cat->showDemos(false);
        check("demo chips hidden", cat->chips().size() == 2);
        for (int tab : {1, 2}) for (int width : {420, 560, 820, 1200}) {
            QScrollArea a;
            SidBox q;
            q.showTab(tab);
            a.setWidgetResizable(true);
            a.setWidget(&q);
            a.resize(width, 600);
            a.show();
            for (int i = 0; i < 20 && q.width() > a.viewport()->width(); i++) wait(50);
            check(QString("tab %1, %2 wide: nothing cut off (%3)").arg(tab).arg(width).arg(q.width()), q.width() <= a.viewport()->width() || width < 560);
            a.takeWidget();
        }
        std::printf("SID tester test: %s\n", bad ? qPrintable("FAIL: " + failed.join(" | ")) : "ok");
        return bad ? 1 : 0;
    }
    // Test hook: the bus fault test in its panel, with every fault of the simulated card
    if (qEnvironmentVariableIsSet("ATXOVP_TEST_BUSLINES")) {
        auto *t = w.findChild<FaultPanel *>();
        w.findChild<Workspace *>()->applyLayout({"faults"});
        static const char *const says[] = {"No fault found", "Held low: SD3 (contact A6)", "Held low: SA9 (contact A22)", "Always high: SD6 (contact A3)", "Joined together: SD1 (contact A8), SD2 (contact A7)", "Joined together: SA4 (contact A27), SA5 (contact A26)", "Held low: IOCHRDY (contact A10)",
                                           "never leaves reset", "No bus clock", "No 14.318 MHz clock", "starts and then stops", "restarts by itself", "Memory gave back wrong data", "never change: always FFh", "Nothing happens on the bus"};
        const int part = qEnvironmentVariableIntValue("ATXOVP_TEST_BUSLINES"), parts = qEnvironmentVariable("ATXOVP_TEST_PARTS", "1").toInt(), count = int(std::size(says));
        int at = part % parts, n = 0, bad = 0, step = 0;
        const auto check = [&bad](const QString &what, bool ok) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", qPrintable(what)); std::fflush(stdout); bad += !ok; };
        const auto press = [&w](const char *text) { for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == text) { b->click(); return; } };
        check("a text for every simulated fault", FaultPanel::simFaults().size() == count);
        QTimer tm;
        QObject::connect(&tm, &QTimer::timeout, &w, [&] {
            if (++n > 400) { check(QString("in time (step %1, case %2)").arg(step).arg(at), false); QApplication::exit(1); return; }
            switch (step) {
            case 0: if (n == 5) { t->start(); check("without a card: says so", !t->running() && t->report().contains("Connect the card")); press("Connect"); }
                    if (n == 10) press("Power ON");
                    if (n > 60) { step = 1; n = 0; } break;
            case 1: t->setSimFault(at); t->start(); check(FaultPanel::simFaults()[at].first + ": started", t->running()); step = 2; n = 0; break;
            case 2: if (t->running()) break;
                    check(FaultPanel::simFaults()[at].first, t->judged() && t->report().contains(says[at]) && (at || t->findings().empty()));
                    std::printf("%s\n\n", qPrintable(t->report()));
                    at += parts; n = 0; step = at < count ? 1 : 3; break;
            case 3: t->setSimFault(0); t->start(); step = 4; n = 0; break;
            case 4: if (n == 40) { w.findChild<CapturePanel *>()->start(); check("another recording ends the test, no verdict", !t->running() && !t->judged()); w.findChild<CapturePanel *>()->stop(); t->start(); }
                    if (n == 80) { press("Disconnect"); check("cable pulled: ends, no verdict", !t->running() && !t->judged());
                                   std::printf("bus fault test: %s\n", bad ? "FAIL" : "ok"); std::fflush(stdout); QApplication::exit(bad ? 1 : 0); } break;
            }
        });
        tm.start(50);
        return app.exec();
    }
    // Test hook: the automatic test of a real floppy drive, with good and faulty simulated drives
    if (qEnvironmentVariableIsSet("ATXOVP_TEST_DRIVE")) {
        using T = FloppyTest;
        struct Case { int fault, type, disk; T::Result r[T::ROWS]; T::Health h; const char *says; int drive = 0; };
        static const Case cases[] = {
            {Simulator::FloppyFine, 0, T::Writable, {T::Pass, T::Pass, T::Pass, T::Pass, T::Pass}, T::Good, "no step lost"},
            {Simulator::FloppyFine, 0, T::NotKnown, {T::Pass, T::Pass, T::Pass, T::Pass, T::Unknown}, T::Good, "alignment"},
            {Simulator::FloppyFine, 0, T::Protected, {T::Pass, T::Pass, T::Pass, T::Pass, T::Fail}, T::Faulty, "write on protected"},
            {Simulator::FloppyFine, 3, T::Writable, {T::Pass, T::Fail, T::Pass, T::Pass, T::Pass}, T::Faulty, "300 instead of 360"},
            {Simulator::FloppyNone, 0, T::Writable, {T::Unknown, T::Unknown, T::Unknown, T::Unknown, T::Unknown}, T::Incomplete, "No drive answers"},
            {Simulator::FloppySlow, 0, T::Writable, {T::Pass, T::Fail, T::Pass, T::Pass, T::Pass}, T::Faulty, "Too slow"},
            {Simulator::FloppyNearSlow, 0, T::Writable, {T::Pass, T::Worn, T::Pass, T::Pass, T::Pass}, T::WornOut, "close to its limits"},
            {Simulator::FloppyShaky, 0, T::Writable, {T::Pass, T::Fail, T::Pass, T::Pass, T::Pass}, T::Faulty, "not steady"},
            {Simulator::FloppyEmpty, 0, T::NotKnown, {T::Unknown, T::Unknown, T::Pass, T::Pass, T::Unknown}, T::Incomplete, "no disk in it"},
            {Simulator::FloppyEmpty, 0, T::Writable, {T::Unknown, T::Unknown, T::Pass, T::Pass, T::Unknown}, T::Incomplete, "no disk in it"},
            {Simulator::FloppyNoIndex, 0, T::NotKnown, {T::Unknown, T::Unknown, T::Pass, T::Pass, T::Unknown}, T::Incomplete, "put a disk in"},
            {Simulator::FloppyNoIndex, 0, T::Writable, {T::Fail, T::Unknown, T::Pass, T::Pass, T::Pass}, T::Faulty, "index sensor"},
            {Simulator::FloppyNoTrack0, 0, T::Writable, {T::Pass, T::Pass, T::Fail, T::Unknown, T::Pass}, T::Faulty, "track 0 sensor"},
            {Simulator::FloppyJammed, 0, T::Writable, {T::Pass, T::Pass, T::Fail, T::Unknown, T::Pass}, T::Faulty, "head carriage"},
            {Simulator::FloppyLosesIn, 0, T::Writable, {T::Pass, T::Pass, T::Pass, T::Fail, T::Pass}, T::Faulty, "of 79"},
            {Simulator::FloppyLosesOut, 0, T::Writable, {T::Pass, T::Pass, T::Pass, T::Fail, T::Pass}, T::Faulty, "on the way back"},
            {Simulator::Floppy40, 0, T::Writable, {T::Pass, T::Pass, T::Pass, T::Unknown, T::Pass}, T::Incomplete, "40 tracks"},
            {Simulator::Floppy40, 4, T::Writable, {T::Pass, T::Pass, T::Pass, T::Pass, T::Pass}, T::Good, "39 tracks"},
            {Simulator::FloppyWpStuck, 0, T::Writable, {T::Pass, T::Pass, T::Pass, T::Pass, T::Fail}, T::Faulty, "sensor or switch"},
            {Simulator::FloppyFine, 8, T::Writable, {T::Pass, T::Pass, T::Pass, T::Pass, T::Pass}, T::Good, "Select 0", 0},
            {Simulator::FloppyFine, 8, T::Writable, {T::Pass, T::Pass, T::Pass, T::Pass, T::Pass}, T::Good, "Select 2", 2},
            {Simulator::FloppyNoTrack0, 8, T::Writable, {T::Pass, T::Pass, T::Fail, T::Unknown, T::Pass}, T::Faulty, "track 0 sensor", 0},
        };
        auto *t = w.findChild<FloppyDebug *>()->test();
        auto *f = w.findChild<FloppyDebug *>()->lines();
        w.findChild<Workspace *>()->applyLayout({"fdebug"});
        int at = 0, n = 0, bad = 0, step = 0;
        const auto check = [&bad](const QString &what, bool ok) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", qPrintable(what)); std::fflush(stdout); bad += !ok; };
        const int part = qEnvironmentVariableIntValue("ATXOVP_TEST_DRIVE"), parts = qEnvironmentVariable("ATXOVP_TEST_PARTS", "1").toInt();   // several at the same time: every parts-th case
        at = part % parts;
        QTimer tm;
        QObject::connect(&tm, &QTimer::timeout, &w, [&] {
            auto *sim = w.findChild<Simulator *>();
            const int count = int(std::size(cases));
            if (++n > 700) { check(QString("in time (step %1, case %2)").arg(step).arg(at), false); QApplication::exit(1); return; }
            switch (step) {
            case 0: if (n == 5) for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == "Connect") b->click();
                    if (n > 20 && sim) { f->setWay(FloppyLines::Drive); step = 1; }
                    break;
            case 1: f->setType(cases[at].type); sim->setFloppyFault(cases[at].fault); sim->setFloppyHead(12); t->setDisk(cases[at].disk); t->refresh(); t->setDrive(cases[at].drive); sim->setFloppySelect0(cases[at].type == 8 && !cases[at].drive); t->start();
                    check(Simulator::floppyFaultName(cases[at].fault) + ": started", t->running());
                    n = 0; step = 2; break;
            case 2: if (t->running()) break;
                    { const Case &c = cases[at];
                      bool ok = t->health() == c.h && t->report().contains(c.says);
                      for (int i = 0; i < T::ROWS; i++) ok &= t->result(T::Row(i)) == c.r[i];
                      check(QString("%1, type %2, disk %3 (%4 s)").arg(Simulator::floppyFaultName(c.fault)).arg(c.type).arg(c.disk).arg(n / 20), ok);
                      std::printf("%s\n\n", qPrintable(t->report())); }
                    n = 0; step = 3; break;
            case 3: if (n < 6) break;
                    check("the drive is let go", !f->status().on);
                    at += parts; n = 0;
                    step = at < count ? 1 : 4; break;
            case 4: sim->setFloppyFault(0); sim->setFloppySelect0(false); f->setType(0); t->refresh(); f->setOn(true); step = 5; n = 0; break;
            case 5: if (f->status().on) { f->set(fl::SELB, true); step = 6; n = 0; } break;
            case 6: if (n > 5) { t->start(); step = 7; n = 0; } break;
            case 7: if (n == 60) { f->writeGate(); t->stop("Stopped."); step = 8; n = 0; } break;
            case 8: if (n > 6) { check("stopped by hand: no evaluation, the lines are as before", !t->running() && t->health() == T::NoHealth && f->status().on && f->lit(fl::SELB) && !f->lit(fl::MOTA));
                        t->start(); step = 9; n = 0; } break;
            case 9: if (n == 40) for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == "Disconnect") b->click();
                    if (n > 50) { check("cable pulled during the test: ends, no evaluation", !t->running() && t->health() == T::NoHealth); step = 10; } break;
            case 10: std::printf("drive test: %s\n", bad ? "FAIL" : "ok"); std::fflush(stdout); QApplication::exit(bad ? 1 : 0);
            }
            if (sim && sim->floppyWrites()) { check("the write gate is never asked for", false); QApplication::exit(1); }
        });
        tm.start(50);
        return app.exec();
    }
    if (qEnvironmentVariableIsSet("ATXOVP_TEST_LINES")) {
        static int bad = 0, step = 0, n = 0;
        static const auto check = [](const char *what, bool ok) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); std::fflush(stdout); bad += !ok; };
        auto *f = w.findChild<FloppyDebug *>()->lines();
        auto *la = w.findChild<LogicAnalyzer *>();
        auto *rec = w.findChild<FloppyDebug *>()->recorder();
        w.findChild<Workspace *>()->applyLayout({"logic", "fdebug"});
        QTimer::singleShot(300, &w, [&w] { for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == MainWindow::tr("Connect")) b->click(); });
        QTimer::singleShot(800, &w, [&w] { for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == MainWindow::tr("Power ON")) b->click(); });
        auto *t = new QTimer(&w);
        QObject::connect(t, &QTimer::timeout, &w, [=] {
            using namespace fl;
            static int asked = 0;
            const auto edges = [la](const char *pin) { return int(la->view()->transitions(isaSignalIndex(pin)).size()); };
            if (++n > 100) { check(qPrintable(QString("stuck at step %1: %2").arg(step).arg(f->text())), false); QApplication::exit(1); return; }
            const auto next = [] { step++; n = 0; };
            switch (step) {
            case 0: if (n > 15) { f->setWay(FloppyLines::Drive); f->setType(0); f->setOn(true); next(); } break;
            case 1: if (f->status().on) { check("no line is on after taking the drive", !f->status().lines && f->status().cyl == -1); f->home(); next(); } break;
            case 2: if (n > 2) { check("track 0 without a selected drive: told", f->text().contains("refused")); f->set(SELA, true); f->set(MOTA, true); f->go(40); next(); } break;
            case 3: if (f->status().cyl == 40) {
                        check("select, motor and Go to track 40, track 0 first", f->lit(SELA) && f->lit(MOTA) && !f->lit(TRK00) && f->status().rpm_x10 / 10 == 300);
                        f->step(1); f->set(SIDE, true); next();
                    } break;
            case 4: if (f->status().cyl == 41 && f->lit(SIDE)) {
                        check("step in and side 1", f->lit(DIR));
                        f->confirm = [](const QString &) { asked++; return false; };
                        f->writeGate(); next();
                    } break;
            case 5: if (n > 4) {
                        check("write gate: asked, Yeah nah writes nothing", asked == 1 && f->status().rd_pulses > 5000);
                        f->set(WGATE, true);
                        f->set(WDATA, true);
                        f->confirm = [](const QString &t) { asked++; return t.contains("track 41, side 1"); };
                        f->writeGate(); next();
                    } break;
            case 6: if (n > 5 && !f->lit(WGATE)) { check("write gate: one turn, only that track is erased", asked == 2 && f->status().rd_pulses < 5000); f->step(1); next(); } break;
            case 7: if (f->status().cyl == 42 && n > 2) { check("the next track is untouched", f->status().rd_pulses > 5000); f->setWay(FloppyLines::Listen); f->setOn(true); next(); } break;
            case 8: if (f->status().on && f->lit(SELA)) { check("listening: lines of the PC", f->status().mode == AOP_FM_TAP); f->set(MOTB, true); f->setOn(false); next(); } break;
            case 9: if (n > 3 && !f->status().on) { check("let go", true); f->setWay(FloppyLines::Slot); la->select({"TRIG_IN", "PROBE", "TRIG_OUT", "IOW"}, "TRIG_IN", AOP_TRIG_RISING, AOP_CAP_TRIGGERED, 5000); la->run(); next(); } break;
            case 10: if (edges("PROBE") > 6 && n > 5) {
                        const auto &tr = la->view()->transitions(isaSignalIndex("TRIG_IN"));
                        check("card without stream: triggered by TRIG_IN, 50 us pulse and 1 kHz probe", tr.size() == 3 && tr[2].first - tr[1].first == 50000);
                        la->source_ = CapEngine::Sim; la->run(); next();
                    } break;
            case 11: if (!la->running()) {
                        const auto &tr = la->view()->transitions(isaSignalIndex("TRIG_IN"));
                        check("fast stream: triggered by TRIG_IN, 50 us pulse, 1 kHz probe", tr.size() == 3 && qAbs(tr[2].first - tr[1].first - 50000) < 3000 && edges("PROBE") >= 9);
                        la->select({"TRIG_OUT", "SA0", "SA7", "IOW"}, "TRIG_OUT", AOP_TRIG_RISING, AOP_CAP_TRIGGERED, 100); la->run(); next();
                    } break;
            // ---- the recorder
            case 13: if (f->status().on) { f->set(SELA, true); f->set(MOTA, true); f->go(5); next(); } break;
            case 14: if (n > 4 && f->status().cyl == 5) { rec->choose(INDEX, AOP_TRIG_RISING, 5, 250, true); rec->arm(); next(); } break;
            case 15: if (rec->done()) {
                        const auto &ix = rec->view()->transitions(INDEX);
                        int up = 0; for (const auto &x : ix) up += x.second && qAbs(x.first - rec->trigger()) < 1000;
                        check("recording: index comes on, track 5, one turn of read pulses", up == 1 && rec->trigger() == 50000000 && rec->pulses() > 60000 && rec->text().contains("Index"));
                        rec->choose(STEP, AOP_TRIG_RISING, -1, 50, false, true); rec->arm(); f->step(3); la->source_ = -1; next();
                    } break;
            case 16: if (rec->done() && n > 6) {
                        const auto &st = rec->view()->transitions(STEP);
                        check("recording: three steps, 3 ms apart, without read pulses", st.size() == 7 && qAbs(st[3].first - st[1].first - 3000000) < 1000 && !rec->pulses() && rec->text().contains("3 steps"));
                        check("the ISA bus with it, delay told", edges("TRIG_OUT") >= 2 && rec->text().contains("21.4"));
                        rec->choose(SELB, AOP_TRIG_RISING, -1, 200, false); rec->arm(); next();
                    } break;
            case 17: if (n == 3) { check("waiting for a line that does not come", !rec->done() && rec->text().startsWith("Waiting")); rec->now(); }
                     if (rec->done()) { check("started by hand", rec->text().contains("by hand")); rec->choose(WGATE, AOP_TRIG_FALLING, -1, 200, true); rec->arm(); next(); } break;
            case 18: if (n == 2) { f->confirm = [](const QString &) { return true; }; f->writeGate(); }
                     if (rec->done()) { check("write gate goes off: write pulses before it", rec->text().contains("write pulses")); f->setWay(FloppyLines::Listen); f->setOn(true); next(); } break;
            case 19: if (f->status().on) { rec->choose(STEP, AOP_TRIG_RISING, -1, 1000, false); rec->arm(); next(); } break;
            case 20: if (rec->done()) {
                        check("listening: steps of the PC", rec->text().contains("steps"));
                        f->setOn(false);
                        const QString dir = qEnvironmentVariable("ATXOVP_TEST_FREC");      // recordings of the card's own code
                        const auto file = [&](const char *name) { QFile q(dir + "/" + name); return q.open(QIODevice::ReadOnly) && rec->load(q.readAll()); };
                        if (!dir.isEmpty()) {
                            check("file: 720 KB track", file("index_720k_one_turn.frec") && rec->pulses() > 30000 && rec->text().contains("Index")); std::printf("%s\n", qPrintable(rec->text()));
                            check("file: 1.44 MB track", file("index_1440k_one_turn.frec") && rec->pulses() > 60000); std::printf("%s\n", qPrintable(rec->text()));
                            check("file: steps", file("steps_no_data.frec") && rec->text().contains("steps")); std::printf("%s\n", qPrintable(rec->text()));
                            check("file: write gate", file("write_gate.frec") && rec->text().contains("1,000 write pulses")); std::printf("%s\n", qPrintable(rec->text()));
                        }
                        check("a file that is no recording is refused", !rec->load(QByteArray(5000, 'x')));
                        std::printf("floppy line, recorder and trigger pin test: %s\n", bad ? "FAIL" : "ok"); std::fflush(stdout); QApplication::exit(bad ? 1 : 0);
                    } break;
            case 12: if (!la->running()) {
                        check("fast stream: triggered by TRIG_OUT at a POST code", edges("TRIG_OUT") >= 2 && edges("IOW") >= 2);
                        f->setWay(FloppyLines::Drive); f->setOn(true); next();
                    } break;
            }
        });
        t->start(150);
        return app.exec();
    }
    // Test hook for screenshot reviews: ATXOVP_SCREENSHOT=<file.png> connects the simulator, powers on,
    // waits ATXOVP_SCREENSHOT_MS (default 6000) and saves the window.
    const QString shot = qEnvironmentVariable("ATXOVP_SCREENSHOT");
    if (!shot.isEmpty()) {
        const int ms = qEnvironmentVariableIntValue("ATXOVP_SCREENSHOT_MS") ? qEnvironmentVariableIntValue("ATXOVP_SCREENSHOT_MS") : 6000;
        QTimer::singleShot(300, &w, [&w] {
            for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == MainWindow::tr("Connect")) b->click();
        });
        QTimer::singleShot(800, &w, [&w] {
            for (auto *b : w.findChildren<QPushButton *>()) if (b->text() == MainWindow::tr("Power ON")) b->click();
        });
        if (qEnvironmentVariableIsSet("ATXOVP_SCREENSHOT_PANELS"))   // e.g. floppy,hdd or tabs:floppy,hdd
            QTimer::singleShot(200, &w, [&w] {
                QString l = qEnvironmentVariable("ATXOVP_SCREENSHOT_PANELS");
                auto *ws = w.findChild<Workspace *>();
                ws->setTabs(l.startsWith("tabs:"));
                ws->applyLayout(l.remove("tabs:").split(','));
            });
        if (qEnvironmentVariableIsSet("ATXOVP_SCREENSHOT_NET"))     // the set-up box: three pictures beside the window's
            QTimer::singleShot(2000, &w, [&w, shot] {
                auto *p = w.findChild<NetPanel *>();
                auto *b = p->box();
                p->open(1);
                b->join("Workshop", "simulated only");
                const auto press = [b](const char *t) { for (auto *x : b->findChildren<QPushButton *>()) if (x->text().startsWith(t)) x->click(); };
                QTimer::singleShot(400, b, [press] { press("Search for"); press("Search (8"); });
                QTimer::singleShot(4500, b, [b, shot] { for (int i = 0; i < 2; i++) { b->page(i); b->grab().save(QString(shot).replace(".png", QString("_box%1.png").arg(i))); } });
                QTimer::singleShot(4500 + 200, b, [press] { press("Pair"); });
                QTimer::singleShot(4500 + 700, b, [b, shot] { b->page(2); b->grab().save(QString(shot).replace(".png", "_box2.png")); b->hide(); });
            });
        if (qEnvironmentVariableIsSet("ATXOVP_SCREENSHOT_ADAPTORS"))  // every adaptor picture beside the window's
            QTimer::singleShot(1500, &w, [&w, shot] {
                for (int i = 0; i < AdaptorBox::COUNT; i++) {
                    AdaptorBox::show(&w, i);
                    auto *d = w.findChild<AdaptorBox *>();
                    QCoreApplication::processEvents();
                    d->grab().save(QString(shot).replace(".png", QString("_ad%1.png").arg(i)));
                    delete d;
                }
            });
        if (qEnvironmentVariableIsSet("ATXOVP_SCREENSHOT_SID"))       // the SID tester: chosen type and simulated chip, such as 1,0
            QTimer::singleShot(4000, &w, [&w] { auto *p = w.findChild<SidPanel *>(); const auto s = qEnvironmentVariable("ATXOVP_SCREENSHOT_SID").split(','); p->allow12 = [] { return true; }; p->choose(SidTest::Say(s.value(0).toInt()), s.value(1).toInt()); p->setReady(true);
                if (const int tab = s.value(2).toInt()) { auto *b = w.findChild<SidBox *>(); b->showTab(tab); b->compare(s.value(3), s.value(4)); QObject::connect(b->catalog(), &SidCatalog::changed, b, [b, s] { b->compare(s.value(3), s.value(4)); }); } else p->start(); });
        if (qEnvironmentVariableIsSet("ATXOVP_SCREENSHOT_BUSLINES"))  // the bus fault test, with this fault of the simulated card
            QTimer::singleShot(4000, &w, [&w] { auto *t = w.findChild<FaultPanel *>(); t->setSimFault(qEnvironmentVariableIntValue("ATXOVP_SCREENSHOT_BUSLINES")); t->start(); });
        if (qEnvironmentVariableIsSet("ATXOVP_SCREENSHOT_DRIVE")) {  // the automatic drive test, with this fault of the simulated drive
            QTimer::singleShot(4000, &w, [&w] {
                w.findChild<Simulator *>()->setFloppyFault(qEnvironmentVariableIntValue("ATXOVP_SCREENSHOT_DRIVE"));
                w.findChild<FloppyDebug *>()->lines()->setWay(FloppyLines::Drive);
                w.findChild<FloppyDebug *>()->test()->setDisk(FloppyTest::Writable);
                w.findChild<FloppyDebug *>()->test()->start();
            });
        }
        if (qEnvironmentVariableIsSet("ATXOVP_SCREENSHOT_LINES")) {  // a real drive by hand, and the trigger pins
            auto *f = w.findChild<FloppyDebug *>()->lines();
            auto *la = w.findChild<LogicAnalyzer *>();
            QTimer::singleShot(4000, &w, [f] { f->setWay(FloppyLines::Drive); f->setType(0); f->setOn(true); });
            QTimer::singleShot(4500, &w, [f, la] { f->set(fl::SELA, true); f->set(fl::MOTA, true); f->go(40); la->select({"TRIG_IN", "PROBE", "TRIG_OUT", "IOR", "IOW", "AEN"}, "TRIG_IN", AOP_TRIG_RISING, AOP_CAP_TRIGGERED, 5000); la->run(); });
            QTimer::singleShot(6500, &w, [&w, f] { auto *r = w.findChild<FloppyDebug *>()->recorder(); r->choose(fl::STEP, AOP_TRIG_RISING, -1, 250, false); r->arm(); QTimer::singleShot(400, f, [f] { f->step(8); }); });
        }
        if (qEnvironmentVariableIsSet("ATXOVP_SCREENSHOT_BIOS")) {   // a.bin|b.bin in the BIOS tools, video BIOS files after them
            const QStringList l = qEnvironmentVariable("ATXOVP_SCREENSHOT_BIOS").split('|');
            for (int i = 0; i < 2 && i < l.size(); i++) w.findChild<BiosTools *>()->load(i, l[i]);
            w.findChild<VideoBios *>()->addFiles(l.mid(2));
        }
        if (qEnvironmentVariableIsSet("ATXOVP_SCREENSHOT_DISK")) {   // this image in drive A, given to the PC, and in the hard disk panel
            QTimer::singleShot(250, &w, [&w] {
                w.findChild<FloppyPanel *>()->insert(0, qEnvironmentVariable("ATXOVP_SCREENSHOT_DISK"));
                w.findChild<HddPanel *>()->open(qEnvironmentVariable("ATXOVP_SCREENSHOT_HDD"));
                if (qEnvironmentVariableIsSet("ATXOVP_SCREENSHOT_FOLDER")) w.findChild<HddPanel *>()->useFolder(qEnvironmentVariable("ATXOVP_SCREENSHOT_FOLDER"));
            });
            QTimer::singleShot(4000, &w, [&w] { w.findChild<DiskServer *>()->setRunning(true); QTimer::singleShot(1500, &w, [&w] { w.findChild<HddServer *>()->setRunning(true); }); });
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
