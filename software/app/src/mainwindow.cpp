#include "mainwindow.h"
#include "adaptors.h"
#include <cstdio>
#include "aibridge.h"
#include "analyzer.h"
#include "diskactivity.h"
#include "floppylines.h"
#include "folderdisk.h"
#include "keylayout.h"
#include "floppyrec.h"
#include "biostools.h"
#include "cardpanels.h"
#include "netpanel.h"
#include "slotcom.h"
#include "mousecapture.h"
#include "cardmenu.h"
#include "docspanel.h"
#include "boardtest.h"
#include "postlib.h"
#include "snooppanel.h"
#include "trigbox.h"
#include "protdlg.h"
#include "radiopanel.h"
#include "ripplepanel.h"
#include "seqedit.h"
#include "fwupdate.h"
#include "serialpanel.h"
#include "capturepanel.h"
#include "faultpanel.h"
#include "screenpanel.h"
#include "testloop.h"
#include "workspace.h"
#include "lamp.h"
#include "diskserver.h"
#include "diskpanels.h"
#include "softlib.h"
#include "sidpanel.h"
#include "sidcompare.h"
#include "logicview.h"
#include "railbox.h"
#include "simulator.h"
#include "stripchart.h"

#include <QProcess>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QTextCursor>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QToolButton>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSerialPortInfo>
#include <QRegularExpression>
#include <QSettings>
#include <QShortcut>
#include <QDoubleSpinBox>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextStream>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <iterator>
#include <cmath>
#include <cstring>

namespace {
QHash<uint32_t, uint64_t> g_marks;   // sense sync marks by pulse index
const char *kStateName[] = {QT_TRANSLATE_NOOP("MainWindow", "PC OFF"), QT_TRANSLATE_NOOP("MainWindow", "CARD FEED"), QT_TRANSLATE_NOOP("MainWindow", "RAMPING RAILS"), QT_TRANSLATE_NOOP("MainWindow", "PG HOLD - PC IN RESET"), QT_TRANSLATE_NOOP("MainWindow", "RUNNING"),
                            QT_TRANSLATE_NOOP("MainWindow", "TRIPPED"), QT_TRANSLATE_NOOP("MainWindow", "POWER CYCLE WAIT"), QT_TRANSLATE_NOOP("MainWindow", "MANUAL RAILS"), QT_TRANSLATE_NOOP("MainWindow", "RAIL SEQUENCE"), QT_TRANSLATE_NOOP("MainWindow", "PSU LOAD TEST")};
const char *kTripCause[] = {"?", QT_TRANSLATE_NOOP("MainWindow", "COMP over-voltage"), QT_TRANSLATE_NOOP("MainWindow", "COMP over-current"), QT_TRANSLATE_NOOP("MainWindow", "ADC over-voltage"), QT_TRANSLATE_NOOP("MainWindow", "ADC under-voltage"),
                            QT_TRANSLATE_NOOP("MainWindow", "ADC over-current"), QT_TRANSLATE_NOOP("MainWindow", "E-OFF switch"), QT_TRANSLATE_NOOP("MainWindow", "Host E-STOP"), QT_TRANSLATE_NOOP("MainWindow", "Crowbar fired"), QT_TRANSLATE_NOOP("MainWindow", "Partial-rail time limit"),
                            QT_TRANSLATE_NOOP("MainWindow", "Over-temperature"), QT_TRANSLATE_NOOP("MainWindow", "Backfeed"), QT_TRANSLATE_NOOP("MainWindow", "Host link lost"), QT_TRANSLATE_NOOP("MainWindow", "Sequence stopped")};
const char *kTempName[2] = {QT_TRANSLATE_NOOP("MainWindow", "+5 V AREA"), QT_TRANSLATE_NOOP("MainWindow", "+12 V AREA")}, *kTempNameA[2] = {QT_TRANSLATE_NOOP("MainWindow", "FET"), QT_TRANSLATE_NOOP("MainWindow", "SHUNT")};   // rev 15, Rev A
const char *kSwitchable[4] = {"+12 V", "+5 V", "+3.3 V", "-12 / -5 V"};

template <typename T> bool take(const Frame &f, T &out)
{
    if (f.payload.size() < int(sizeof(T))) return false;
    std::memcpy(&out, f.payload.constData(), sizeof(T));
    return true;
}
QTableWidgetItem *cell(const QString &s)
{
    auto *i = new QTableWidgetItem(s);
    i->setFlags(i->flags() & ~Qt::ItemIsEditable);
    return i;
}
QString hexUid(const uint8_t *u, int n)
{
    QString s;
    for (int i = 0; i < n; i++) s += QString("%1").arg(u[i], 2, 16, QChar('0')).toUpper();
    return s;
}
QFrame *card(const QString &title, QLayout *&inner)
{
    auto *f = new QFrame;
    f->setObjectName("card");
    auto *v = new QVBoxLayout(f);
    v->setContentsMargins(10, 8, 10, 10);
    auto *t = new QLabel(title.toUpper());
    t->setObjectName("cardTitle");
    v->addWidget(t);
    inner = v;
    return f;
}
QLabel *chip(const QString &text)
{
    auto *l = new QLabel(text);
    l->setObjectName("chip");
    l->setProperty("state", "off");
    return l;
}
void setChip(QLabel *l, const QString &text, const char *state)
{
    l->setText(text);
    l->setProperty("state", state);
    l->style()->unpolish(l);
    l->style()->polish(l);
}
}

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    setWindowTitle(QString(ATXOVP_APP_VERSION));   // Qt appends the display name: "0.8.1 - ISA Debug Card"
    qRegisterMetaType<Frame>();

    // ---- top bar: connection on the left, power and E-STOP on the right, always in view
    auto *tb = addToolBar(tr("Connection"));
    tb->setObjectName("topBar");
    tb->setMovable(false);
    tb->setContextMenuPolicy(Qt::PreventContextMenu);
    source_ = new QComboBox;
    source_->setMinimumWidth(210);
    source_->setToolTip(tr("The card's USB port, or the simulated rig to try the app without hardware"));
    tb->addWidget(source_);
    auto *again = new QToolButton;
    again->setText(QString(QChar(0x21BB)));
    again->setToolTip(tr("Look for the card again"));
    connect(again, &QToolButton::clicked, this, &MainWindow::refreshSources);
    tb->addWidget(again);
    connectBtn_ = new QPushButton(tr("Connect"));
    connectBtn_->setObjectName("primary");
    tb->addWidget(connectBtn_);
    connect(connectBtn_, &QPushButton::clicked, this, [this] {
        if (link_ && hddSrv_->inUse() && QMessageBox::question(this, tr("Hard disk in use"), tr("The test PC is using the hard disk image in this app. It can't reach it while the app is disconnected.\n\nDisconnect anyway?")) != QMessageBox::Yes) return;
        link_ ? disconnectSource() : connectSource();
    });
    chipIsa_ = chip(tr("ISA -"));
    chipSense_ = chip(tr("SENSE -"));
    chipCat6_ = chip(tr("Cat6 -"));
    chipSync_ = chip(tr("Sync -"));
    chipWifi_ = chip(tr("WiFi -"));
    chipWifi_->setToolTip(tr("ESP32 on the ISA card (details: Wi-Fi and wireless keys)"));
    chipIsa_->setToolTip(tr("ISA card: port, USB speed (details: Connections)"));
    chipCat6_->setToolTip(tr("Internal Cat6 UART link between the boards"));
    for (auto *c : {chipIsa_, chipSense_}) tb->addWidget(c);   // the other three are on the Connections panel
    auto *spacer = new QWidget;
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    tb->addWidget(spacer);
    pcState_ = new QLabel(tr("Not connected"));
    pcState_->setObjectName("pcState");
    tb->addWidget(pcState_);
    const auto quick = [&](const QString &text, const QString &help, auto fn, const char *obj = nullptr) {
        auto *b = new QPushButton(text);
        b->setToolTip(help);
        if (obj) b->setObjectName(obj);
        connect(b, &QPushButton::clicked, this, fn);
        return tb->addWidget(b);
    };
    quickSense_ << quick(tr("PC on"), tr("Switch the test PC on through the sense board"), [this] { sendPower(AOP_PWR_ON); }, "go")
                << quick(tr("PC off"), tr("Switch the test PC off through the sense board"), [this] { sendPower(AOP_PWR_OFF); });
    quickIsa_ = quick(tr("Power button"), tr("A short press of the test PC's own power button"), [this] { pressPowerButton(200); });
    quickIsa_->setVisible(false);
    quickReset_ = quick(tr("Reset"), tr("Reset the test PC"), [this] { warmReset(); });
    quick(tr("E-STOP (Esc)"), tr("Cut the test PC's power at once (needs the sense board)"), [this] { estop(); }, "estopSmall");

    // ---- the features
    analyzer_ = new LogicAnalyzer(this);
    capture_ = new CapturePanel(this);
    faults_ = new FaultPanel;
    auto *sidBox = new SidBox;
    sid_ = sidBox->panel();
    connect(sid_, &SidPanel::estopWanted, this, &MainWindow::estop);
    screen_ = new ScreenPanel(this);
    boardTest_ = new BoardTest(this);
    ws_ = new Workspace;
    auto *post = buildPostPanel();
    auto *power = buildPowerPanel();
    auto *rails = buildCentre();                      // also makes the panels that listen to frames
    bios_ = new BiosTools;
    bios_->fromBus = [this](QString *what) { return snoop_->romImage(what); };
    romEmu_ = new RomEmu;
    connect(romEmu_, &RomEmu::note, this, [this](const QString &t) { log("BIOS", t); });
    vbios_ = new VideoBios;
    connect(vbios_, &VideoBios::note, this, [this](const QString &t) { log("BIOS", t); });
    conn_ = new ConnPanel(devices_);
    net_ = new NetPanel;
    connect(net_->box(), &NetSetup::addressChanged, screen_, &ScreenPanel::newAddress);
    mouse_ = new MouseCapture(this);
    input_ = new InputPanel(mouse_);
    startUp_ = new StartUp;
    menu_ = new CardMenu;
    connect(menu_, &CardMenu::note, this, [this](const QString &t) { log("CARD", t); });
    connect(menu_, &CardMenu::restartWanted, this, [this] { warmReset(); });
    connect(menu_, &CardMenu::videoWanted, this, [this] { ws_->show("vbios"); });
    connect(mouse_, &MouseCapture::changed, this, [this] { screen_->setMouse(mouse_->running()); });
    connect(screen_, &ScreenPanel::mouseMoved, mouse_, &MouseCapture::move);
    connect(screen_, &ScreenPanel::mouseButtons, mouse_, &MouseCapture::buttons);
    auto *serial = new QWidget;
    {
        auto *v = new QVBoxLayout(serial);
        v->setContentsMargins(0, 0, 0, 0);
        v->addWidget(serial_, 3);
        com_ = new SlotCom;
        v->addWidget(com_, 2);
    }
    auto *trig = new QWidget;
    {
        auto *v = new QVBoxLayout(trig);
        v->addWidget(snoop_->trig());
        v->addStretch(1);
    }
    ws_->addGroup(tr("USE THE PC"));
    ws_->add("screen", tr("Screen"), tr("The test PC's picture. Click into it to use this computer's keyboard on the test PC."), screen_, false);
    ws_->add("input", tr("Keyboard and mouse"), tr("This computer's keyboard and mouse on the test PC"), input_);
    ws_->add("floppy", tr("Floppy disks"), tr("Drives A and B for the test PC, and making and opening floppy images"), floppy_);
    ws_->add("hdd", tr("Hard disk"), tr("A hard disk for the test PC, and making and opening hard disk images"), hdd_);
    diskAct_ = new DiskActivity(disks_, hddSrv_);
    ws_->add("diskact", tr("Disk activity"), tr("Lights and numbers for drives A and B and the hard disk"), diskAct_);
    auto *lib = new SoftLib(floppy_, hdd_);
    ws_->add("library", tr("Test software"), tr("DOS programs, drivers and disk images for testing, onto the card's floppy or hard disk"), lib);
    connect(lib, &SoftLib::given, this, [this](bool hard) { ws_->show(hard ? "hdd" : "floppy"); });
    ws_->add("vbios", tr("Video BIOS"), tr("Pick the video BIOS the card uses as a graphics card"), vbios_);
    ws_->add("sound", tr("Sound"), tr("The card as a sound card"), soundPanel());
    ws_->add("startup", tr("Start-up"), tr("What the card does by itself when the test PC is switched on"), startUp_);
    ws_->add("cardmenu", tr("Card BIOS menu"), tr("The settings of the card's own menu, which X opens when the test PC starts"), menu_);
    ws_->addGroup(tr("CHECK THE PC"));
    ws_->add("post", tr("POST codes"), tr("Start-up codes with their meanings, and the detected BIOS"), post);
    ws_->add("power", tr("Power"), tr("Power control, single rails, temperatures"), power);
    ws_->add("rails", tr("Voltages"), tr("Voltages and currents with their limits"), rails);
    ws_->add("bus", tr("Bus activity"), tr("Clock, reads and writes, interrupts and DMA"), bus_);
    ws_->add("faults", tr("Find bus faults"), tr("Which bus line is held low or high, which two touch, and what else is wrong with a dead motherboard"), faults_);
    ws_->add("serial", tr("Serial ports"), tr("What the test PC writes to its serial ports, and the card as a serial port in both directions"), serial);
    {
        auto *evWrap = new QWidget;
        auto *evLay = new QVBoxLayout(evWrap);
        evLay->setContentsMargins(6, 6, 6, 6);
        evLay->setSpacing(4);
        auto *evBar = new QHBoxLayout;
        auto *evFind = new QLineEdit;
        evFind->setPlaceholderText(tr("Find in events..."));
        evFind->setClearButtonEnabled(true);
        auto *evNext = new QPushButton(tr("Find next"));
        auto *evCopy = new QPushButton(tr("Copy"));
        auto *evExp = new QPushButton(tr("Export..."));
        auto *evClr = new QPushButton(tr("Clear"));
        const auto doFind = [this, evFind] {
            const QString q = evFind->text();
            if (q.isEmpty()) return;
            if (!events_->find(q)) {
                events_->moveCursor(QTextCursor::Start);
                if (!events_->find(q)) statusBar()->showMessage(tr("Not found in events: %1").arg(q), 3000);
            }
        };
        connect(evFind, &QLineEdit::returnPressed, this, doFind);
        connect(evNext, &QPushButton::clicked, this, doFind);
        connect(evCopy, &QPushButton::clicked, this, [this] {
            QApplication::clipboard()->setText(events_->toPlainText());
            statusBar()->showMessage(tr("Events copied to clipboard"), 3000);
        });
        connect(evExp, &QPushButton::clicked, this, &MainWindow::exportEvents);
        connect(evClr, &QPushButton::clicked, this, [this] { events_->clear(); eventLines_.clear(); statusBar()->showMessage(tr("Events cleared"), 3000); });
        evBar->addWidget(evFind, 1);
        for (auto *b : {evNext, evCopy, evExp, evClr}) evBar->addWidget(b);
        evLay->addLayout(evBar);
        {   // quick filters: one toggle per kind of event that the app logs
            auto *flt = new QHBoxLayout;
            flt->setSpacing(4);
            auto *lbl = new QLabel(tr("Show:"));
            lbl->setObjectName("muted");
            flt->addWidget(lbl);
            const QList<QPair<QString, QString>> kinds{{"ALARM", tr("Alarms and trips")}, {"CMD", tr("Commands sent to the card")},
                {"LINK", tr("Connection messages")}, {"BIOS", tr("BIOS tools and card BIOS")}, {"SERIAL", tr("Serial port messages")},
                {"OTHER", tr("Everything else (app, state, disks, timing, ...)")}};
            for (const auto &k : kinds) {
                auto *t = new QToolButton;
                t->setText(k.first);
                t->setObjectName("eventFilter");
                t->setCheckable(true);
                t->setFocusPolicy(Qt::NoFocus);
                t->setToolTip(k.second);
                const QString key = "events/show/" + k.first;
                t->setChecked(QSettings().value(key, true).toBool());
                connect(t, &QToolButton::toggled, this, [this, key](bool on) { QSettings().setValue(key, on); applyEventFilter(); });
                eventFilter_[k.first] = t;
                flt->addWidget(t);
            }
            flt->addStretch(1);
            evLay->addLayout(flt);
        }
        evLay->addLayout(evBar);
        evLay->addWidget(events_, 1);
        ws_->add("events", tr("Events"), tr("Everything that happened, with the time"), evWrap, false);
    }
    ws_->addGroup(tr("RECORD SIGNALS"));
    ws_->add("logic", tr("Logic analyser"), tr("Bus signals over time, and the cycles they make"), analyzer_);
    ws_->add("capture", tr("Fast capture"), tr("Every bus cycle over USB 2.0 or Ethernet"), capture_);
    ws_->add("trig", tr("Triggers and clock"), tr("Trigger in and out, 5 V probe, clock measurement"), trig);
    ws_->add("graphs", tr("Voltage graphs"), tr("Voltages and currents over time"), graphs_, false);
    ws_->add("ripple", tr("Ripple"), tr("Ripple and supply load test"), ripple_);
    ws_->add("timing", tr("Power-up timing"), tr("How fast each rail came up"), timingTable_, false);
    ws_->add("fdebug", tr("Floppy debug"), tr("Every line of the floppy cable, a real drive by hand, and every sector the test PC asked for"), floppyDebug_);
    ws_->addGroup(tr("CONNECTIONS"));
    ws_->add("devices", tr("Connections"), tr("USB, Ethernet, wireless and sense board: what is there and which software it runs"), conn_);
    ws_->add("net", tr("Network"), tr("The card's address on Ethernet and Wi-Fi, with a set-up box"), net_);
    ws_->add("radio", tr("Wi-Fi and wireless keys"), tr("The ESP32 on the card and the keyboard module"), radio_);
    ai_ = new AiBridge(this);
    ws_->add("ai", tr("AI assistants"), tr("Let Claude, Grok or another AI read the card and control the test PC, within your limits"), ai_->panel());
    ws_->addGroup(tr("BIOS AND ROM"));
    ws_->add("bios", tr("BIOS tools"), tr("Read out, compare and check BIOSes"), bios_);
    ws_->add("snoop", tr("Snoop"), tr("CMOS, ROM, printer port and keyboard controller, as the test PC uses them"), snoop_);
    ws_->add("romemu", tr("Stand-in BIOS"), tr("The card stands in for the BIOS chip through the ROM cable"), romEmu_);
    ws_->addGroup(tr("CHIP TESTERS"));
    ws_->add("sid", tr("SID tester"), tr("Tests C64 sound chips, 6581 and 8580, in the tester board. Mind the voltage"), sidBox);
    ws_->addGroup(tr("WORKSHOP"), true);
    ws_->add("loop", tr("Test loop"), tr("Repeat a test script and count passes and failures"), testLoop());
    ws_->add("board", tr("Board test"), tr("Tests of our own boards"), boardTest_);
    ws_->add("machines", tr("Machines"), tr("Your test PCs and their stored runs"), machines_);
    docs_ = new DocsPanel;
    ws_->add("docs", tr("Documentation"), tr("Schematics, PCB layout, block diagram and other documents about the card"), docs_);
    ws_->setNotYet("sound", tr("This is where the sound card will be."));
    ws_->addPreset(tr("Use the PC"), {"screen", "floppy", "post"});
    ws_->addPreset(tr("Find a fault"), {"post", "rails", "screen", "events"});
    ws_->addPreset(tr("Power and voltages"), {"power", "rails", "graphs"});
    ws_->addPreset(tr("Disks and files"), {"floppy", "hdd", "diskact"});
    ws_->addPreset(tr("Bus detective"), {"logic", "bus", "trig"});
    ws_->addPreset(tr("BIOS work"), {"cardmenu", "vbios", "bios", "romemu"});
    ws_->addPreset(tr("Connections"), {"devices", "net", "radio"});
    setCentralWidget(ws_);
    {   // the card's address, always there and short; a click opens the set-up box
        auto *b = new QPushButton(net_->box()->line());
        b->setObjectName("netLine");
        b->setFlat(true);
        b->setMinimumWidth(80);                             // the window may be made narrower than the line
        b->setStyleSheet("QPushButton#netLine { text-align: left; }");
        const QString tip = tr("Set up Ethernet, Wi-Fi and Bluetooth");
        b->setToolTip(net_->box()->line() + "\n" + tip);
        connect(b, &QPushButton::clicked, net_, [this] { net_->open(); });
        connect(net_, &NetPanel::shortLine, b, [b, tip](const QString &t, bool) { b->setText(t); b->setToolTip(t + "\n" + tip); });
        statusBar()->addPermanentWidget(b);
    }
    {   // lights in the bottom line, whatever is open
        const auto light = [this](const QString &t, const QString &help) {
            auto *l = new Lamp(t);
            l->setToolTip(help);
            statusBar()->addPermanentWidget(l);
            return l;
        };
        lampKeys_ = light(tr("Keyboard"), tr("Lit while this computer's keyboard goes to the test PC. Right Ctrl gives it back."));
        lampDisk_[0] = light("A:", tr("Floppy drive A: green = read, red = written"));
        lampDisk_[1] = light("B:", tr("Floppy drive B: green = read, red = written"));
        lampHdd_ = light(tr("Hard disk"), tr("The hard disk image: green = read, red = written"));
        Lamp *const three[] = {lampDisk_[0], lampDisk_[1], lampHdd_};
        for (int i = 0; i < DiskActivity::DRIVES; i++) {                       // hover for the numbers, click for all of them
            Lamp *l = three[i];
            const QString help = l->toolTip();
            const auto tip = [this, l, help, i] { l->setToolTip(diskAct_->numbers(i) + "\n" + help); };
            connect(diskAct_, &DiskActivity::numbersChanged, l, [tip, i](int n) { if (n == i) tip(); });
            tip();
            l->setClick([this] { ws_->show("diskact"); });
        }
    }
    connect(disks_, &DiskServer::activity, this, [this](int unit, bool write) { lampDisk_[unit & 1]->flash(write ? QColor(0xFF, 0x60, 0x60) : QColor(0x4C, 0xC3, 0x6A)); });
    connect(hddSrv_, &HddServer::activity, this, [this](bool write) { lampHdd_->flash(write ? QColor(0xFF, 0x60, 0x60) : QColor(0x4C, 0xC3, 0x6A)); });
    connect(screen_, &ScreenPanel::keyboardTaken, this, [this](bool on) { lampKeys_->hold(on); });
    connect(screen_, &QWidget::windowTitleChanged, this, [this](const QString &t) { ws_->panel("screen")->setBadge(t.startsWith(tr("SIMULATED")) ? tr("SIMULATED") : QString()); });
    connect(screen_, &ScreenPanel::fullScreenWanted, this, &MainWindow::fullScreen);
    auto *f11 = new QShortcut(QKeySequence(Qt::Key_F11), this);
    f11->setContext(Qt::ApplicationShortcut);
    connect(f11, &QShortcut::activated, this, &MainWindow::fullScreen);
    connect(screen_, &ScreenPanel::key, radio_, &RadioPanel::remoteKey);
    connect(screen_, &ScreenPanel::keyboardTaken, radio_, &RadioPanel::remoteActive);
    connect(screen_, &ScreenPanel::tapKeys, radio_, &RadioPanel::remoteTap);
    connect(radio_, &RadioPanel::keyboardState, screen_, &ScreenPanel::setKeyboardState);
    connect(radio_, &RadioPanel::keyboardState, input_, &InputPanel::setKeyboard);
    connect(screen_, &ScreenPanel::keyboardTaken, input_, &InputPanel::setTaken);
    connect(input_, &InputPanel::typeWanted, this, [this] { AdaptorBox::first(this, AdaptorBox::Keyboard, [this] { ws_->show("screen"); screen_->takeKeyboard(); }); });
    connect(ws_, &Workspace::asked, this, [this](const QString &id) { if (id == "input") AdaptorBox::first(this, AdaptorBox::Keyboard); });
    connect(conn_, &ConnPanel::updateWanted, this, &MainWindow::updateFirmware);
    analyzer_->setMirror(busLanes_);
    analyzer_->before = [this] { if (capture_->running()) capture_->stop(); if (faults_->running()) faults_->stop(tr("Stopped: another recording was started.")); };
    capture_->before = [this] { if (analyzer_->running()) analyzer_->stop(); if (faults_->running()) faults_->stop(tr("Stopped: another recording was started.")); };
    faults_->before = [this] { if (analyzer_->running()) analyzer_->stop(); if (capture_->running()) capture_->stop(); };
    faults_->restartPc = [this] { warmReset(); };
    connect(floppyDebug_->recorder(), &FloppyRec::busWanted, this, [this] {   // the same moment on the ISA bus
        QStringList pins{"IOR", "IOW", "AEN", "TRIG_OUT", "DRQ2", "DACK2", "TC", "IRQ6"};
        for (int i = 0; i < 10; i++) pins << QString("SA%1").arg(i);
        for (int i = 0; i < 8; i++) pins << QString("SD%1").arg(i);
        analyzer_->select(pins, "TRIG_OUT", AOP_TRIG_RISING, AOP_CAP_TRIGGERED, 5000);
        analyzer_->run();
    });
    connect(analyzer_, &LogicAnalyzer::triggerPanelWanted, this, [this] { ws_->show("trig"); });
    buildMenus();
    {
        QSettings st;
        const int savedRate = st.value("ui/railRate", 2).toInt();
        if (const int idx = rate_->findData(savedRate); idx >= 0) rate_->setCurrentIndex(idx);
        railBox_->setRate(rate_->currentData().toInt());
        alarmSound_->setChecked(st.value("ui/alarmSound", true).toBool());
    }
    connect(rate_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] {
        const int hz = rate_->currentData().toInt();
        railBox_->setRate(hz);
        QSettings().setValue("ui/railRate", hz);
    });
    connect(alarmSound_, &QCheckBox::toggled, this, [](bool on) { QSettings().setValue("ui/alarmSound", on); });

    auto *esc = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    esc->setContext(Qt::ApplicationShortcut);
    connect(esc, &QShortcut::activated, this, &MainWindow::estop);

    overrideTimer_.setInterval(1000);
    connect(&overrideTimer_, &QTimer::timeout, this, [this] {
        if (--overrideSecondsLeft_ <= 0) { overrideSecondsLeft_ = 1; endOverride(tr("10 min elapsed")); return; }
        updateOverride();
    });
    armTimer_.setInterval(1000);
    connect(&armTimer_, &QTimer::timeout, this, [this] {
        if (--armSecondsLeft_ <= 0) { armSecondsLeft_ = 0; armTimer_.stop(); }
        updateArm();
    });
    auto *beepTimer = new QTimer(this);   // close a beep pattern after 1.2 s of silence
    connect(beepTimer, &QTimer::timeout, this, [this] {
        if (beeps_.pending() && QDateTime::currentMSecsSinceEpoch() - lastBeepWallMs_ > 1200) onBeepPattern(beeps_.finish());
    });
    beepTimer->start(200);
    auto *fps = new QTimer(this);
    connect(fps, &QTimer::timeout, this, [this] { framesLastSec_ = framesSeen_; framesSeen_ = 0; });
    fps->start(1000);
    auto *hb = new QTimer(this);   // R2 safety 9: the sense board turns manual / sequence mode off without host frames
    connect(hb, &QTimer::timeout, this, [this] { if (link_) link_->send(AOP_NODE_SENSE, AOP_PING); });
    hb->start(300);
    auto *sm = new QTimer(this);   // decision 48: switch the rail display to the ISA card when no sense board answers
    connect(sm, &QTimer::timeout, this, &MainWindow::updateSenseMode);
    sm->start(1000);

    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    if (!db_.open(dir + "/atxovp.sqlite"))
        QMessageBox::warning(this, tr("Database"), db_.lastError());
    reloadMachines();
    refreshSources();
    if (!loadLibraryBase(QSettings().value("postlib/last").toString())) {
        // No table picked yet: start with the AMI section of the bundled guide (the 486 under test; Claude's pick,
        // TO CHECK). Not remembered - a table picked in the Code library replaces it.
        loadVendorTable("American Megatrends");
    }
    connect(machine_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] {
        const QString b = QSettings().value(QString("postlib/machine/%1").arg(machine_->currentData().toInt())).toString();
        if (!b.isEmpty() && (b == postLibBase_ || loadLibraryBase(b))) tablePicked_ = true;
        const QString sq = QSettings().value(QString("seq/machine/%1").arg(machine_->currentData().toInt())).toString();
        if (!sq.isEmpty() && seqCombo_->findText(sq) >= 0) seqCombo_->setCurrentIndex(seqCombo_->findText(sq));
    });
    for (const auto &p : QSerialPortInfo::availablePorts())
        if (p.vendorIdentifier() == AOP_USB_VID && (p.productIdentifier() == AOP_USB_PID_ISA || p.productIdentifier() == AOP_USB_PID_APP)) cardSeen_ = true;
    portTimer_.setInterval(2000);
    connect(&portTimer_, &QTimer::timeout, this, &MainWindow::watchPorts);
    portTimer_.start();
    updateArm();
    updateConnectionUi();
    loadLimits();
    statusBar()->showMessage(tr("Not connected. Pick 'Simulated rig' to try the app without hardware.   Esc = E-STOP"));
    const QSize room = screen()->availableGeometry().size() - QSize(16, 48);   // window frame
    resize(QSize(1600, 940).boundedTo(room));
    if (const QByteArray g = QSettings().value("ws/main").toByteArray(); !g.isEmpty()) restoreGeometry(g);
    ws_->start();
    if (!qEnvironmentVariableIsSet("ATXOVP_SCREENSHOT") && !QCoreApplication::applicationName().endsWith("-test")) QTimer::singleShot(200, this, &MainWindow::autoStart);
}

void MainWindow::autoStart()
{
    ai_->startIfWanted();
    QSettings s;
    if (s.value("start/disks", true).toBool()) {
        for (int u = 0; u < 2; u++) {
            const QString f = s.value(QString("floppy/last%1").arg(u)).toString();
            if (disks_->file(u).isEmpty() && QFileInfo::exists(f)) disks_->insert(u, f, nullptr);
        }
        const QString h = s.value("hdd/last").toString();
        hdd_->folder()->resume();
        if (hddSrv_->file().isEmpty() && QFileInfo::exists(h) && !FolderDisk::isCopy(h)) hddSrv_->open(h, nullptr);
    }
    if (link_ || !s.value("start/connect", true).toBool()) return;
    for (const auto &p : QSerialPortInfo::availablePorts()) {        // the card itself, not some other serial port
        if (p.vendorIdentifier() != AOP_USB_VID || (p.productIdentifier() != AOP_USB_PID_ISA && p.productIdentifier() != AOP_USB_PID_APP)) continue;
        const int i = source_->findData(p.portName());
        if (i >= 0) { source_->setCurrentIndex(i); connectSource(); return; }
    }
}

MainWindow::~MainWindow()
{
    disconnectSource();
}

void MainWindow::chooseLanguage(const QString &code)
{
    if (QSettings().value("ui/language", "en").toString() == code) return;
    QSettings().setValue("ui/language", code);
    const bool de = code == "de";
    if (de != (kl::mine() == kl::German)) {               // never changed without asking; in the language just chosen
        QMessageBox q(QMessageBox::Question, "BUSRANGER", de ? QString::fromUtf8("Hat dieser Computer eine deutsche Tastatur (QWERTZ)?\n\nDann bekommt der Test-PC die Zeichen, die auf den Tasten stehen. Das BIOS und DOS ohne KEYB GR halten jede Tastatur für eine amerikanische. Umstellen geht jederzeit unter „Tastatur und Maus“.")
                                                             : QString("Is this computer's keyboard a US one (QWERTY) from now on?\n\nYou can change it any time under Keyboard and mouse."), QMessageBox::NoButton, this);
        auto *yes = q.addButton(de ? "Ja, QWERTZ" : "Yes, QWERTY", QMessageBox::YesRole);
        q.addButton(de ? "Nein, so lassen" : "No, leave it", QMessageBox::NoRole);
        q.exec();
        if (q.clickedButton() == yes) { kl::set(de ? kl::German : kl::US, kl::testPc()); input_->showLayout(); }
    }
    QMessageBox q(QMessageBox::Information, "BUSRANGER", de ? QString::fromUtf8("Deutsch erscheint nach einem Neustart des Programms.") : QString("English appears after the app has started again."), QMessageBox::NoButton, this);
    auto *again = q.addButton(de ? "Jetzt neu starten" : "Restart now", QMessageBox::AcceptRole);
    q.addButton(de ? QString::fromUtf8("Später") : QString("Later"), QMessageBox::RejectRole);
    q.exec();
    if (q.clickedButton() == again && close()) QProcess::startDetached(QCoreApplication::applicationFilePath(), {});
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    if (hddSrv_->inUse()) {
        if (QMessageBox::question(this, tr("Hard disk in use"), tr("The test PC is using the hard disk image in this app. If you close the app, the PC loses its disk and may lose files.\n\nSwitch the PC off first. Close anyway?")) != QMessageBox::Yes) { e->ignore(); return; }
    } else if (disks_->state() == DiskServer::On && QMessageBox::question(this, tr("Disks in use"), tr("The test PC is using the floppy drives in this app. They disappear when the app closes.\n\nClose it anyway?")) != QMessageBox::Yes) { e->ignore(); return; }
    ws_->saveState();
    QSettings().setValue("ws/main", saveGeometry());
    e->accept();
    qApp->quit();                                     // panels in their own windows close with the main one
}

void MainWindow::fullScreen()
{
    Panel *p = ws_->panel("screen");
    const bool on = !p->isFullScreen();
    if (on) { fsOwn_ = ws_->inWindow("screen"); fsOpen_ = ws_->isOpen("screen"); ws_->setOwnWindow("screen", true); }
    p->setBare(on);
    screen_->setBare(on);
    if (on) { p->showFullScreen(); return; }
    p->showNormal();
    if (!fsOpen_) ws_->close("screen"); else if (!fsOwn_) ws_->setOwnWindow("screen", false);
}

void MainWindow::warmReset()
{
    if (!link_) { statusBar()->showMessage(tr("Not connected")); return; }
    const uint16_t ms = 200;
    // Both boards can reset the PC; usually only one is wired to the motherboard (decision 29) - send to both.
    link_->send(AOP_NODE_ISA, AOP_ISA_RESET_REQ, &ms, sizeof ms);
    link_->send(AOP_NODE_SENSE, AOP_ISA_RESET_REQ, &ms, sizeof ms);
    log("CMD", tr("Warm reset requested (ISA card reset header + sense board PG pulse)"));
}

// ================================================================ panels
QWidget *MainWindow::buildPostPanel()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    v->setContentsMargins(6, 6, 6, 6);

    QLayout *in = nullptr;
    auto *c = card(tr("POST code"), in);
    postBig_ = new QLabel("--");
    postBig_->setObjectName("postBig");
    postBig_->setMinimumHeight(100);   // else the digits are cut off when the texts below need more lines
    postBig_->setAlignment(Qt::AlignCenter);
    postDesc_ = new QLabel(tr("no decode table loaded"));
    postDesc_->setAlignment(Qt::AlignCenter);
    postDesc_->setWordWrap(true);
    postDesc_->setObjectName("postDesc");
    auto *row = new QHBoxLayout;
    postPrev_ = new QLabel(tr("prev --"));
    postSince_ = new QLabel(" ");
    postSince_->setAlignment(Qt::AlignRight);
    row->addWidget(postPrev_);
    row->addWidget(postSince_);
    in->addWidget(postBig_);
    in->addWidget(postDesc_);
    biosGuess_ = new QLabel(" ");
    biosGuess_->setProperty("role", "biosGuess");   // R7 method 1: learned POST-sequence fingerprint
    biosGuess_->setAlignment(Qt::AlignCenter);
    biosGuess_->setObjectName("muted");
    biosGuess_->setWordWrap(true);
    connect(biosGuess_, &QLabel::linkActivated, this, [this](const QString &key) { loadLibraryBase(key); });
    in->addWidget(biosGuess_);
    beepLbl_ = new QLabel(tr("Beeps: none heard"));
    beepLbl_->setAlignment(Qt::AlignCenter);
    beepLbl_->setObjectName("muted");
    beepLbl_->setWordWrap(true);
    in->addWidget(beepLbl_);
    static_cast<QVBoxLayout *>(in)->addLayout(row);
    auto *postSplit = new QSplitter(Qt::Vertical);   // boxes resizable (R44 + user 2026-11-18); POST card shrinks away
    postSplit->setObjectName("postSplit");
    postSplit->setChildrenCollapsible(true);
    postSplit->addWidget(c);

    auto *c2 = card(tr("POST log (in order)"), in);
    postTable_ = new QTableWidget(0, 4);
    postTable_->setHorizontalHeaderLabels({tr("t+PG s"), tr("Δ ms"), tr("Code"), tr("Meaning")});
    postTable_->horizontalHeader()->setStretchLastSection(true);
    postTable_->verticalHeader()->setVisible(false);
    postTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    postTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    // The left panel is ~185 px wide: the old widths (78 + 66 + 50) pushed the Code column out of view (2026-12-05).
    // Code is shown first (visual order only - the data columns stay 0 time, 1 delta, 2 code, 3 meaning).
    postTable_->horizontalHeader()->moveSection(2, 0);
    postTable_->setColumnWidth(2, 40);
    postTable_->setColumnWidth(0, 60);
    postTable_->setColumnWidth(1, 52);
    postTable_->setObjectName("postLog");
    // R47: side-by-side view, one column per boot / reset, code + time to the next code
    runTable_ = new QTableWidget(0, 0);
    runTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    runTable_->verticalHeader()->setDefaultSectionSize(22);
    runTable_->setToolTip(tr("One column per boot / reset (newest on the right, last %1 kept). Amber = differs from "
                             "the run before at the same step. Time = until the next code.").arg(kMaxRuns));
    auto *postTabs = new QTabWidget;
    postTabs->addTab(postTable_, tr("In order"));
    postTabs->addTab(runTable_, tr("Side by side"));
    in->addWidget(postTabs);
    auto *btns = new QHBoxLayout;
    auto *load = new QPushButton(tr("Code library..."));
    load->setToolTip(tr("POST code library: BIOS reference PDFs + their code tables (double-click a POST log row to "
                        "open its page)"));
    auto *exp = new QPushButton(tr("Export..."));
    auto *clr = new QPushButton(tr("Clear"));
    connect(load, &QPushButton::clicked, this, &MainWindow::showPostLibrary);
    connect(postTable_, &QTableWidget::cellDoubleClicked, this, [this](int r, int) {
        auto *it = postTable_->item(r, 2);
        if (!it || postLibBase_.isEmpty()) return;
        bool ok = false;
        const int code = it->text().toInt(&ok, 16);
        if (!ok) return;
        showPostLibrary();
        postLib_->showCode(postLibBase_, code);
    });
    connect(exp, &QPushButton::clicked, this, &MainWindow::exportPostLog);
    connect(clr, &QPushButton::clicked, this, [this] {
        postTable_->setRowCount(0);
        runs_.clear();
        runStarted_.clear();
        refreshRuns();
    });
    for (auto *b : {load, exp, clr}) btns->addWidget(b);
    static_cast<QVBoxLayout *>(in)->addLayout(btns);
    postSplit->addWidget(c2);
    postSplit->setStretchFactor(0, 0);
    postSplit->setStretchFactor(1, 1);
    postSplit->setCollapsible(1, false);
    v->addWidget(postSplit, 1);
    w->setMinimumWidth(200);
    return w;
}

QWidget *MainWindow::buildPowerPanel()
{
    // Right column: temperatures on top, the power / manual / display cards in a scroll area (they never squash or
    // overlap on a short window), E-STOP pinned at the bottom so it is always visible.
    auto *panel = new QWidget;
    auto *outer = new QVBoxLayout(panel);
    outer->setContentsMargins(6, 6, 6, 6);
    QLayout *in = nullptr;
    // R51: board temperatures, top right (user 2026-11-18), colour coded (bands in the thresholds dialog)
    auto *tc = card(tr("Sense board temperature"), in);
    auto *th = new QHBoxLayout;
    const char *const *tn = kTempName;
    for (int i = 0; i < 2; i++) {
        tempLbl_[i] = new QLabel(QString("%1  -").arg(tr(tn[i])));
        tempLbl_[i]->setAlignment(Qt::AlignCenter);
        tempLbl_[i]->setMinimumHeight(34);
        th->addWidget(tempLbl_[i]);
    }
    static_cast<QVBoxLayout *>(in)->addLayout(th);
    probeLbl_ = new QLabel;
    probeLbl_->setObjectName("probes");
    probeLbl_->setTextFormat(Qt::RichText);
    probeLbl_->setWordWrap(true);
    probeLbl_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    probeLbl_->setToolTip(tr("DS18B20 sensors on the sense board's 1-Wire header. Click an ID to give it a name."));
    connect(probeLbl_, &QLabel::linkActivated, this, [this](const QString &l) {
        if (l == "limits") { openProtection(true); return; }
        bool ok = false;
        QSettings st;
        const QString n = QInputDialog::getText(this, tr("Sensor name"), tr("Name for %1 (empty = show the ID):").arg(l), QLineEdit::Normal, st.value("ds18b20/" + l).toString(), &ok).trimmed();
        if (!ok) return;
        if (n.isEmpty()) st.remove("ds18b20/" + l); else st.setValue("ds18b20/" + l, n.left(24));
        probeLbl_->setText(probeText(lastProbes_, tempAmber_));
    });
    probeArea_ = new QScrollArea;   // up to 16 sensors: they scroll, the rest of the column keeps its place
    probeArea_->setWidgetResizable(true);
    probeArea_->setFrameShape(QFrame::NoFrame);
    probeArea_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    probeArea_->setWidget(probeLbl_);
    probeArea_->hide();
    in->addWidget(probeArea_);
    outer->addWidget(tc);
    setTemps(AOP_TEMP_NONE, AOP_TEMP_NONE);
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    v->setContentsMargins(0, 0, 0, 0);
    auto *c = card(tr("Power"), in);
    stateLbl_ = new QLabel(tr("NOT CONNECTED"));
    stateLbl_->setObjectName("state");
    stateLbl_->setAlignment(Qt::AlignCenter);
    flagsLbl_ = new QLabel(" ");
    flagsLbl_->setWordWrap(true);
    flagsLbl_->setObjectName("muted");
    in->addWidget(stateLbl_);
    in->addWidget(flagsLbl_);
    senseLbl_ = new QLabel(" ");
    senseLbl_->setWordWrap(true);
    senseLbl_->setObjectName("muted");
    in->addWidget(senseLbl_);
    auto *g = new QGridLayout;
    auto addBtn = [&](const QString &t, int r, int col, auto fn, const char *obj = nullptr) {
        auto *b = new QPushButton(t);
        b->setMinimumHeight(36);
        if (obj) b->setObjectName(obj);
        connect(b, &QPushButton::clicked, this, fn);
        g->addWidget(b, r, col);
        return b;
    };
    senseOnly_ << tc
               << addBtn(tr("Power ON"), 0, 0, [this] { sendPower(AOP_PWR_ON); }, "go")
               << addBtn(tr("Safe first power-up"), 0, 1, [this] { sendPower(AOP_PWR_SAFE_FIRST); })
               << addBtn(tr("Power OFF"), 1, 0, [this] { sendPower(AOP_PWR_OFF); })
               << addBtn(tr("Power cycle"), 1, 1, [this] { sendPower(AOP_PWR_CYCLE); });
    addBtn(tr("Warm reset PC"), 2, 0, [this] { warmReset(); });
    addBtn(tr("Power button"), 3, 0, [this] { pressPowerButton(200); })
        ->setToolTip(tr("ISA card: a short press of the PC's own power button, through the card's front-panel header"));
    addBtn(tr("Hold power button 6 s"), 3, 1, [this] { pressPowerButton(6000); })
        ->setToolTip(tr("ISA card: holds the PC's power button for 6 s, which forces an ATX PC off"));
    ackBtn_ = new QPushButton(tr("Acknowledge alarms"));
    ackBtn_->setMinimumHeight(36);
    connect(ackBtn_, &QPushButton::clicked, this, [this] { railBox_->acknowledge(); log("APP", tr("Alarms acknowledged")); });
    g->addWidget(ackBtn_, 2, 1);
    static_cast<QVBoxLayout *>(in)->addLayout(g);
    v->addWidget(c);

    auto *c2 = card(tr("Individual rails (manual)"), in);
    auto *rg = new QGridLayout;
    for (int i = 0; i < 4; i++) {
        railBtn_[i] = new QToolButton;
        railBtn_[i]->setText(kSwitchable[i]);
        railBtn_[i]->setCheckable(true);
        railBtn_[i]->setMinimumSize(130, 36);
        railBtn_[i]->setObjectName("railToggle");
        rg->addWidget(railBtn_[i], i / 2, i % 2);
    }
    static_cast<QVBoxLayout *>(in)->addLayout(rg);
    releasePg_ = new QCheckBox(tr("Release PG to the board"));
    in->addWidget(releasePg_);
    auto *hr = new QHBoxLayout;
    armBtn_ = new QPushButton(tr("ARM"));
    armBtn_->setObjectName("arm");
    armBtn_->setMinimumHeight(34);
    connect(armBtn_, &QPushButton::clicked, this, [this] {
        armSecondsLeft_ = 30;
        armTimer_.start();
        updateArm();
        log("CMD", tr("ARMED for non-standard rail combinations (30 s)"));
    });
    auto *apply = new QPushButton(tr("Apply rails"));
    apply->setObjectName("go");
    apply->setMinimumHeight(34);
    connect(apply, &QPushButton::clicked, this, &MainWindow::sendRails);
    hr->addWidget(armBtn_);
    hr->addWidget(apply);
    static_cast<QVBoxLayout *>(in)->addLayout(hr);
    armLbl_ = new QLabel;
    armLbl_->setWordWrap(true);
    armLbl_->setObjectName("muted");
    in->addWidget(armLbl_);
    // R2: programmed sequences
    auto *sq = new QHBoxLayout;
    seqCombo_ = new QComboBox;
    seqCombo_->setToolTip(tr("Programmed rail sequence (R2), checked and run by the sense firmware"));
    auto *seqRun = new QPushButton(tr("Run"));
    auto *seqEdit = new QPushButton(tr("Edit..."));
    auto *seqAbort = new QPushButton(tr("Abort"));
    connect(seqRun, &QPushButton::clicked, this, &MainWindow::runSequence);
    connect(seqEdit, &QPushButton::clicked, this, &MainWindow::editSequence);
    connect(seqAbort, &QPushButton::clicked, this, [this] {
        if (!link_) return;
        aop_sequence_t q{};
        q.cmd = 2;
        link_->send(AOP_NODE_SENSE, AOP_SEQUENCE, &q, sizeof q);
    });
    seqCombo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    seqCombo_->setMinimumContentsLength(12);
    in->addWidget(seqCombo_);   // own row: the Power column has a fixed width
    sq->addWidget(seqRun);
    sq->addWidget(seqEdit);
    sq->addWidget(seqAbort);
    static_cast<QVBoxLayout *>(in)->addLayout(sq);
    seqLbl_ = new QLabel(" ");
    seqLbl_->setWordWrap(true);
    seqLbl_->setObjectName("muted");
    in->addWidget(seqLbl_);
    reloadSequences();
    overrideLbl_ = new QLabel;   // R3 expert override banner
    overrideLbl_->setWordWrap(true);
    overrideLbl_->setStyleSheet("background:#8B1A1A;color:#FFE8E8;border-radius:4px;padding:4px;font-weight:bold;");
    overrideLbl_->hide();
    in->addWidget(overrideLbl_);
    auto *more = new QToolButton;                     // rarely needed and easy to get wrong: folded away
    more->setObjectName("sideGroup");
    more->setText(tr("SINGLE RAILS AND SEQUENCES"));
    more->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    more->setArrowType(Qt::RightArrow);
    connect(more, &QToolButton::clicked, this, [more, c2] { const bool on = c2->isHidden(); c2->setVisible(on); more->setArrowType(on ? Qt::DownArrow : Qt::RightArrow); });
    v->addWidget(more);
    v->addWidget(c2);
    c2->hide();
    senseOnly_ << c2;

    auto *c3 = card(tr("Display"), in);
    auto *fr = new QFormLayout;
    rate_ = new QComboBox;
    rate_->addItem(tr("1 per second"), 1);
    rate_->addItem(tr("2 per second"), 2);
    rate_->addItem(tr("5 per second"), 5);
    rate_->setCurrentIndex(1);
    fr->addRow(tr("Rail readings"), rate_);
    alarmSound_ = new QCheckBox(tr("Sound on new alarm"));
    alarmSound_->setChecked(true);
    fr->addRow(alarmSound_);
    static_cast<QVBoxLayout *>(in)->addLayout(fr);
    auto *thr = new QPushButton(tr("Colour / alarm thresholds..."));
    connect(thr, &QPushButton::clicked, this, &MainWindow::editLimits);
    in->addWidget(thr);
    v->addWidget(c3);
    v->addStretch();
    outer->addWidget(w, 1);
    return panel;
}

// The voltages; and the panels that have no builder of their own
QWidget *MainWindow::buildCentre()
{
    railBox_ = new RailBox;
    connect(railBox_, &RailBox::alarm, this, [this](const QString &t) {
        log("ALARM", t);
        statusBar()->showMessage(tr("ALARM: %1").arg(t));
        if (alarmSound_->isChecked()) QApplication::beep();
    });
    graphs_ = buildRailsTab();
    bus_ = buildBusTab();
    buildTimingTab();
    ripple_ = new RipplePanel;
    senseOnly_ << ripple_;
    serial_ = new SerialPanel;   // R57
    snoop_ = new SnoopPanel;
    disks_ = new DiskServer(this);
    floppy_ = new FloppyPanel(disks_);
    floppyDebug_ = new FloppyDebug(disks_);
    hddSrv_ = new HddServer(this);
    connect(hddSrv_, &HddServer::note, this, [this](const QString &t) { log("DISK", t); statusBar()->showMessage(t); });
    hdd_ = new HddPanel(hddSrv_);
    connect(hdd_, &HddPanel::restartWanted, this, [this] { warmReset(); });
    connect(disks_, &DiskServer::note, this, [this](const QString &t) { log("DISK", t); statusBar()->showMessage(t); });
    connect(snoop_, &SnoopPanel::biosIdentified, this, [this](const QString &vendor, const QString &date) {
        if (vendor != romVendor_) romLearned_ = false;
        romVendor_ = vendor;
        romDate_ = date;
        if (vendor.isEmpty()) { setGuessText(" "); return; }
        log("APP", tr("System BIOS from the ROM image: %1 %2").arg(vendor, date));
        if (!tableMatchesRomVendor() && !tablePicked_ && loadVendorTable(vendor))
            QSettings().setValue("postlib/last", postLibBase_);
        if (!tableMatchesRomVendor())
            log("APP", tr("The loaded POST table (%1) is not for %2 - pick the right one in the Code library").arg(decodeName_, vendor));
        guessBios();
    });
    connect(snoop_, &SnoopPanel::slotOff, this, [this] { tablePicked_ = false; });
    connect(serial_, &SerialPanel::matched, this, [this](const QString &port, const QString &text) {
        log("SERIAL", tr("'%1' seen on %2").arg(text, port));
        statusBar()->showMessage(tr("Serial: '%1' seen on %2").arg(text, port));
        if (alarmSound_ && alarmSound_->isChecked()) QApplication::beep();
    });
    radio_ = new RadioPanel;
    connect(radio_, &RadioPanel::chip, this, [this](const QString &t, const char *state) { setChip(chipWifi_, t, state); });
    events_ = new QPlainTextEdit;
    events_->setReadOnly(true);
    machines_ = buildMachinesTab();
    devices_ = buildLinksTab();
    return railBox_;
}

QWidget *MainWindow::buildRailsTab()
{
    auto *inner = new QWidget;
    auto *g = new QGridLayout(inner);
    // R48: custom plot - any input the app receives, picked from a menu, saved between sessions
    auto *ch = new QHBoxLayout;
    customPick_ = new QToolButton;
    customPick_->setText(tr("Custom plot: choose inputs..."));
    customPick_->setPopupMode(QToolButton::InstantPopup);
    customPick_->setMenu(new QMenu(customPick_));
    connect(customPick_->menu(), &QMenu::aboutToShow, this, &MainWindow::fillCustomMenu);
    ch->addWidget(customPick_);
    ch->addStretch(1);
    g->addLayout(ch, 0, 0, 1, 2);
    customChart_ = new StripChart(tr("Custom"), tr("mixed units"));
    customChart_->setMinimumHeight(170);
    g->addWidget(customChart_, 1, 0, 1, 2);
    sigSel_ = QSettings().value("graph/custom").toStringList();
    customChart_->setVisible(!sigSel_.isEmpty());
    rebuildCustom();
    for (int r = 0; r < AOP_RAIL_COUNT; r++) {
        chartV_[r] = new StripChart(RailBox::railName(r), "V");
        chartV_[r]->addTrace(tr("PC"), RailBox::railColor(r));
        chartV_[r]->addTrace(tr("PSU"), QColor(0x70, 0x76, 0x80));
        g->addWidget(chartV_[r], 2 + r / 2, r % 2);
    }
    chartI_ = new StripChart(tr("Current"), "A");
    for (int r = 0; r < AOP_RAIL_COUNT; r++) traceI_[r] = chartI_->addTrace(RailBox::railName(r), RailBox::railColor(r));
    chartI_->setMinimumHeight(180);
    g->addWidget(chartI_, 5, 0, 1, 2);
    auto *laneTitle = new QLabel(tr("BUS LANES  - the pins streaming in the Logic analyser (Stream mode), last 10 s"));
    laneTitle->setObjectName("cardTitle");
    g->addWidget(laneTitle, 6, 0, 1, 2);
    busLanes_ = new LogicView;
    busLanes_->setSpanNs(10e9);
    g->addWidget(busLanes_, 7, 0, 1, 2);
    auto *sa = new QScrollArea;
    sa->setWidget(inner);
    sa->setWidgetResizable(true);
    return sa;
}

QWidget *MainWindow::buildBusTab()
{
    auto *w = new QWidget;
    auto *g = new QGridLayout(w);
    const char *names[12] = {QT_TR_NOOP("Bus CLK"), QT_TR_NOOP("OSC"), QT_TR_NOOP("I/O reads /s"), QT_TR_NOOP("I/O writes /s"), QT_TR_NOOP("Mem reads /s"), QT_TR_NOOP("Mem writes /s"),
                             QT_TR_NOOP("Refresh /s"), QT_TR_NOOP("DMA cycles /s"), QT_TR_NOOP("IOCHRDY waits /s"), QT_TR_NOOP("RESET"), QT_TR_NOOP("OSC present"), QT_TR_NOOP("CLK present")};
    for (int i = 0; i < 12; i++) {
        g->addWidget(new QLabel(tr(names[i]) + ":"), i % 6, (i / 6) * 2);
        vit_[i] = new QLabel("-");
        vit_[i]->setObjectName("vital");
        g->addWidget(vit_[i], i % 6, (i / 6) * 2 + 1);
    }
    auto *irq = new QGroupBox(tr("IRQ / DRQ activity"));
    auto *ig = new QGridLayout(irq);
    for (int i = 0; i < 16; i++) {
        irqLed_[i] = new QLabel(QString("IRQ%1").arg(i));
        irqLed_[i]->setAlignment(Qt::AlignCenter);
        irqLed_[i]->setMinimumWidth(56);
        irqLed_[i]->setStyleSheet("background:#23262B;color:#4A4F57;border-radius:3px;padding:3px");
        ig->addWidget(irqLed_[i], i / 8, i % 8);
    }
    for (int i = 0; i < 8; i++) {
        drqLed_[i] = new QLabel(QString("DRQ%1").arg(i));
        drqLed_[i]->setAlignment(Qt::AlignCenter);
        drqLed_[i]->setStyleSheet("background:#23262B;color:#4A4F57;border-radius:3px;padding:3px");
        ig->addWidget(drqLed_[i], 2, i);
    }
    g->addWidget(irq, 6, 0, 1, 4);
    g->setRowStretch(7, 1);
    g->setColumnStretch(4, 1);
    return w;
}

QWidget *MainWindow::buildTimingTab()
{
    timingTable_ = new QTableWidget(AOP_RAIL_COUNT + 3, 5);
    timingTable_->setHorizontalHeaderLabels({tr("10 % at ms"), tr("90 % at ms"), tr("Rise ms"), tr("ATX spec"), tr("Result")});
    QStringList rows;
    for (int r = 0; r < AOP_RAIL_COUNT; r++) rows << RailBox::railName(r);
    rows << tr("PSU PWR_OK") << tr("PG released to board") << tr("First POST code");
    timingTable_->setVerticalHeaderLabels(rows);
    timingTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    timingTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    return timingTable_;
}

QWidget *MainWindow::buildMachinesTab()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    auto *h = new QHBoxLayout;
    auto *add = new QPushButton(tr("Add machine..."));
    auto *edit = new QPushButton(tr("Edit..."));
    auto *del = new QPushButton(tr("Delete"));
    auto *runs = new QPushButton(tr("Stored runs"));
    connect(add, &QPushButton::clicked, this, [this] { editMachine(true); });
    connect(edit, &QPushButton::clicked, this, [this] { editMachine(false); });
    connect(runs, &QPushButton::clicked, this, &MainWindow::showRuns);
    connect(del, &QPushButton::clicked, this, [this] {
        int r = machTable_->currentRow();
        if (r < 0) return;
        if (QMessageBox::question(this, tr("Delete"), tr("Delete this machine record?")) == QMessageBox::Yes) {
            db_.remove(machTable_->item(r, 0)->data(Qt::UserRole).toInt());
            reloadMachines();
        }
    });
    machine_ = new QComboBox;
    machine_->setMinimumWidth(180);
    h->addWidget(new QLabel(tr("On the bench now:")));
    h->addWidget(machine_);
    for (auto *b : {add, edit, del, runs}) h->addWidget(b);
    h->addStretch();
    v->addLayout(h);
    machTable_ = new QTableWidget(0, 6);
    machTable_->setHorizontalHeaderLabels({tr("Name"), tr("Board"), tr("CPU"), tr("BIOS"), tr("PSU"), tr("Notes")});
    machTable_->horizontalHeader()->setStretchLastSection(true);
    machTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    machTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    v->addWidget(machTable_);
    return w;
}

QWidget *MainWindow::buildLinksTab()
{
    linkTable_ = new QTableWidget(0, 12);
    linkTable_->setHorizontalHeaderLabels({tr("Board"), tr("Port"), tr("USB"), tr("Unique ID"), tr("Firmware"),
                                           tr("Partner"), tr("Cat6 baud"), tr("Cat6"), tr("Cat6 ok / bad / lost"),
                                           tr("RTT ms"), tr("Sync offset"), tr("Capabilities")});
    linkTable_->horizontalHeader()->setStretchLastSection(true);
    linkTable_->verticalHeader()->setVisible(false);
    linkTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    auto *h = new QHBoxLayout;
    for (auto *c : {chipCat6_, chipSync_, chipWifi_}) h->addWidget(c);
    h->addStretch(1);
    v->addLayout(h);
    v->addWidget(linkTable_, 1);
    return w;
}

void MainWindow::updateFirmware()
{
    FwUpdateDialog dlg(link_, [this] { disconnectSource(); }, this);
    dlg.exec();
    refreshSources();
}

void MainWindow::buildMenus()
{
    auto *file = menuBar()->addMenu(tr("&File"));
    file->addAction(tr("POST code library..."), this, &MainWindow::showPostLibrary);
    file->addAction(tr("Load single POST decode table..."), this, &MainWindow::loadDecodeTable);
    file->addAction(tr("Load beep code table..."), this, &MainWindow::loadBeepTable);
    file->addAction(tr("Connect / Disconnect"), QKeySequence("Ctrl+Shift+C"), this, [this] { connectBtn_->click(); });
    file->addAction(tr("Refresh ports"), QKeySequence("Ctrl+Shift+R"), this, &MainWindow::refreshSources);
    file->addAction(tr("Filter panels"), QKeySequence("Ctrl+F"), this, [this] { ws_->focusFilter(); });
    file->addSeparator();
    file->addAction(tr("Export POST log..."), QKeySequence("Ctrl+Shift+L"), this, &MainWindow::exportPostLog);
    file->addAction(tr("Export events..."), QKeySequence("Ctrl+Shift+E"), this, &MainWindow::exportEvents);
    file->addAction(tr("Save diagnostic bundle..."), QKeySequence("Ctrl+Shift+B"), this, &MainWindow::saveDiagnosticBundle);
    file->addSeparator();
    file->addAction(tr("Firmware update..."), this, &MainWindow::updateFirmware);   // R1
    file->addSeparator();
    file->addAction(tr("Quit"), QKeySequence("Ctrl+Q"), qApp, &QApplication::quit);

    auto *view = menuBar()->addMenu(tr("&View"));
    auto *themeGroup = new QActionGroup(view);
    const QString themeNow = qEnvironmentVariable("ATXOVP_THEME", QSettings().value("ui/theme", "dark").toString());
    for (const char *t : {"dark", "light"}) {
        const QString id = t;
        auto *a = view->addAction(id == "light" ? tr("Light theme") : tr("Dark theme"));
        a->setActionGroup(themeGroup);
        a->setCheckable(true);
        a->setChecked(themeNow == id);
        connect(a, &QAction::triggered, this, [this, id] {
            if (qEnvironmentVariableIsSet("ATXOVP_THEME")) return;
            QSettings().setValue("ui/theme", id);
            QMessageBox::information(this, tr("Theme"), tr("The new theme appears after the app has started again."));
        });
    }

    auto *settings = menuBar()->addMenu(tr("S&ettings"));
    settings->addAction(tr("Colour / alarm thresholds..."), this, &MainWindow::editLimits);
    settings->addAction(tr("Expert override (lift ARM / partial-rail interlocks)..."), this, &MainWindow::startOverride);
    settings->addAction(tr("Sense board protection (trips, temperature, crowbar, calibration)..."), this, [this] {
        openProtection(false);
    });
    auto *againCard = settings->addAction(tr("Connect again by itself when the card is plugged in again"));
    againCard->setCheckable(true);
    againCard->setChecked(QSettings().value("link/autoReconnect", false).toBool());
    connect(againCard, &QAction::toggled, this, [](bool on) { QSettings().setValue("link/autoReconnect", on); });
    auto *right = settings->addAction(tr("List of features on the right side"));
    right->setCheckable(true);
    right->setChecked(ws_->listRight());
    connect(right, &QAction::toggled, ws_, &Workspace::setListRight);
    auto *lang = settings->addMenu(tr("Language"));
    auto *group = new QActionGroup(lang);
    for (const char *l : {"en", "de"}) {
        const QString code = l;
        auto *a = lang->addAction(code == "de" ? "Deutsch" : "English");
        a->setActionGroup(group);
        a->setCheckable(true);
        a->setChecked(QSettings().value("ui/language", "en").toString() == code);
        connect(a, &QAction::triggered, this, [this, code] { chooseLanguage(code); });
    }
    settings->addAction(tr("Put all panels back as they were at first"), this, [this] { ws_->reset(); });

    auto *sim = menuBar()->addMenu(tr("&Simulator"));
    for (int r : {AOP_RAIL_P12, AOP_RAIL_P5, AOP_RAIL_P33})
        sim->addAction(tr("Inject over-current on %1").arg(RailBox::railName(r)), this, [this, r] {
            if (auto *s = qobject_cast<SimLink *>(link_)) s->sim()->injectOvercurrent(r);
        });
    sim->addAction(tr("Make the BIOS hang after code 2A"), this, [this] {
        if (auto *s = qobject_cast<SimLink *>(link_)) s->sim()->setHangAtCode(0x2A);
    });
    sim->addAction(tr("No hang"), this, [this] {
        if (auto *s = qobject_cast<SimLink *>(link_)) s->sim()->setHangAtCode(-1);
    });

    auto *fdd = sim->addMenu(tr("Floppy drive on the cable"));
    auto *fg = new QActionGroup(fdd);
    for (int i = 0; i < Simulator::FloppyFaults; i++) {
        auto *a = fdd->addAction(Simulator::floppyFaultName(i));
        a->setCheckable(true);
        a->setChecked(!i);
        fg->addAction(a);
        connect(a, &QAction::triggered, this, [this, i] { if (auto *s = qobject_cast<SimLink *>(link_)) s->sim()->setFloppyFault(i); });
    }

    auto *bf = sim->addMenu(tr("Motherboard bus fault"));
    auto *bg = new QActionGroup(bf);
    for (int i = 0; i < FaultPanel::simFaults().size(); i++) {
        auto *a = bf->addAction(FaultPanel::simFaults()[i].first);
        a->setCheckable(true);
        a->setChecked(!i);
        bg->addAction(a);
        connect(a, &QAction::triggered, this, [this, i] { faults_->setSimFault(i); });
    }

    auto *lost = sim->addAction(tr("DS18B20 stops answering"));
    lost->setObjectName("simSensorLost");
    lost->setCheckable(true);
    connect(lost, &QAction::toggled, this, [this](bool on) {
        if (auto *s = qobject_cast<SimLink *>(link_)) s->sim()->setSensorLost(on);
    });

    auto *ad = menuBar()->addMenu(tr("&Adaptors"));
    for (int i = 0; i < AdaptorBox::COUNT; i++) {
        if (i == AdaptorBox::Keyboard || i == AdaptorBox::Controller) ad->addSeparator();
        ad->addAction(AdaptorBox::name(i), this, [this, i] { AdaptorBox::show(this, i); });
    }
    ad->addSeparator();
    ad->addAction(tr("Show each picture again when it is needed"), this, [this] { AdaptorBox::forget(); statusBar()->showMessage(tr("Each picture comes up once more."), 4000); });

    auto *docs = menuBar()->addMenu(tr("&Documentation"));
    const auto fill = [this, docs] {
        docs->clear();
        const QStringList k = DocsPanel::kinds();
        for (int i = 0; i < k.size(); i++) {
            const int n = docs_->count(i);
            docs->addAction(n ? QString("%1 (%2)").arg(k[i]).arg(n) : tr("%1 - not added yet").arg(k[i]), this, [this, i] { docs_->select(i); ws_->show("docs"); });
        }
        docs->addSeparator();
        docs->addAction(tr("Import... (%1)").arg(DocsPanel::accepted()), this, [this] { ws_->show("docs"); if (auto *b = docs_->findChild<QPushButton *>("primary")) b->click(); });
    };
    fill();
    connect(docs_, &DocsPanel::changed, docs, fill);

    auto *help = menuBar()->addMenu(tr("&Help"));
    help->addAction(tr("Keyboard shortcuts"), this, &MainWindow::showShortcuts);
    help->addAction(tr("About"), this, [this] {
        QMessageBox::about(this, tr("About"),
                           tr("<b>BUSRANGER</b> %1<br>ISA POST/bus monitor; sense board optional (without it the rails come from the ISA card).<br>"
                              "Protocol v%2. Esc = E-STOP from anywhere in the app.")
                               .arg(ATXOVP_APP_VERSION).arg(AOP_VERSION));
    });
}

// ================================================================ connection
void MainWindow::refreshSources()
{
    const QString keep = source_->count() ? source_->currentData().toString() : QSettings().value("link/lastPort").toString();
    source_->clear();
    source_->addItem(tr("Simulated rig"), QString());
    for (const auto &p : QSerialPortInfo::availablePorts()) {
        QString label = p.portName();
        if (!p.description().isEmpty()) label += " - " + p.description();
        source_->addItem(label, p.portName());
    }
    if (!keep.isEmpty()) {
        if (const int i = source_->findData(keep); i >= 0) source_->setCurrentIndex(i);
    }
}

void MainWindow::updateConnectionUi()
{
    const bool on = link_ != nullptr;
    for (auto *a : std::as_const(quickSense_)) a->setEnabled(on);
    if (quickIsa_) quickIsa_->setEnabled(on);
    if (quickReset_) quickReset_->setEnabled(on);
}

void MainWindow::exportEvents()
{
    const QString fn = QFileDialog::getSaveFileName(this, tr("Export events"), "events.txt", "Text (*.txt)");
    if (fn.isEmpty()) return;
    QFile f(fn);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, tr("Export events"), tr("Could not write %1: %2").arg(fn, f.errorString()));
        return;
    }
    f.write((eventLines_.join('\n') + '\n').toUtf8());   // every event, also the ones a filter hides
    statusBar()->showMessage(tr("Exported events to %1").arg(QFileInfo(fn).fileName()), 5000);
}

void MainWindow::showShortcuts()
{
    QMessageBox::information(
        this, tr("Keyboard shortcuts"),
        tr("<b>Global</b><br>"
           "Esc &mdash; E-STOP (cut power / stop SID tester)<br>"
           "F11 &mdash; Toggle full screen<br>"
           "Right Ctrl &mdash; Release keyboard from test PC<br><br>"
           "<b>Window</b><br>"
           "Ctrl+Shift+C &mdash; Connect / Disconnect<br>"
           "Ctrl+Shift+R &mdash; Refresh serial ports<br>"
           "Ctrl+F &mdash; Filter panels in the sidebar<br>"
           "Ctrl+Shift+L &mdash; Export POST log (CSV)<br>"
           "Ctrl+Shift+E &mdash; Export events (TXT)<br>"
           "Ctrl+Shift+B &mdash; Save diagnostic bundle (ZIP)<br>"
           "Ctrl+Q &mdash; Quit"));
}

void MainWindow::connectSource()
{
    const QString port = source_->currentData().toString();
    Link *l = port.isEmpty() ? static_cast<Link *>(new SimLink(this)) : new SerialLink(port, this);
    if (auto *s = qobject_cast<SimLink *>(l))
        if (auto *a = findChild<QAction *>("simSensorLost")) s->sim()->setSensorLost(a->isChecked());
    connect(l, &Link::frameReceived, this, &MainWindow::onFrame);
    connect(l, &Link::status, this, [this](const QString &s) { statusBar()->showMessage(s); log("LINK", s); });
    connect(l, &Link::connectionLost, this, [this, l](const QString &reason) {
        if (link_ != l) return;
        disconnectSource();
        refreshSources();
        const QString msg = tr("Card disconnected: %1").arg(reason);
        log("LINK", msg);
        statusBar()->showMessage(msg, 8000);
    }, Qt::QueuedConnection);
    if (!l->open()) { l->deleteLater(); return; }
    if (!port.isEmpty()) { QSettings().setValue("link/lastPort", port); cardPort_ = port; }
    link_ = l;
    updateConnectionUi();
    analyzer_->setLink(l);
    capture_->setLink(l);
    faults_->setLink(l);
    sid_->setLink(l);
    stateLbl_->setText(tr("CONNECTED"));                     // until the sense board says what the PC does
    pcState_->setText(tr("Connected"));
    boardTest_->setLink(l);
    ripple_->setLink(l);
    snoop_->setLink(l);
    screen_->setLink(l);
    radio_->setLink(l);
    disks_->setLink(l);
    floppyDebug_->recorder()->setLink(l);
    floppyDebug_->lines()->setLink(l);
    hddSrv_->setLink(l);
    com_->setLink(l);
    mouse_->setLink(l);
    startUp_->setLink(l);
    menu_->setLink(l);
    bios_->setLink(l);
    romEmu_->setLink(l);
    vbios_->setLink(l);
    conn_->setLink(l);
    net_->box()->setLink(l);
    if (prot_) prot_->setLink(l);
    ai_->onLink();
    if (qobject_cast<SimLink *>(l)) simPostTable(true);
    connectBtn_->setText(tr("Disconnect"));
    source_->setEnabled(false);
}

void MainWindow::simPostTable(bool on)
{
    const QString name = tr("Simulated BIOS");
    if (!on) {
        biosGuess_->setText(" ");
        if (decodeName_ != name) return;   // another table was picked meanwhile: keep it
        decode_ = savedDecode_; decodeName_ = savedDecodeName_; postLibBase_ = savedLibBase_;
        return;
    }
    savedDecode_ = decode_; savedDecodeName_ = decodeName_; savedLibBase_ = postLibBase_;
    decode_ = Simulator::postMeanings();
    decodeName_ = name;
    postLibBase_.clear();
    postDesc_->setText(tr("press PC on"));
    biosGuess_->setText(tr("BIOS: detected from the POST codes after Power ON"));
}

void MainWindow::disconnectSource()
{
    if (!link_) return;
    hddSrv_->setLink(nullptr);
    com_->setLink(nullptr);
    mouse_->setLink(nullptr);
    startUp_->setLink(nullptr);
    menu_->setLink(nullptr);
    floppyDebug_->recorder()->setLink(nullptr);
    floppyDebug_->lines()->setLink(nullptr);           // lets go of a real drive
    disks_->setLink(nullptr);                         // first: it takes the drives away from the test PC
    if (qobject_cast<SimLink *>(link_)) simPostTable(false);
    link_->close();
    link_->deleteLater();
    link_ = nullptr;
    if (ai_) ai_->onLink();
    if (analyzer_) analyzer_->setLink(nullptr);
    if (capture_) capture_->setLink(nullptr);
    if (faults_) faults_->setLink(nullptr);
    if (sid_) sid_->setLink(nullptr);
    if (boardTest_) boardTest_->setLink(nullptr);
    if (ripple_) ripple_->setLink(nullptr);
    if (snoop_) snoop_->setLink(nullptr);
    if (screen_) screen_->setLink(nullptr);
    if (radio_) radio_->setLink(nullptr);
    if (prot_) prot_->setLink(nullptr);
    if (bios_) bios_->setLink(nullptr);
    if (romEmu_) romEmu_->setLink(nullptr);
    if (vbios_) vbios_->setLink(nullptr);
    if (conn_) conn_->setLink(nullptr);
    if (net_) net_->box()->setLink(nullptr);
    if (connectBtn_) connectBtn_->setText(tr("Connect"));
    if (source_) source_->setEnabled(true);
    updateConnectionUi();
    if (stateLbl_) stateLbl_->setText(tr("NOT CONNECTED"));
    if (pcState_) pcState_->setText(tr("Not connected"));
    disarm();
    if (senseLbl_) senseLbl_->setText(" ");
    setTemps(AOP_TEMP_NONE, AOP_TEMP_NONE);
    lastProbes_.clear();
    if (probeArea_) probeArea_->hide();
    lastSenseParts_ = -1;
    for (auto *c : {chipIsa_, chipSense_, chipCat6_, chipSync_})
        if (c) setChip(c, c->text().section(' ', 0, 0) + " -", "off");
}

void MainWindow::sendPower(int cmd)
{
    if (!link_) { statusBar()->showMessage(tr("Not connected")); return; }
    if (cmd == AOP_PWR_OFF) disarm();
    uint8_t c = uint8_t(cmd);
    link_->send(AOP_NODE_SENSE, AOP_POWER_CMD, &c, 1, AOP_F_ACK_REQ);
    if (cmd == AOP_PWR_ON || cmd == AOP_PWR_SAFE_FIRST || cmd == AOP_PWR_CYCLE) {
        if (runId_ >= 0) db_.finishRun(runId_, tr("superseded"));
        runId_ = db_.startRun(machine_->currentData().toInt(), cmd == AOP_PWR_SAFE_FIRST ? "safe-first" : "power-on");
        startRun();
        lastPost_t_ = -1;
        releaseT_ = -1;
        for (int r = 0; r < timingTable_->rowCount(); r++)
            for (int c2 = 0; c2 < timingTable_->columnCount(); c2++) timingTable_->setItem(r, c2, cell(""));
    }
    const char *n[] = {"OFF", "ON", "SAFE FIRST POWER-UP", "CYCLE"};
    log("CMD", tr("Power %1").arg(n[cmd]));
}

void MainWindow::sendRails()
{
    if (!link_) { statusBar()->showMessage(tr("Not connected")); return; }
    aop_rail_cmd_t c{};
    for (int i = 0; i < 4; i++)
        if (railBtn_[i]->isChecked()) c.on_mask |= uint8_t(1 << i);   // bit order = enum aop_rail for 0..3
    const bool has5 = c.on_mask & (1 << AOP_RAIL_P5);
    const bool nonStandard = c.on_mask && !has5;
    const bool ovr = overrideSecondsLeft_ > 0;   // R3: expert override lifts the ARM rule + partial limit
    if (ovr) {
        c.flags |= AOP_RC_OVERRIDE | AOP_RC_ARMED;
        if (releasePg_->isChecked()) c.flags |= AOP_RC_RELEASE_PG;
        link_->send(AOP_NODE_SENSE, AOP_RAIL_CMD, &c, sizeof c, AOP_F_ACK_REQ);
        log("CMD", tr("Rails -> mask %1 under EXPERT OVERRIDE").arg(c.on_mask, 4, 2, QChar('0')));
        return;
    }
    if (nonStandard && armSecondsLeft_ <= 0) {
        QMessageBox::warning(this, tr("ARM required"),
                             tr("Rails on without +5 V is a non-standard combination that can upset some boards "
                                "(op-amps, RS-232 drivers, latch-up).\n\nPress ARM first, then Apply within 30 s."));
        return;
    }
    if (nonStandard) {
        QStringList on;
        for (int i = 0; i < 4; i++) if (c.on_mask & (1 << i)) on << kSwitchable[i];
        if (QMessageBox::question(this, tr("Confirm"),
                                  tr("Turn on: %1\nwithout +5 V.\n\nAuto-off after 10 s. E-STOP always works.\n\nProceed?")
                                      .arg(on.join(", "))) != QMessageBox::Yes)
            return;
        c.flags |= AOP_RC_ARMED;
    }
    if (releasePg_->isChecked()) c.flags |= AOP_RC_RELEASE_PG;
    link_->send(AOP_NODE_SENSE, AOP_RAIL_CMD, &c, sizeof c, AOP_F_ACK_REQ);
    log("CMD", tr("Rails -> mask %1%2").arg(c.on_mask, 4, 2, QChar('0')).arg(c.flags & AOP_RC_RELEASE_PG ? ", PG released" : ""));
}

void MainWindow::updateArm()
{
    if (armSecondsLeft_ > 0) {
        armBtn_->setText(tr("ARMED %1 s").arg(armSecondsLeft_));
        armBtn_->setProperty("armed", true);
        armLbl_->setText(tr("Non-standard combinations allowed for %1 s.").arg(armSecondsLeft_));
    } else {
        armBtn_->setText(tr("ARM"));
        armBtn_->setProperty("armed", false);
        armLbl_->setText(tr("Rails on without +5 V need ARM + confirm. Hardware trips stay active in every mode."));
    }
    armBtn_->style()->unpolish(armBtn_);
    armBtn_->style()->polish(armBtn_);
}

// Cancel ARM: E-STOP, any trip, Power OFF and disconnect all end the armed window at once.
void MainWindow::disarm()
{
    const bool was = armSecondsLeft_ > 0;
    armSecondsLeft_ = 0;
    armTimer_.stop();
    if (armBtn_) updateArm();
    if (was) log("CMD", tr("ARM cancelled"));
    endOverride(tr("cancelled"));
}

// R3: expert override - deliberate, confirmed, time-limited, logged. Lifts only the app/firmware interlocks (ARM rule,
// partial-rail time limit). Hardware OV/OC trips, E-OFF, E-STOP, temperature and link-loss stops stay active.
// ---------------------------------------------------------------- R2 programmed sequences
void MainWindow::reloadSequences()
{
    const QString cur = seqCombo_->currentText();
    seqCombo_->clear();
    for (const auto &s : RailSequence::load()) seqCombo_->addItem(s.name);
    const int i = seqCombo_->findText(cur);
    if (i >= 0) seqCombo_->setCurrentIndex(i);
}

void MainWindow::editSequence()
{
    auto list = RailSequence::load();
    const int i = seqCombo_->currentIndex();
    RailSequence base = i >= 0 && i < list.size() ? list[i] : RailSequence{tr("New sequence"), {}};
    SequenceEditor dlg(base, this);
    if (dlg.exec() != QDialog::Accepted) return;
    const RailSequence r = dlg.result();
    if (r.name.isEmpty() || r.steps.isEmpty()) return;
    bool replaced = false;
    for (auto &s : list) if (s.name == r.name) { s = r; replaced = true; }
    if (!replaced) list << r;
    RailSequence::save(list);
    reloadSequences();
    seqCombo_->setCurrentIndex(seqCombo_->findText(r.name));
    log("APP", tr("Sequence '%1' saved (%2 steps)").arg(r.name).arg(r.steps.size()));
}

void MainWindow::runSequence()
{
    if (!link_) { statusBar()->showMessage(tr("Not connected")); return; }
    const auto list = RailSequence::load();
    const int i = seqCombo_->currentIndex();
    if (i < 0 || i >= list.size()) return;
    const RailSequence &s = list[i];
    const bool ovr = overrideSecondsLeft_ > 0;
    if (s.nonStandard() && !ovr && armSecondsLeft_ <= 0) {
        QMessageBox::warning(this, tr("ARM required"), tr("'%1' leaves rails on without +5 V. Press ARM first, then Run "
                                                          "within 30 s.").arg(s.name));
        return;
    }
    if (QMessageBox::question(this, tr("Run sequence"), tr("Run '%1'?\n\n%2\n\nE-STOP (Esc) always works.")
                                                             .arg(s.name, s.describe())) != QMessageBox::Yes)
        return;
    aop_sequence_t q{};
    q.cmd = 1;
    q.nsteps = uint8_t(std::min<int>(s.steps.size(), AOP_SEQ_MAX_STEPS));
    q.flags = uint8_t((armSecondsLeft_ > 0 ? AOP_RC_ARMED : 0) | (ovr ? AOP_RC_OVERRIDE | AOP_RC_ARMED : 0));
    for (int k = 0; k < q.nsteps; k++) q.step[k] = s.steps[k];
    link_->send(AOP_NODE_SENSE, AOP_SEQUENCE, &q, sizeof q);
    log("CMD", tr("Sequence '%1' started%2").arg(s.name, ovr ? tr(" (EXPERT OVERRIDE)") : QString()));
    const int m = machine_->currentData().toInt();
    if (m > 0) QSettings().setValue(QString("seq/machine/%1").arg(m), s.name);
}

// ---------------------------------------------------------------- R56 test loop
void MainWindow::runTestHeadless(const QString &file, int runs)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) { fprintf(stderr, "cannot open %s\n", qPrintable(file)); QApplication::exit(2); return; }
    const QString text = QString::fromUtf8(f.readAll());
    int n = 0;
    const QString err = TestLoop::check(text, &n);
    if (!err.isEmpty()) { fprintf(stderr, "script error: %s\n", qPrintable(err)); QApplication::exit(2); return; }
    if (!link_) connectSource();
    QTimer::singleShot(1000, this, [this, text, runs] {
        testLoop()->runScript(text, runs);
        auto *poll = new QTimer(this);
        connect(poll, &QTimer::timeout, this, [this, poll] {
            if (testLoop_->running()) return;
            poll->stop();
            for (const QString &l : testLoop_->runLog()) printf("%s\n", qPrintable(l));
            printf("RESULT passed %d failed %d\n", testLoop_->passed(), testLoop_->failed());
            fflush(stdout);
            QApplication::exit(testLoop_->failed() ? 1 : 0);
        });
        poll->start(200);
    });
}

// The PC's own power button, pressed by the ISA card. Rev 2.17 has no output for it: its reset lead can stand in.
void MainWindow::pressPowerButton(int ms)
{
    if (!link_) { statusBar()->showMessage(tr("Not connected")); return; }
    aop_isa_pwr_btn_t c{uint16_t(ms), 0, 0};
    if (isaHwRev_ == 217) {
        if (!leadMoved_ && QMessageBox::question(this, tr("Rev 2.17: is the lead moved?"),
                tr("This card has no power button output. Its reset lead can stand in: move it from the motherboard's RESET header to the POWER BUTTON "
                   "header, with J_RST_MB pin 2 on the header's GND pin.\n\nWarm reset from the card then does nothing until the lead is back and the card has "
                   "restarted. Keep the card's USB cable plugged in.\n\nIs the lead on the POWER BUTTON header now?")) != QMessageBox::Yes) return;
        leadMoved_ = true;
        c.flags = AOP_PBF_LEAD_MOVED;
    }
    if (ms > 1000 && QMessageBox::question(this, tr("Force the PC off?"), tr("Holding the power button switches the PC off at once. Unsaved data in it is lost.")) != QMessageBox::Yes) return;
    pwrAnswered_ = false;
    link_->send(AOP_NODE_ISA, AOP_ISA_PWR_BTN, &c, sizeof c);
    QTimer::singleShot(1500, this, [this] { if (!pwrAnswered_ && link_) log("CMD", tr("Power button: the card did not answer (needs ISA card firmware 0.1.27)")); });
}

void MainWindow::onPwrStatus(const aop_isa_pwr_status_t &s)
{
    pwrAnswered_ = true;
    switch (s.err) {
    case AOP_PBE_OK: log("CMD", s.pressed ? tr("Power button pressed for %1 ms").arg(s.ms) : tr("Power button let go")); break;
    case AOP_PBE_BUSY: log("CMD", tr("Power button is still pressed")); break;
    case AOP_PBE_NO_OUTPUT: leadMoved_ = false; log("CMD", tr("Power button: this card has no output for it")); break;
    default: log("CMD", tr("Power button: length not possible")); break;
    }
}

TestLoop *MainWindow::testLoop()
{
    if (testLoop_) return testLoop_;
    TestHooks h;
    h.connected = [this] { return link_ != nullptr; };
    h.power = [this](int cmd) { sendPower(cmd); };
    h.reset = [this](int ms) {
        if (!link_) return;
        const uint16_t m = uint16_t(ms);
        link_->send(AOP_NODE_ISA, AOP_ISA_RESET_REQ, &m, sizeof m);
        link_->send(AOP_NODE_SENSE, AOP_ISA_RESET_REQ, &m, sizeof m);
    };
    h.sequence = [this](const QString &name, bool armed) -> QString {
        if (!link_) return tr("not connected");
        for (const auto &s : RailSequence::load()) {
            if (s.name.compare(name, Qt::CaseInsensitive) != 0) continue;
            aop_sequence_t q{};
            q.cmd = 1;
            q.nsteps = uint8_t(std::min<int>(s.steps.size(), AOP_SEQ_MAX_STEPS));
            q.flags = uint8_t((armed ? AOP_RC_ARMED : 0) | (overrideSecondsLeft_ > 0 ? AOP_RC_OVERRIDE | AOP_RC_ARMED : 0));
            for (int k = 0; k < q.nsteps; k++) q.step[k] = s.steps[k];
            link_->send(AOP_NODE_SENSE, AOP_SEQUENCE, &q, sizeof q);
            log("CMD", tr("Sequence '%1' started by a test script").arg(s.name));
            return {};
        }
        return tr("no sequence called '%1'").arg(name);
    };
    h.log = [this](const QString &type, const QString &text) { log(type, text); };
    h.machine = [this] { return machine_->currentText(); };
    testLoop_ = new TestLoop(h, this);
    return testLoop_;
}

void MainWindow::startOverride()
{
    bool ok = false;
    const QString typed = QInputDialog::getText(
        this, tr("Expert override"),
        tr("Expert override lifts the ARM rule and the partial-rail time limit for 10 minutes.\n"
           "Hardware OV/OC trips, E-OFF, E-STOP (Esc), temperature and link-loss stops stay active.\n"
           "Every rail command is logged.\n\nType OVERRIDE to continue:"),
        QLineEdit::Normal, QString(), &ok);
    if (!ok || typed.trimmed() != "OVERRIDE") return;
    overrideSecondsLeft_ = 600;
    overrideTimer_.start();
    updateOverride();
    log("CMD", tr("EXPERT OVERRIDE ON (10 min)"));
}

void MainWindow::endOverride(const QString &why)
{
    if (overrideSecondsLeft_ <= 0) return;
    overrideSecondsLeft_ = 0;
    overrideTimer_.stop();
    updateOverride();
    log("CMD", tr("EXPERT OVERRIDE OFF (%1)").arg(why));
}

void MainWindow::updateOverride()
{
    if (!overrideLbl_) return;
    overrideLbl_->setVisible(overrideSecondsLeft_ > 0);
    overrideLbl_->setText(tr("EXPERT OVERRIDE %1:%2 - no ARM rule, no partial-rail limit. Hardware trips, E-OFF, E-STOP "
                             "still active.").arg(overrideSecondsLeft_ / 60).arg(overrideSecondsLeft_ % 60, 2, 10, QChar('0')));
}

void MainWindow::estop()
{
    if (auto *sid = findChild<SidPanel *>()) sid->stop();   // the tester board has its own supply
    if (link_) link_->send(AOP_NODE_SENSE, AOP_ESTOP);
    disarm();
    if (ai_) ai_->onEstop();
    for (auto *b : railBtn_) b->setChecked(false);
    log("CMD", tr("E-STOP sent"));
    statusBar()->showMessage(tr("E-STOP sent"));
}

void MainWindow::log(const QString &type, const QString &text)
{
    const QString line = QString("%1  %2  %3").arg(QDateTime::currentDateTime().toString("HH:mm:ss.zzz"), type, text);
    eventLines_ << line;
    if (eventLines_.size() > 20000) eventLines_.removeFirst();
    const QString kind = eventFilter_.contains(type) ? type : QStringLiteral("OTHER");
    auto *t = eventFilter_.value(kind);
    if (!t || t->isChecked()) events_->appendPlainText(line);
    db_.addEvent(runId_, QDateTime::currentMSecsSinceEpoch() / 1000.0, type, text);
}

double MainWindow::toSense(uint8_t node, uint64_t ts_us) const
{
    double t = double(ts_us) / 1e6;
    return node == AOP_NODE_ISA ? t - isaOffset_s_ : t;
}

// ================================================================ frames
void MainWindow::onFrame(const Frame &f)
{
    framesSeen_++;
    if (ai_) ai_->onFrame(f);
    const uint8_t src = f.hdr.src;
    if (link_) nodePort_[src] = link_->name();
    if (src == AOP_NODE_RADIO) {   // the ESP32: only its own tab and the device list
        if (radio_) radio_->onFrame(f);
        if (net_) net_->box()->onFrame(f);
        conn_->onFrame(f);
        aop_device_info_t d;
        if (f.hdr.type == AOP_DEVICE_INFO && take(f, d)) onDeviceInfo(d);
        return;
    }
    conn_->onFrame(f);
    if (src == AOP_NODE_BIOS) { bios_->onFrame(f); romEmu_->onFrame(f); floppyDebug_->lines()->onFrame(f); floppyDebug_->recorder()->onFrame(f); return; }
    if (f.hdr.type == AOP_FW_STATUS && vbios_->busy()) { vbios_->onFrame(f); return; }   // not an FPGA design from the board test
    if (boardTest_) boardTest_->onFrame(f);
    if (testLoop_) testLoop_->onFrame(f, 0);
    if (prot_) prot_->onFrame(f);
    if (ripple_) ripple_->onFrame(f);
    switch (f.hdr.type) {
    case AOP_POST_CODE: { aop_post_code_t p; if (take(f, p)) { onPostCode(p, toSense(src, p.ts_us)); screen_->onPost(p.value, decode_.value(p.value)); } break; }
    case AOP_RAIL_SAMPLES: {
        aop_rail_samples_t s;
        if (!take(f, s)) break;
        lastSenseMs_ = QDateTime::currentMSecsSinceEpoch();
        if (isaOnly_) updateSenseMode();
        onRailSamples(s);
        break;
    }
    case AOP_SLOT_RAILS: { aop_slot_rails_t s; if (take(f, s)) onSlotRails(s); faults_->onFrame(f); break; }
    case AOP_BUS_VITALS: { aop_bus_vitals_t v; if (take(f, v)) onVitals(v); faults_->onFrame(f); break; }
    case AOP_POWER_STATE: { aop_power_state_t s; if (take(f, s)) onPowerState(s); break; }
    case AOP_POWERUP_TIMING: { aop_powerup_timing_t t; if (take(f, t)) onTiming(t); break; }
    case AOP_DEVICE_INFO: { aop_device_info_t d; if (take(f, d)) onDeviceInfo(d); break; }
    case AOP_BEEP_EVENT: {
        aop_beep_t b;
        if (!take(f, b)) break;
        beeps_.add({toSense(src, b.ts_us), b.dur_us / 1000.0, b.freq_hz});
        lastBeepWallMs_ = QDateTime::currentMSecsSinceEpoch();
        beepLbl_->setText(tr("Beeping..."));
        break;
    }
    case AOP_SERIAL_DATA: {
        aop_serial_hdr_t h{};
        if (take(f, h)) serial_->onFrame(f, toSense(src, h.ts_us));
        break;
    }
    case AOP_ISA_PWR_STATUS: { aop_isa_pwr_status_t s{}; if (take(f, s)) onPwrStatus(s); break; }
    case AOP_TRIG_STATUS: { aop_trig_status_t s{}; if (take(f, s)) { snoop_->trig()->onStatus(s); analyzer_->onTrig(s); } break; }
    case AOP_IO_WATCH:
    case AOP_ROM_DATA:
        snoop_->onFrame(f);
        break;
    case AOP_SCREEN_DATA:
    case AOP_SCREEN_REGS:
        screen_->onFrame(f);
        break;
    case AOP_GFX_STATUS: screen_->onFrame(f); vbios_->onFrame(f); menu_->onFrame(f); break;
    case AOP_VBIOS_LIST: vbios_->onFrame(f); menu_->onFrame(f); break;
    case AOP_MENU_STATUS: menu_->onFrame(f); break;
    case AOP_HDD_STATUS:
    case AOP_HDD_READ:
    case AOP_HDD_WRITE:
        hddSrv_->onFrame(f);
        break;
    case AOP_SLOT_COM: com_->onFrame(f); break;
    case AOP_SLOT_STATUS:
        com_->onFrame(f);
        mouse_->onFrame(f);
        startUp_->onFrame(f);
        menu_->onFrame(f);
        hddSrv_->onFrame(f);
        disks_->onFrame(f);
        break;
    case AOP_DISK_READ:
    case AOP_DISK_WRITE:
        disks_->onFrame(f);
        break;
    case AOP_FLOPPY_SYNC: floppyDebug_->recorder()->onFrame(f); break;
    case AOP_STREAM_STATUS: capture_->onFrame(f); analyzer_->onFrame(f); faults_->onFrame(f); net_->box()->onFrame(f); break;
    case AOP_NET_STATUS: net_->box()->onFrame(f); break;
    case AOP_EDGE_STREAM:
    case AOP_CAPTURE_STATUS:
        analyzer_->onFrame(f);
        break;
    case AOP_LINK_STATS: { aop_link_stats_t l; if (take(f, l)) onLinkStats(src, l); break; }
    case AOP_TRIP_EVENT: {
        aop_trip_event_t t;
        if (!take(f, t)) break;
        const QString rail = t.rail < AOP_RAIL_COUNT ? RailBox::railName(t.rail) : tr("all rails");
        const QString cause = t.cause < int(std::size(kTripCause)) ? tr(kTripCause[t.cause]) : tr("cause %1").arg(t.cause);
        log("TRIP", t.cause == 10 && t.value == AOP_TEMP_NONE ? tr("A DS18B20 stopped answering, PC side switched off") : t.cause == 10 ? tr("%1: %2 °C, PC side switched off").arg(cause).arg(t.value / 10.0, 0, 'f', 1) : tr("%1 on %2 (value %3)").arg(cause, rail).arg(t.value));
        statusBar()->showMessage(t.cause == 10 && t.value == AOP_TEMP_NONE ? tr("TRIP: a DS18B20 stopped answering") : tr("TRIP: %1 on %2").arg(cause, rail));
        const int r = t.rail < AOP_RAIL_COUNT ? t.rail : -1;
        if (t.cause == 1 || t.cause == 3) railBox_->latchTrip(r, RailBox::OV);
        else if (t.cause == 2 || t.cause == 5) railBox_->latchTrip(r, RailBox::OC);
        else if (t.cause == 4) railBox_->latchTrip(r, RailBox::UV);
        if (alarmSound_->isChecked()) QApplication::beep();
        disarm();
        for (auto *b : railBtn_) b->setChecked(false);
        break;
    }
    case AOP_RESET_EDGE: {
        if (f.payload.size() >= 9) {
            uint64_t ts;
            std::memcpy(&ts, f.payload.constData(), 8);
            const bool asserted = f.payload[8] != 0;
            screen_->onReset(asserted);
            hddSrv_->onFrame(f);
            log("ISA", asserted ? tr("Slot RESET asserted") : tr("Slot RESET released"));
            if (asserted) startRun();   // R47: a reset ends the run (empty runs are not duplicated)
            if (!asserted) {
                releaseT_ = toSense(src, ts);
                lastPost_t_ = -1;
                startRun();
                auto *sep = cell(tr("── RESET released ──"));
                const int r = postTable_->rowCount();
                postTable_->insertRow(r);
                postTable_->setSpan(r, 0, 1, 4);
                sep->setTextAlignment(Qt::AlignCenter);
                sep->setForeground(QColor(0x8A, 0x90, 0x99));
                postTable_->setItem(r, 0, sep);
            }
        }
        break;
    }
    case AOP_SYNC_MARK: {
        aop_sync_t m;
        if (!take(f, m)) break;
        if (g_marks.size() > 64) g_marks.clear();
        g_marks[m.pulse_index] = m.ts_us;
        break;
    }
    case AOP_SYNC_EDGE: {
        aop_sync_t e;
        if (!take(f, e)) break;
        if (g_marks.contains(e.pulse_index))
            isaOffset_s_ = (double(e.ts_us) - double(g_marks.take(e.pulse_index))) / 1e6;
        break;
    }
    case AOP_ACK:
        if ((f.hdr.ver_flags & AOP_F_ERROR) && f.hdr.src == AOP_NODE_SENSE)
            statusBar()->showMessage(tr("Sense board refused the command (see Events)"));
        break;
    case AOP_ISA_READY: {
        aop_isa_ready_t r{};
        if (!take(f, r)) break;
        log("ISA", r.ready ? tr("ISA_READY: FPGA running (configured in %1 ms) - sense board may release reset").arg(r.config_ms)
                           : r.code ? tr("ISA NOT READY: FPGA configuration failed (code %1) - PC held in reset").arg(r.code)
                                    : tr("ISA low power: slot +5 V gone, FPGA cleared"));
        break;
    }
    case AOP_SEQUENCE_STATUS: {
        aop_sequence_status_t st{};
        if (!take(f, st)) break;
        static const char *why[] = {"", "rail not in regulation in time", "inrush current over the limit", "trip",
                                    "host link lost", "aborted by user / power off", "invalid step", "needs ARM",
                                    "no ISA_READY in time", "over-temperature", "backfeed", "busy (power sequence running)"};
        const QString reason = st.reason < 12 ? tr(why[st.reason]) : QString::number(st.reason);
        QString t;
        if (st.result == 0) t = tr("Sequence: step %1 running").arg(st.step + 1);
        else if (st.result == 1) t = tr("Sequence completed");
        else if (st.result == 2) t = tr("Sequence ABORTED at step %1: %2 (%3)").arg(st.step + 1).arg(reason).arg(st.value);
        else t = tr("Sequence REFUSED: %1 (step %2)").arg(reason).arg(st.value + 1);
        seqLbl_->setText(t);
        if (st.result >= 2) log("SEQ", t);
        break;
    }
    case AOP_SENSE_STATUS: {
        aop_sense_status_t st{};
        if (!take(f, st)) break;
        lastSenseMs_ = QDateTime::currentMSecsSinceEpoch();
        static const char *cause[] = {"", "ISA_READY", "no-card timeout", "manual"};
        QStringList parts;
        senseHwRev_ = st.hw_rev;
        parts << tr("Sense %1").arg(BoardTest::hwRevText(AOP_NODE_SENSE, st.hw_rev));
        if (!(st.parts & AOP_SPART_EXP)) parts << tr("NO EXPANDER");
        if (!(st.parts & AOP_SPART_FLASH)) parts << tr("no flash");
        setTemps(st.temp_c10[0], st.temp_c10[1]);
        if (prot_) prot_->setHwRev(st.hw_rev);
        {
            const double ts = double(st.ts_us) / 1e6;
            if (st.temp_c10[0] != AOP_TEMP_NONE) feedSignal(st.hw_rev == 1 ? tr("FET temperature [°C]") : tr("+5 V area temperature [°C]"), QColor(0xFF, 0x70, 0x40), ts, st.temp_c10[0] / 10.0);
            if (st.temp_c10[1] != AOP_TEMP_NONE) feedSignal(st.hw_rev == 1 ? tr("Shunt temperature [°C]") : tr("+12 V area temperature [°C]"), QColor(0xFF, 0xB0, 0x60), ts, st.temp_c10[1] / 10.0);
            feedSignal(tr("Card feed (RJ45 pin 4) [V]"), QColor(0x60, 0xD0, 0xD0), ts, st.card_feed_mv / 1000.0);
        }
        if (st.flags & AOP_SSF_VALID) {
            parts << senseWarnings(st);
            const bool bad = st.flags & AOP_SSF_PSU_BAD;
            if (bad && !lastPsuBad_) log("SENSE", tr("Supply unstable: it may need a minimum load, or it is faulty. The PC side switches on only when the voltages are steady."));
            lastPsuBad_ = bad;
            parts << (st.flags & AOP_SSF_5VSB_FLT ? tr("5VSB FAULT (Power OFF clears it)") : st.flags & AOP_SSF_5VSB_ON ? tr("5VSB on") : tr("5VSB off"));
        }
        parts << tr("card feed %1 V").arg(st.card_feed_mv / 1000.0, 0, 'f', 2);
        if (st.arm_switch >= 0) parts << (st.arm_switch ? tr("ARM switch ON") : tr("ARM switch off"));
        if (st.pg_release_cause) parts << tr("last PG hold %1 ms (%2)").arg(st.pg_hold_ms).arg(cause[st.pg_release_cause & 3]);
        if (senseLbl_) senseLbl_->setText(parts.join("  |  "));
        if (st.parts != lastSenseParts_) {
            lastSenseParts_ = st.parts;
            log("SENSE", tr("Parts: expander %1, flash %2 (ID %3), rev bits %4")
                             .arg(st.parts & AOP_SPART_EXP ? tr("OK") : tr("NOT FITTED"))
                             .arg(st.parts & AOP_SPART_FLASH ? tr("OK") : tr("NOT FITTED"))
                             .arg(st.flash_id, 6, 16, QChar('0')).arg(st.rev_bits, 3, 2, QChar('0')));
        }
        break;
    }
    case AOP_TEMP_SENSORS: onTempSensors(f); break;
    case AOP_LOG_TEXT: log(src == AOP_NODE_ISA ? "ISA" : "SENSE", QString::fromUtf8(f.payload.mid(1))); break;
    default: break;
    }
}

QStringList MainWindow::senseWarnings(const aop_sense_status_t &st)
{
    QStringList w;
    if (!(st.flags & AOP_SSF_VALID)) return w;
    if (st.flags & AOP_SSF_PSU_BAD) w << tr("SUPPLY UNSTABLE: IT MAY NEED A MINIMUM LOAD");
    if (st.flags & AOP_SSF_THR_BAD) w << tr("STORED TRIP POINTS LOST: DEFAULTS IN USE");
    if (!(st.parts & AOP_SPART_EXP2)) w << tr("NO EXPANDER 2");
    if (!(st.parts & AOP_SPART_INA)) w << tr("CURRENT SENSOR MISSING");
    if (st.flags & AOP_SSF_EOFF) w << tr("E-OFF OPEN");
    return w;
}

void MainWindow::startRun()
{
    if (!runs_.isEmpty() && runs_.last().isEmpty()) return;   // nothing seen since the last start
    runs_.append(QVector<QPair<int, double>>());
    runStarted_.append(QDateTime::currentDateTime());
    while (runs_.size() > kMaxRuns) { runs_.removeFirst(); runStarted_.removeFirst(); }
    refreshRuns();
}

void MainWindow::refreshRuns()
{
    if (!runTable_) return;
    int rows = 0;
    for (const auto &r : runs_) rows = std::max(rows, int(r.size()));
    runTable_->setColumnCount(int(runs_.size()));
    runTable_->setRowCount(rows);
    QStringList hdr;
    for (int c = 0; c < runs_.size(); c++) hdr << tr("Run %1\n%2").arg(c + 1).arg(runStarted_[c].toString("HH:mm:ss"));
    runTable_->setHorizontalHeaderLabels(hdr);
    QFont mf("Consolas");
    for (int c = 0; c < runs_.size(); c++)
        for (int r = 0; r < rows; r++) {
            if (r >= runs_[c].size()) { runTable_->setItem(r, c, cell("")); continue; }
            const auto &e = runs_[c][r];
            const QString txt = QString("%1  %2").arg(e.first, 2, 16, QChar('0')).toUpper()
                                    .arg(e.second < 0 ? QString("...") : QString::number(e.second, 'f', 0) + " ms");
            auto *it = cell(txt);
            it->setFont(mf);
            const QString d = decode_.value(e.first);
            if (!d.isEmpty()) it->setToolTip(d);
            if (c > 0 && (r >= runs_[c - 1].size() || runs_[c - 1][r].first != e.first)) it->setForeground(QColor(0xFF, 0xB0, 0x40));
            runTable_->setItem(r, c, it);
        }
    runTable_->resizeColumnsToContents();
    runTable_->scrollToBottom();
}

void MainWindow::onPostCode(const aop_post_code_t &pc, double t)
{
    const QString code = QString("%1").arg(pc.value, 2, 16, QChar('0')).toUpper();
    postPrev_->setText(tr("prev %1").arg(postBig_->text()));
    postBig_->setText(code);
    const QString desc = decode_.value(pc.value);
    postDesc_->setText(decodeName_.isEmpty() ? tr("no decode table loaded") : (desc.isEmpty() ? tr("(not in table)") : desc));
    const double dt = lastPost_t_ < 0 ? -1 : (t - lastPost_t_) * 1000.0;
    lastPost_t_ = t;
    const double sincePg = releaseT_ >= 0 ? t - releaseT_ : t;
    postSince_->setText(tr("%1 s after PG").arg(sincePg, 0, 'f', 3));
    const int r = postTable_->rowCount();
    postTable_->insertRow(r);
    auto *t0 = cell(QString::number(sincePg, 'f', 3));
    t0->setToolTip(tr("device time %1 s%2").arg(t, 0, 'f', 6).arg(pc.port != 0x80 ? tr(", port %1h").arg(pc.port, 0, 16) : QString()));
    postTable_->setItem(r, 0, t0);
    auto *d = cell(dt < 0 ? "-" : QString::number(dt, 'f', 1));
    if (dt > 2000) d->setForeground(QColor(0xFF, 0xB0, 0x40));   // long gap = where a board stalls
    postTable_->setItem(r, 1, d);
    auto *c = cell(code);
    QFont mf("Consolas");
    mf.setBold(true);
    c->setFont(mf);
    postTable_->setItem(r, 2, c);
    postTable_->setItem(r, 3, cell(desc));
    postTable_->scrollToBottom();
    if (runs_.isEmpty()) startRun();
    auto &run = runs_.last();
    if (!run.isEmpty() && dt >= 0) run.last().second = dt;
    run.append({pc.value, -1});
    refreshRuns();
    if (run.size() >= 6 && (run.size() <= 12 || run.size() % 8 == 0)) guessBios();
    db_.addEvent(runId_, t, "POST", code);
    if (releaseT_ >= 0 && timingTable_->item(AOP_RAIL_COUNT + 2, 0) && timingTable_->item(AOP_RAIL_COUNT + 2, 0)->text().isEmpty()) {
        timingTable_->setItem(AOP_RAIL_COUNT + 2, 0, cell(QString::number(sincePg * 1000.0, 'f', 1)));
        timingTable_->setItem(AOP_RAIL_COUNT + 2, 3, cell(tr("ms after PG release")));
    }
}

void MainWindow::onRailSamples(const aop_rail_samples_t &s)
{
    railBox_->addSample(s);
    const double t = double(s.ts_us) / 1e6;
    for (int r = 0; r < AOP_RAIL_COUNT; r++) {
        chartV_[r]->addPoint(0, t, s.mv[r] / 1000.0);
        chartV_[r]->addPoint(1, t, s.mv_psu[r] / 1000.0);
        chartI_->addPoint(traceI_[r], t, std::abs(s.ma[r] / 1000.0));
        const QString n = RailBox::railName(r);
        feedSignal(n + tr(" PC side [V]"), RailBox::railColor(r), t, s.mv[r] / 1000.0);
        feedSignal(n + tr(" PSU side [V]"), RailBox::railColor(r).darker(160), t, s.mv_psu[r] / 1000.0);
        feedSignal(n + tr(" current [A]"), RailBox::railColor(r).lighter(140), t, s.ma[r] / 1000.0);
    }
}

void MainWindow::onSlotRails(const aop_slot_rails_t &s)
{
    if (snoop_) snoop_->slotPower(s.flags & AOP_SRF_SLOT_ON);   // RTC battery test across a switch-off
    lastSlotMs_ = QDateTime::currentMSecsSinceEpoch();
    if (!isaOnly_ && lastSlotMs_ - lastSenseMs_ > 3000) updateSenseMode();
    const double t = double(s.ts_us) / 1e6;
    if (isaOnly_) {
        railBox_->addSlotSample(s);
        const int src[AOP_RAIL_COUNT] = {AOP_SR_P12, AOP_SR_P5, -1, AOP_SR_N12, AOP_SR_N5, -1};
        for (int r = 0; r < AOP_RAIL_COUNT; r++) {
            if (src[r] < 0) continue;
            chartV_[r]->addPoint(0, t, s.mv[src[r]] / 1000.0);
            feedSignal(RailBox::railName(r) + tr(" ISA slot [V]"), RailBox::railColor(r), t, s.mv[src[r]] / 1000.0);
        }
    }
    feedSignal(tr("ISA card 5 V [V]"), QColor(0x60, 0xD0, 0xD0), t, s.mv[AOP_SR_CARD_5V] / 1000.0);
    feedSignal(tr("ISA card 3.3 V [V]"), QColor(0xFF, 0xB0, 0x60), t, s.mv[AOP_SR_CARD_3V3] / 1000.0);
    feedSignal(tr("ISA card rear USB VBUS [V]"), QColor(0xA0, 0xA0, 0xFF), t, s.mv[AOP_SR_VBUS] / 1000.0);
}

void MainWindow::updateSenseMode()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool sense = lastSenseMs_ && now - lastSenseMs_ < 3000;
    const bool slot = lastSlotMs_ && now - lastSlotMs_ < 3000;
    const bool isa = slot && !sense;
    if (isa == isaOnly_) return;
    isaOnly_ = isa;
    railBox_->setIsaSource(isa);
    for (QAction *a : quickSense_) a->setVisible(!isa);
    quickIsa_->setVisible(isa);
    screen_->setEscFree(isa);                         // without a sense board there is no E-STOP that Esc could give
    for (QWidget *w : senseOnly_) {
        w->setEnabled(!isa);
        w->setToolTip(isa ? tr("Needs the sense board (none answering)") : QString());
    }
    if (isa && senseLbl_) senseLbl_->setText(tr("No sense board - rails read by the ISA card on the slot"));
    log("APP", isa ? tr("No sense board: rails from the ISA card (+12, +5, -12, -5 V on the slot; no currents)")
                   : tr("Sense board answering: rails from the sense board"));
}

// ---------------------------------------------------------------- R48 custom plot
void MainWindow::feedSignal(const QString &name, const QColor &color, double t, double v)
{
    auto it = sig_.find(name);
    if (it == sig_.end()) {
        it = sig_.insert(name, {color, {}});
        sigOrder_ << name;
        if (sigSel_.contains(name)) { rebuildCustom(); it = sig_.find(name); }   // pick up its colour
    }
    auto &pts = it->pts;
    pts.push_back({t, v});
    while (!pts.isEmpty() && pts.front().x() < t - 11.0) pts.pop_front();
    const int tr_ = sigTrace_.value(name, -1);
    if (tr_ >= 0) customChart_->addPoint(tr_, t, v);
}

void MainWindow::fillCustomMenu()
{
    QMenu *m = customPick_->menu();
    m->clear();
    if (sigOrder_.isEmpty()) { m->addAction(tr("(no inputs yet - connect first)"))->setEnabled(false); return; }
    for (const QString &n : sigOrder_) {
        QAction *a = m->addAction(n);
        a->setCheckable(true);
        a->setChecked(sigSel_.contains(n));
        connect(a, &QAction::toggled, this, [this, n](bool on) {
            if (on && !sigSel_.contains(n)) sigSel_ << n;
            if (!on) sigSel_.removeAll(n);
            QSettings().setValue("graph/custom", sigSel_);
            rebuildCustom();
        });
    }
    m->addSeparator();
    m->addAction(tr("Clear selection"), this, [this] {
        sigSel_.clear();
        QSettings().setValue("graph/custom", sigSel_);
        rebuildCustom();
    });
}

void MainWindow::rebuildCustom()
{
    customChart_->resetTraces();
    sigTrace_.clear();
    for (const QString &n : sigSel_) {
        const auto it = sig_.constFind(n);
        const QColor c = it != sig_.cend() ? it->color : QColor(0xB0, 0xB0, 0xB0);
        const int idx = customChart_->addTrace(n, c);
        sigTrace_[n] = idx;
        if (it != sig_.cend()) for (const QPointF &p : it->pts) customChart_->addPoint(idx, p.x(), p.y());
    }
    customChart_->setVisible(!sigSel_.isEmpty());
    customPick_->setText(sigSel_.isEmpty() ? tr("Custom plot: choose inputs...")
                                           : tr("Custom plot: %1 input(s) - change...").arg(sigSel_.size()));
}

void MainWindow::onVitals(const aop_bus_vitals_t &v)
{
    const double k = v.window_us ? 1e6 / v.window_us : 0;
    auto mhz = [](uint32_t hz) { return hz ? QString("%1 MHz").arg(hz / 1e6, 0, 'f', 3) : QString("none"); };
    auto rate = [k](uint32_t n) { return QString::number(qRound64(n * k)); };
    vit_[0]->setText(mhz(v.clk_hz));
    vit_[1]->setText(mhz(v.osc_hz));
    vit_[2]->setText(rate(v.io_rd));
    vit_[3]->setText(rate(v.io_wr));
    vit_[4]->setText(rate(v.mem_rd));
    vit_[5]->setText(rate(v.mem_wr));
    vit_[6]->setText(rate(v.refresh) + (v.refresh == 0 && !(v.state & 1) ? tr("  <- no DRAM refresh!") : QString()));
    vit_[7]->setText(rate(v.dma_cycles));
    vit_[8]->setText(rate(v.iochrdy_waits));
    vit_[9]->setText(v.state & 1 ? tr("ASSERTED (in reset)") : tr("released"));
    vit_[10]->setText(v.state & 8 ? tr("nah yeah") : tr("YEAH NAH"));
    vit_[11]->setText(v.state & 16 ? tr("nah yeah") : tr("YEAH NAH"));
    const char *off = "background:#23262B;color:#4A4F57;border-radius:3px;padding:3px";
    for (int i = 0; i < 16; i++)
        irqLed_[i]->setStyleSheet(v.irq_seen & (1u << i) ? "background:#2E7D32;color:white;border-radius:3px;padding:3px" : off);
    for (int i = 0; i < 8; i++)
        drqLed_[i]->setStyleSheet(v.drq_seen & (1u << i) ? "background:#1565C0;color:white;border-radius:3px;padding:3px" : off);
}

void MainWindow::onPowerState(const aop_power_state_t &s)
{
    const QString name = s.state < int(std::size(kStateName)) ? tr(kStateName[s.state]) : QString::number(s.state);
    const bool changed = s.state != powerState_;
    powerState_ = s.state;
    powerFlags_ = s.flags;
    railBox_->setPower(s.state, s.flags);
    stateLbl_->setText(name);
    static const char *const plain[] = {QT_TR_NOOP("PC is off"), QT_TR_NOOP("Starting"), QT_TR_NOOP("Starting"), QT_TR_NOOP("PC held in reset"), QT_TR_NOOP("PC is running"), QT_TR_NOOP("Switched off by a fault"), QT_TR_NOOP("Waiting to restart"), QT_TR_NOOP("Single rails on"), QT_TR_NOOP("Sequence running"), QT_TR_NOOP("Supply test")};
    pcState_->setText(s.state < int(std::size(plain)) ? tr(plain[s.state]) : name);
    stateLbl_->setProperty("level", s.state == AOP_PS_TRIPPED ? "bad" : s.state == AOP_PS_RUNNING ? "good"
                                    : s.state == AOP_PS_IDLE ? "idle" : "busy");
    stateLbl_->style()->unpolish(stateLbl_);
    stateLbl_->style()->polish(stateLbl_);
    QStringList fl;
    fl << (s.flags & AOP_PSF_ATX ? tr("ATX supply") : tr("AT supply"));
    if (s.flags & AOP_PSF_PSU_PG) fl << tr("PSU PG");
    fl << (s.flags & AOP_PSF_PG_RELEASED ? tr("PG released") : tr("PG held"));
    if (s.flags & AOP_PSF_CARD_FEED) fl << tr("card fed");
    if (s.flags & AOP_PSF_ISA_READY) fl << tr("FPGA running");
    flagsLbl_->setText(fl.join("  ·  "));
    const uint16_t fetBits[4] = {AOP_PSF_FET_P12, AOP_PSF_FET_P5, AOP_PSF_FET_P33, AOP_PSF_FET_N12};
    for (int i = 0; i < 4; i++) {
        railBtn_[i]->setProperty("live", bool(s.flags & fetBits[i]));
        railBtn_[i]->style()->unpolish(railBtn_[i]);
        railBtn_[i]->style()->polish(railBtn_[i]);
    }
    if (changed) log("STATE", name);
    if (s.state == AOP_PS_TRIPPED && changed && runId_ >= 0) db_.finishRun(runId_, tr("tripped"));
}

void MainWindow::onTiming(const aop_powerup_timing_t &tm)
{
    QStringList fails;
    auto result = [](bool ok, const QString &text) {
        auto *res = cell(text);
        res->setBackground(ok ? QColor(0x1E, 0x56, 0x31) : QColor(0x8B, 0x1A, 0x1A));
        res->setForeground(Qt::white);
        return res;
    };
    for (int r = 0; r < AOP_RAIL_COUNT; r++) {
        if (tm.t10[r] < 0 || tm.t90[r] < 0) {
            for (int c = 0; c < 5; c++) timingTable_->setItem(r, c, cell(r == AOP_RAIL_5VSB ? tr("always on") : "-"));
            continue;
        }
        const double t10 = tm.t10[r] / 1000.0, t90 = tm.t90[r] / 1000.0, rise = t90 - t10;
        const bool mono = tm.monotonic_mask & (1 << r);
        const bool ok = rise >= 0.1 && rise <= 20.0 && mono;
        timingTable_->setItem(r, 0, cell(QString::number(t10, 'f', 2)));
        timingTable_->setItem(r, 1, cell(QString::number(t90, 'f', 2)));
        timingTable_->setItem(r, 2, cell(QString::number(rise, 'f', 2)));
        timingTable_->setItem(r, 3, cell(tr("0.1-20 ms, monotonic")));
        timingTable_->setItem(r, 4, result(ok, ok ? tr("PASS") : (mono ? tr("FAIL rise time") : tr("FAIL not monotonic"))));
        if (!ok) fails << RailBox::railName(r);
    }
    double last90 = 0;
    for (int r = 0; r < AOP_RAIL_COUNT - 1; r++) last90 = std::max(last90, tm.t90[r] / 1000.0);
    const double pg = tm.psu_pg / 1000.0, pgDelay = pg - last90;
    const bool pgOk = pgDelay >= 100 && pgDelay <= 500;
    timingTable_->setItem(AOP_RAIL_COUNT, 0, cell(QString::number(pg, 'f', 1)));
    timingTable_->setItem(AOP_RAIL_COUNT, 2, cell(tr("%1 after rails").arg(pgDelay, 0, 'f', 1)));
    timingTable_->setItem(AOP_RAIL_COUNT, 3, cell(tr("100-500 ms")));
    timingTable_->setItem(AOP_RAIL_COUNT, 4, result(pgOk, pgOk ? tr("PASS") : tr("FAIL")));
    if (!pgOk) fails << "PWR_OK";
    timingTable_->setItem(AOP_RAIL_COUNT + 1, 0, cell(QString::number(tm.pg_release / 1000.0, 'f', 1)));
    timingTable_->setItem(AOP_RAIL_COUNT + 1, 3, cell(tr(">= 100 ms after rails stable + FPGA ready")));
    const QString summary = fails.isEmpty() ? tr("power-up timing PASS") : tr("timing FAIL: %1").arg(fails.join(", "));
    log("TIMING", summary);
    db_.finishRun(runId_, summary);
}

static int linkRow(QTableWidget *t, QHash<QString, int> &rows, const QString &key)
{
    int row = rows.value(key, -1);
    if (row < 0) {
        row = t->rowCount();
        t->insertRow(row);
        for (int c = 0; c < t->columnCount(); c++) t->setItem(row, c, cell("-"));
        rows[key] = row;
    }
    return row;
}

void MainWindow::onDeviceInfo(const aop_device_info_t &d)
{
    const bool isa = d.node == AOP_NODE_ISA, radio = d.node == AOP_NODE_RADIO;
    const QString uid = hexUid(d.uid, isa ? 8 : radio ? 6 : 12);
    const QString partner = hexUid(d.partner_uid, isa ? 12 : 8);
    const int row = linkRow(linkTable_, devRow_, QString::number(d.node));
    QStringList caps;
    if (d.caps & AOP_CAP_PSRAM) caps << "PSRAM";
    if (d.caps & AOP_CAP_X16) caps << "16-bit ext";
    if (d.caps & AOP_CAP_RADIO) caps << "radio";
    if (d.capture_bytes) caps << tr("buffer %1 KB").arg(d.capture_bytes / 1024);
    char build[17] = {};
    std::memcpy(build, d.fw_build, 16);
    linkTable_->setItem(row, 0, cell(isa ? tr("ISA card (RP2350B)") : radio ? tr("Radio (ESP32-C3)") : tr("Sense board (G474)")));
    linkTable_->setItem(row, 1, cell(nodePort_.value(d.node, "-")));
    linkTable_->setItem(row, 3, cell(uid));
    linkTable_->setItem(row, 4, cell(QString("%1.%2.%3 %4  (hw %5)").arg(d.fw_major).arg(d.fw_minor).arg(d.fw_patch)
                                         .arg(build, BoardTest::hwRevText(d.node, d.hw_rev))));
    linkTable_->setItem(row, 5, cell(partner.count('0') == partner.size() ? tr("none") : tr("paired %1").arg(partner)));
    linkTable_->setItem(row, 11, cell(caps.join(", ")));
    if (isa) { isaHwRev_ = d.hw_rev; leadMoved_ = false; snoop_->trig()->setCard(d.hw_rev); }
    if (isa) analyzer_->setDeviceInfo(1, d.capture_bytes, d.caps & AOP_CAP_PSRAM, d.caps & AOP_CAP_X16);
    log("DEV", tr("%1 %2 %3 connected").arg(linkTable_->item(row, 0)->text(), BoardTest::hwRevText(d.node, d.hw_rev), uid));
}

void MainWindow::onLinkStats(uint8_t node, const aop_link_stats_t &ls)
{
    const bool isa = node == AOP_NODE_ISA;
    const int row = linkRow(linkTable_, devRow_, QString::number(node));
    const char *usb[] = {"none", "Full Speed", "High Speed"};
    const QString port = nodePort_.value(node, "-");
    linkTable_->setItem(row, 1, cell(port));
    linkTable_->setItem(row, 2, cell(ls.usb_speed < 3 ? usb[ls.usb_speed] : "?"));
    linkTable_->setItem(row, 6, cell(QString("%1 Mbaud").arg(ls.cat6_baud / 1e6, 0, 'f', 2)));
    linkTable_->setItem(row, 7, cell(ls.cat6_up ? tr("up") : tr("DOWN")));
    linkTable_->setItem(row, 8, cell(QString("%1 / %2 / %3").arg(ls.cat6_frames_ok).arg(ls.cat6_bad_crc).arg(ls.cat6_dropped)));
    linkTable_->setItem(row, 9, cell(QString::number(ls.cat6_rtt_us / 1000.0, 'f', 2)));
    if (isa) linkTable_->setItem(row, 10, cell(tr("%1 µs, drift %2 ppm").arg(ls.sync_offset_us).arg(ls.sync_drift_ppb / 1000.0, 0, 'f', 2)));

    const QString speed = ls.usb_speed == 2 ? "HS" : ls.usb_speed == 1 ? "FS" : "via Cat6";
    setChip(isa ? chipIsa_ : chipSense_,
            tr("%1 %2 %3").arg(isa ? tr("ISA") : tr("SENSE"), port, speed), "ok");
    const bool bad = !ls.cat6_up || ls.cat6_bad_crc || ls.cat6_dropped;
    setChip(chipCat6_, tr("Cat6 %1M %2").arg(ls.cat6_baud / 1e6, 0, 'f', 1).arg(ls.cat6_up ? tr("up") : tr("DOWN")),
            ls.cat6_up ? (bad ? "warn" : "ok") : "bad");
    if (isa) setChip(chipSync_, tr("Sync %1 µs").arg(ls.sync_offset_us), "ok");
}

// ================================================================ decode tables / machines
void MainWindow::showPostLibrary()
{
    if (!postLib_) {
        postLib_ = new PostLibraryDialog(this);
        connect(postLib_, &PostLibraryDialog::useForDecoding, this, [this](const PostRef &r) { useLibrary(r, true); });
    }
    postLib_->show();
    postLib_->raise();
    postLib_->activateWindow();
}

void MainWindow::useLibrary(const PostRef &r, bool remember)
{
    decode_.clear();
    for (auto it = r.codes.cbegin(); it != r.codes.cend(); ++it) decode_[it.key()] = it.value().first;
    if (!r.beepCodes.isEmpty()) {
        beepDecode_.clear();
        for (auto it = r.beepCodes.cbegin(); it != r.beepCodes.cend(); ++it) beepDecode_[it.key()] = it.value().first;
    }
    decodeName_ = r.title();
    postLibBase_ = r.key();
    postDesc_->setText(tr("table: %1").arg(decodeName_));
    if (remember) {
        tablePicked_ = true;
        QSettings st;
        st.setValue("postlib/last", r.key());
        learnFingerprint(r.key());
        const int m = machine_->currentData().toInt();
        if (m > 0) st.setValue(QString("postlib/machine/%1").arg(m), r.key());   // the machine record keeps its table
    }
    log("APP", tr("POST code library: %1 (%2 codes, %3 beep patterns)").arg(decodeName_).arg(decode_.size()).arg(r.beepCodes.size()));
}

// ---------------------------------------------------------------- R7 method 1: POST-sequence fingerprint
static QVector<int> lastRunCodes(const QVector<QVector<QPair<int, double>>> &runs)
{
    if (runs.isEmpty() || runs.last().size() < 6) return {};   // never an older run: that may be another PC
    QVector<int> c;
    for (const auto &e : runs.last()) { c << e.first; if (c.size() >= 40) break; }
    return c;
}

// Table identity without the folder: every app version has its own copy of the bundled guide.
static QString tableName(const QString &key)
{
    return QFileInfo(key.section('|', 0, 0)).fileName().toLower() + "|" + key.section('|', 1);
}

static bool nameMatchesVendor(const QString &name, const QString &vendor)
{
    const QString n = name.toLower();
    if (vendor == "American Megatrends") return n.contains(QRegularExpression("\\bami\\b")) || n.contains("american megatrends");
    return !vendor.isEmpty() && n.contains(vendor.toLower());
}

static double lcsRatio(const QVector<int> &a, const QVector<int> &b)
{
    if (a.isEmpty() || b.isEmpty()) return 0;
    QVector<int> prev(b.size() + 1, 0), cur(b.size() + 1, 0);
    for (int i = 1; i <= a.size(); i++) {
        for (int j = 1; j <= b.size(); j++)
            cur[j] = a[i - 1] == b[j - 1] ? prev[j - 1] + 1 : std::max(prev[j], cur[j - 1]);
        std::swap(prev, cur);
    }
    return double(prev[b.size()]) / std::min(a.size(), b.size());
}

void MainWindow::learnFingerprint(const QString &key)
{
    const QVector<int> codes = lastRunCodes(runs_);
    if (codes.size() < 6) return;
    QStringList hex;
    for (int c : codes) hex << QString("%1").arg(c, 2, 16, QChar('0'));
    QSettings st;
    QStringList list = st.value("fingerprints/list").toStringList();
    const QString now = hex.join(' ');   // drop older entries for the same sequence: the newest label counts
    list.erase(std::remove_if(list.begin(), list.end(), [&](const QString &e) {
        const QString old = e.section('\t', 1);
        return !old.isEmpty() && (now.startsWith(old) || old.startsWith(now));
    }), list.end());
    list.prepend(key + "\t" + hex.join(' '));
    while (list.size() > 60) list.removeLast();
    st.setValue("fingerprints/list", list);
    log("APP", tr("BIOS fingerprint learned for %1 (%2 codes)").arg(decodeName_).arg(codes.size()));
}

bool MainWindow::tableMatchesRomVendor() const
{
    return nameMatchesVendor(decodeName_, romVendor_);
}

bool MainWindow::loadVendorTable(const QString &vendor)
{
    for (const PostRef &r : PostLibrary::scan(PostLibrary::folder()))
        if (!r.codes.isEmpty() && nameMatchesVendor(r.section, vendor)) { useLibrary(r, false); return true; }
    return false;
}

void MainWindow::setGuessText(const QString &t)
{
    if (romVendor_.isEmpty()) { biosGuess_->setText(t); return; }
    const QString rom = tr("BIOS: %1 %2 (ROM)%3").arg(romVendor_, romDate_)
                            .arg(tableMatchesRomVendor() ? QString() : decodeName_.isEmpty() ? tr(" - no code table loaded") : tr(" - wrong table loaded"));
    biosGuess_->setText(t.trimmed().isEmpty() ? rom : rom + "<br>" + t);
}

void MainWindow::guessBios()
{
    if (qobject_cast<SimLink *>(link_)) {   // the same comparison as for a real BIOS, against the simulated one's own sequence
        QVector<int> ref;
        for (uint8_t c : Simulator::postCodes()) ref << c;
        const QVector<int> run = lastRunCodes(runs_);
        ref.resize(std::min(ref.size(), run.size()));      // so far
        const int pc = run.size() < 6 ? 0 : int(lcsRatio(run, ref) * 100);
        biosGuess_->setText(pc >= 75 ? tr("<b style='color:#7BD88F'>BIOS detected: SIMULATED BIOS v1.00</b><br>from the order of its POST codes, %1 % match").arg(pc)
                                     : tr("BIOS: detecting from the POST codes..."));
        return;
    }
    // The ROM text confirms the maker: store the POST fingerprint for the loaded table once, no manual pick needed.
    if (!romLearned_ && tableMatchesRomVendor() && lastRunCodes(runs_).size() >= 16) { learnFingerprint(postLibBase_); romLearned_ = true; }
    if (!romVendor_.isEmpty() && lastRunCodes(runs_).size() < 6) {
        setGuessText(QString());
        return;
    }
    const QVector<int> cur = lastRunCodes(runs_);
    if (cur.size() < 6) return;
    QString best;
    double bestR = 0;
    int bestN = 0;
    for (const QString &e : QSettings().value("fingerprints/list").toStringList()) {
        const QString key = e.section('\t', 0, 0);
        if (!romVendor_.isEmpty() && !nameMatchesVendor(tableName(key), romVendor_)) continue;   // the ROM text says otherwise
        QVector<int> ref;
        for (const QString &h : e.section('\t', 1).split(' ', Qt::SkipEmptyParts)) ref << h.toInt(nullptr, 16);
        const double r = lcsRatio(cur, ref);
        if (r > bestR) { bestR = r; best = key; bestN = int(ref.size()); }
    }
    if (best.isEmpty() || bestR < 0.75) {
        setGuessText(QSettings().value("fingerprints/list").toStringList().isEmpty()
                                ? tr("BIOS type: not learned yet - pick the right table once (Code library)")
                                : tr("BIOS type: no match yet"));
        return;
    }
    const QString name = best.section('|', 0, 0).section('/', -1) + (best.section('|', 1).isEmpty() ? QString() : ": " + best.section('|', 1));
    if (tableName(best) == tableName(postLibBase_)) { setGuessText(tr("Table matches (%1 %)").arg(int(bestR * 100))); return; }
    // Load it without asking only on a long, close match and when nobody picked a table for this PC (Claude, TO CHECK)
    if (!tablePicked_ && bestR >= 0.9 && bestN >= 12 && cur.size() >= 12 && loadLibraryBase(best)) {
        QSettings().setValue("postlib/last", postLibBase_);
        log("APP", tr("BIOS recognised from the POST sequence (%1 %): %2 - table loaded").arg(int(bestR * 100)).arg(name));
        setGuessText(tr("BIOS type: recognised (%1 %)").arg(int(bestR * 100)));
        return;
    }
    setGuessText(tr("Looks like <a href=\"%1\" style=\"color:#6AB0FF\">%2</a> (%3 %) - click to load")
                            .arg(best.toHtmlEscaped(), name.toHtmlEscaped()).arg(int(bestR * 100)));
}

bool MainWindow::loadLibraryBase(const QString &key)
{
    if (key.isEmpty()) return false;
    const QString base = key.section('|', 0, 0);
    for (PostRef &r : PostLibrary::scan(QFileInfo(base).absolutePath()))
        if (r.key() == key) { useLibrary(r, false); return true; }
    for (const PostRef &r : PostLibrary::scan(PostLibrary::folder()))   // saved by another app version: same table here
        if (tableName(r.key()) == tableName(key)) { useLibrary(r, false); return true; }
    return false;
}

void MainWindow::loadDecodeTable()
{
    const QString fn = QFileDialog::getOpenFileName(this, tr("POST decode table"), QString(), "CSV (*.csv *.txt)");
    if (fn.isEmpty()) return;
    QFile f(fn);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return;
    decode_.clear();
    QTextStream ts(&f);
    while (!ts.atEnd()) {
        const QString line = ts.readLine().trimmed();
        if (line.isEmpty() || line.startsWith('#')) continue;
        const int comma = line.indexOf(',');
        if (comma < 0) continue;
        bool ok = false;
        const int code = line.left(comma).trimmed().remove("0x").remove('h').toInt(&ok, 16);
        if (ok) decode_[code] = line.mid(comma + 1).trimmed();
    }
    decodeName_ = QFileInfo(fn).fileName();
    log("APP", tr("Loaded %1 POST descriptions from %2").arg(decode_.size()).arg(decodeName_));
}


// ---------------------------------------------------------------- 0.42.0: event filters, port watch, diagnostic bundle
void MainWindow::applyEventFilter()
{
    QStringList shown;
    for (const QString &line : std::as_const(eventLines_)) {
        const QString type = line.section("  ", 1, 1);
        auto *t = eventFilter_.value(eventFilter_.contains(type) ? type : QStringLiteral("OTHER"));
        if (!t || t->isChecked()) shown << line;
    }
    events_->setPlainText(shown.join('\n'));
    events_->moveCursor(QTextCursor::End);
}

void MainWindow::watchPorts()
{
    if (link_) return;                                // connected: the list is locked anyway
    QStringList now, before;
    for (const auto &p : QSerialPortInfo::availablePorts()) now << p.portName();
    for (int i = 1; i < source_->count(); i++) before << source_->itemData(i).toString();
    now.sort();
    before.sort();
    if (now != before) refreshSources();

    QString card;
    for (const auto &p : QSerialPortInfo::availablePorts()) {
        if (p.vendorIdentifier() != AOP_USB_VID || (p.productIdentifier() != AOP_USB_PID_ISA && p.productIdentifier() != AOP_USB_PID_APP)) continue;
        if (card.isEmpty() || p.portName() == cardPort_) card = p.portName();
    }
    const bool cameBack = !card.isEmpty() && !cardSeen_;
    cardSeen_ = !card.isEmpty();
    if (!cameBack || !QSettings().value("link/autoReconnect", false).toBool()) return;
    if (!cardPort_.isEmpty() && card != cardPort_) return;   // another card: leave the choice to the user
    const int i = source_->findData(card);
    if (i < 0) return;
    source_->setCurrentIndex(i);
    log("LINK", tr("The card is plugged in again on %1: connecting").arg(card));
    connectSource();
}

QString MainWindow::postLogCsv() const
{
    const auto csvEscape = [](QString s) {
        if (s.contains(',') || s.contains('"') || s.contains('\n') || s.contains('\r')) {
            s.replace('"', "\"\"");
            return '"' + s + '"';
        }
        return s;
    };
    QString out = "t_after_pg_s,delta_ms,code,meaning\n";
    for (int r = 0; r < postTable_->rowCount(); r++) {
        QStringList cols;
        for (int c = 0; c < 4; c++) cols << csvEscape(postTable_->item(r, c) ? postTable_->item(r, c)->text() : QString());
        out += cols.join(',') + "\n";
    }
    return out;
}

QString MainWindow::timingSummary() const
{
    QStringList out;
    QStringList head{tr("Step")};
    for (int c = 0; c < timingTable_->columnCount(); c++)
        head << (timingTable_->horizontalHeaderItem(c) ? timingTable_->horizontalHeaderItem(c)->text() : QString());
    out << head.join('\t');
    for (int r = 0; r < timingTable_->rowCount(); r++) {
        QStringList cols{timingTable_->verticalHeaderItem(r) ? timingTable_->verticalHeaderItem(r)->text() : QString()};
        for (int c = 0; c < timingTable_->columnCount(); c++) cols << (timingTable_->item(r, c) ? timingTable_->item(r, c)->text() : QString());
        out << cols.join('\t');
    }
    return out.join('\n') + '\n';
}

namespace {
// A ZIP file with the entries stored as they are (no compression): enough for a few small text files, no extra library.
quint32 crc32Of(const QByteArray &d)
{
    static quint32 table[256];
    static bool ready = false;
    if (!ready) {
        for (quint32 n = 0; n < 256; n++) {
            quint32 c = n;
            for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[n] = c;
        }
        ready = true;
    }
    quint32 c = 0xFFFFFFFFu;
    for (char b : d) c = table[(c ^ quint8(b)) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

bool writeStoredZip(const QString &path, const QList<QPair<QString, QByteArray>> &files, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) { *error = f.errorString(); return false; }
    const QDateTime now = QDateTime::currentDateTime();
    const quint16 dosTime = quint16((now.time().hour() << 11) | (now.time().minute() << 5) | (now.time().second() / 2));
    const quint16 dosDate = quint16(((now.date().year() - 1980) << 9) | (now.date().month() << 5) | now.date().day());
    const auto u16 = [&f](quint16 v) { char b[2] = {char(v & 0xFF), char(v >> 8)}; f.write(b, 2); };
    const auto u32 = [&f](quint32 v) { char b[4] = {char(v & 0xFF), char((v >> 8) & 0xFF), char((v >> 16) & 0xFF), char(v >> 24)}; f.write(b, 4); };
    struct Entry { QByteArray name; quint32 crc, size, offset; };
    QList<Entry> entries;
    for (const auto &file : files) {
        const QByteArray name = file.first.toUtf8();
        const quint32 crc = crc32Of(file.second), size = quint32(file.second.size());
        entries << Entry{name, crc, size, quint32(f.pos())};
        u32(0x04034b50); u16(20); u16(0x0800); u16(0); u16(dosTime); u16(dosDate);
        u32(crc); u32(size); u32(size); u16(quint16(name.size())); u16(0);
        f.write(name);
        f.write(file.second);
    }
    const quint32 cdStart = quint32(f.pos());
    for (const Entry &e : std::as_const(entries)) {
        u32(0x02014b50); u16(20); u16(20); u16(0x0800); u16(0); u16(dosTime); u16(dosDate);
        u32(e.crc); u32(e.size); u32(e.size); u16(quint16(e.name.size())); u16(0); u16(0); u16(0); u16(0); u32(0); u32(e.offset);
        f.write(e.name);
    }
    const quint32 cdSize = quint32(f.pos()) - cdStart;
    u32(0x06054b50); u16(0); u16(0); u16(quint16(entries.size())); u16(quint16(entries.size())); u32(cdSize); u32(cdStart); u16(0);
    if (f.error() != QFileDevice::NoError) { *error = f.errorString(); return false; }
    return true;
}
}

void MainWindow::saveDiagnosticBundle()
{
    const QString stamp = QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss");
    const QString fn = QFileDialog::getSaveFileName(this, tr("Save diagnostic bundle"), "busranger_diagnostics_" + stamp + ".zip", "ZIP (*.zip)");
    if (fn.isEmpty()) return;
    QString summary;
    QTextStream s(&summary);
    s << "BUSRANGER " << ATXOVP_APP_VERSION << "\n";
    s << tr("Saved") << ": " << QDateTime::currentDateTime().toString(Qt::ISODate) << "\n";
    s << tr("Connection") << ": " << (link_ ? link_->name() : tr("not connected")) << "\n";
    s << tr("PC state") << ": " << (pcState_ ? pcState_->text() : QString()) << "\n";
    s << tr("Power") << ": " << (stateLbl_ ? stateLbl_->text() : QString()) << "\n";
    if (postBig_) s << tr("Last POST code") << ": " << postBig_->text() << " - " << (postDesc_ ? postDesc_->text() : QString()) << "\n";
    s << "\n" << tr("Voltages") << "\n" << (railBox_ ? railBox_->summary() : QString());
    s << "\n" << tr("Power-up timing") << "\n" << timingSummary();
    const QList<QPair<QString, QByteArray>> files{
        {"post_log.csv", postLogCsv().toUtf8()},
        {"events.txt", (eventLines_.join('\n') + '\n').toUtf8()},
        {"summary.txt", summary.toUtf8()},
    };
    QString error;
    if (!writeStoredZip(fn, files, &error)) {
        QMessageBox::warning(this, tr("Save diagnostic bundle"), tr("Could not write %1: %2").arg(fn, error));
        return;
    }
    log("APP", tr("Diagnostic bundle saved: %1").arg(QDir::toNativeSeparators(fn)));
    statusBar()->showMessage(tr("Saved diagnostic bundle %1 (POST log, events, voltages and timing)").arg(QFileInfo(fn).fileName()), 6000);
}

void MainWindow::exportPostLog()
{
    if (postTable_->rowCount() == 0) {
        statusBar()->showMessage(tr("No POST codes to export yet"), 4000);
        return;
    }
    const QString fn = QFileDialog::getSaveFileName(this, tr("Export POST log"), "post_log.csv", "CSV (*.csv)");
    if (fn.isEmpty()) return;
    QFile f(fn);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, tr("Export POST log"), tr("Could not write %1: %2").arg(fn, f.errorString()));
        return;
    }
    f.write(postLogCsv().toUtf8());
    statusBar()->showMessage(tr("Exported %1 POST codes to %2").arg(postTable_->rowCount()).arg(QFileInfo(fn).fileName()), 5000);
}

void MainWindow::reloadMachines()
{
    const auto list = db_.machines();
    machTable_->setRowCount(0);
    machine_->clear();
    machine_->addItem(tr("(unspecified)"), -1);
    for (const auto &m : list) {
        const int r = machTable_->rowCount();
        machTable_->insertRow(r);
        int c = 0;
        for (const auto &v : {m.name, m.board, m.cpu, m.bios, m.psu, m.notes}) machTable_->setItem(r, c++, cell(v));
        machTable_->item(r, 0)->setData(Qt::UserRole, m.id);
        machine_->addItem(m.name, m.id);
    }
}

void MainWindow::editMachine(bool create)
{
    Machine m;
    if (!create) {
        const int r = machTable_->currentRow();
        if (r < 0) return;
        const int id = machTable_->item(r, 0)->data(Qt::UserRole).toInt();
        for (const auto &x : db_.machines()) if (x.id == id) m = x;
    }
    QDialog dlg(this);
    dlg.setWindowTitle(create ? tr("Add machine") : tr("Edit machine"));
    auto *form = new QFormLayout(&dlg);
    QLineEdit *e[6];
    const char *labels[6] = {"Name", "Motherboard", "CPU", "BIOS", "PSU", "Notes"};
    QString *fields[6] = {&m.name, &m.board, &m.cpu, &m.bios, &m.psu, &m.notes};
    for (int i = 0; i < 6; i++) { e[i] = new QLineEdit(*fields[i]); form->addRow(tr(labels[i]), e[i]); }
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(bb);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;
    for (int i = 0; i < 6; i++) *fields[i] = e[i]->text();
    if (m.name.isEmpty()) m.name = tr("Unnamed");
    db_.save(m);
    reloadMachines();
}

void MainWindow::showRuns()
{
    const int r = machTable_->currentRow();
    if (r < 0) return;
    const int id = machTable_->item(r, 0)->data(Qt::UserRole).toInt();
    QString text;
    for (const auto &run : db_.runs(id))
        text += QString("%1  %2  %3\n").arg(run["started"].toString(), run["kind"].toString(), run["summary"].toString());
    QMessageBox::information(this, tr("Stored runs"), text.isEmpty() ? tr("No runs yet.") : text);
}

// ================================================================ colour / alarm thresholds
void MainWindow::setTemps(int16_t fet, int16_t shunt)
{
    const char *const *tn = senseHwRev_ == 1 ? kTempNameA : kTempName;
    const int16_t t[2] = {fet, shunt};
    for (int i = 0; i < 2; i++) {
        if (!tempLbl_[i]) continue;
        QString css = "border-radius:6px;font-weight:bold;font-size:15px;padding:4px;";
        if (t[i] == AOP_TEMP_NONE) {
            tempLbl_[i]->setText(QString("%1  -").arg(tr(tn[i])));
            css += "background:#2A2D33;color:#7D838C;";
        } else {
            const double c = t[i] / 10.0;
            tempLbl_[i]->setText(QString("%1  %2 °C").arg(tr(tn[i])).arg(c, 0, 'f', 1));
            css += c >= tempRed_ ? "background:#8B1A1A;color:#FFE8E8;" : c >= tempAmber_ ? "background:#7A5A00;color:#FFF4D0;"
                                                                         : "background:#1E5631;color:#E8FFE8;";
        }
        tempLbl_[i]->setStyleSheet(css);
    }
}

static QString probeId(const uint8_t *r)   // as Linux writes it: family, then the serial number from the highest byte
{
    QString s = QString("%1-").arg(r[0], 2, 16, QChar('0'));
    for (int i = 6; i > 0; i--) s += QString("%1").arg(r[i], 2, 16, QChar('0'));
    return s;
}

QString MainWindow::probeText(const QByteArray &p, double amber)
{
    aop_temp_sensors_t h{};
    if (p.size() < int(sizeof h)) return {};
    std::memcpy(&h, p.constData(), sizeof h);
    const QString red = "<span style='color:#FF6060'><b>%1</b></span>";
    QStringList l;
    QSettings st;
    for (int i = 0; i < h.count && p.size() >= int(sizeof h + (i + 1) * sizeof(aop_temp_sensor_t)); i++) {
        aop_temp_sensor_t s;
        std::memcpy(&s, p.constData() + sizeof h + i * sizeof s, sizeof s);
        const QString id = probeId(s.rom), n = st.value("ds18b20/" + id).toString();
        const double c = s.c10 / 10.0;
        const QString v = s.flags & AOP_TSF_LOST ? red.arg(tr("NOT ANSWERING")) : s.flags & AOP_TSF_OVER ? red.arg(tr("%1 °C, AT ITS LIMIT").arg(c, 0, 'f', 1))
                        : QString("<b style='color:%1'>%2 °C</b>").arg(c >= amber ? "#FFC94D" : "#5CD65C").arg(c, 0, 'f', 1);
        l << QString("<a style='color:#9FB8D8' href='%1'>%2</a>&nbsp; %3").arg(id, (n.isEmpty() ? id : n).toHtmlEscaped(), v);
    }
    if (h.status & AOP_TS_NOPOWER) l << tr("DS18B20 header: no power (no supply on the board)");
    else if (!h.count && !(h.status & AOP_TS_LINE_LOW)) l << tr("No DS18B20 sensors connected");
    if (h.status & AOP_TS_LINE_LOW) l << red.arg(tr("DS18B20 data line is stuck low: check the wiring"));
    if (h.status & AOP_TS_PARASITE) l << red.arg(tr("A DS18B20 has no 3.3 V: connect all three wires"));
    if (h.status & AOP_TS_MORE) l << red.arg(tr("Too many sensors: only %1 are used").arg(AOP_TEMP_SENSORS_MAX));
    l << QString("<a style='color:#9FB8D8' href='limits'>%1</a>").arg(ProtectionDialog::limitText(h.lim));
    return l.join("<br>");
}

void MainWindow::onTempSensors(const Frame &f)
{
    aop_temp_sensors_t h{};
    if (!take(f, h)) return;
    lastProbes_ = f.payload;
    const QString t = probeText(f.payload, tempAmber_);
    if (t != probeLbl_->text()) probeLbl_->setText(t);
    probeArea_->show();
    const int width = std::max(120, probeArea_->viewport()->width());
    probeArea_->setFixedHeight(std::min(130, probeLbl_->heightForWidth(width) + 4));
    static const QColor col[4] = {QColor(0xFF, 0x80, 0xC0), QColor(0x80, 0xFF, 0xC0), QColor(0xC0, 0x90, 0xFF), QColor(0xF0, 0xF0, 0x70)};
    QSettings st;
    for (int i = 0; i < h.count && f.payload.size() >= int(sizeof h + (i + 1) * sizeof(aop_temp_sensor_t)); i++) {
        aop_temp_sensor_t s;
        std::memcpy(&s, f.payload.constData() + sizeof h + i * sizeof s, sizeof s);
        if (s.c10 == AOP_TEMP_NONE) continue;
        const QString id = probeId(s.rom), n = st.value("ds18b20/" + id).toString();
        feedSignal(tr("DS18B20 %1 [°C]").arg(n.isEmpty() ? id : n), col[i & 3], double(h.ts_us) / 1e6, s.c10 / 10.0);
    }
}

void MainWindow::openProtection(bool temperatures)
{
    if (!prot_) { prot_ = new ProtectionDialog(this); prot_->setLink(link_); if (senseHwRev_) prot_->setHwRev(senseHwRev_); }
    if (temperatures) prot_->showTemperatures();
    prot_->show();
    prot_->raise();
    prot_->readAll();
}

void MainWindow::loadLimits()
{
    QSettings st;
    RailBox::Limits l = RailBox::defaults();
    for (int r = 0; r < AOP_RAIL_COUNT; r++) {
        const QString k = QString("limits/rail%1/").arg(r);
        l.greenPct[r] = st.value(k + "green", l.greenPct[r]).toDouble();
        l.amberPct[r] = st.value(k + "amber", l.amberPct[r]).toDouble();
        l.ocA[r] = st.value(k + "oc", l.ocA[r]).toDouble();
    }
    l.ocAmberPct = st.value("limits/ocAmberPct", l.ocAmberPct).toDouble();
    railBox_->setLimits(l);
    tempAmber_ = st.value("limits/tempAmber", 60.0).toDouble();
    tempRed_ = st.value("limits/tempRed", 85.0).toDouble();
}

void MainWindow::saveLimits()
{
    QSettings st;
    const auto &l = railBox_->limits();
    for (int r = 0; r < AOP_RAIL_COUNT; r++) {
        const QString k = QString("limits/rail%1/").arg(r);
        st.setValue(k + "green", l.greenPct[r]);
        st.setValue(k + "amber", l.amberPct[r]);
        st.setValue(k + "oc", l.ocA[r]);
    }
    st.setValue("limits/ocAmberPct", l.ocAmberPct);
    st.setValue("limits/tempAmber", tempAmber_);
    st.setValue("limits/tempRed", tempRed_);
}

void MainWindow::editLimits()
{
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Colour / alarm thresholds"));
    auto *v = new QVBoxLayout(&dlg);
    auto *note = new QLabel(tr("Voltage ABOVE nominal: <b style='color:#5CD65C'>green</b> within + green %, "
                               "<b style='color:#FFC94D'>amber</b> up to + amber %, <b style='color:#FF5C5C'>red</b> "
                               "beyond (OV alarm). BELOW nominal: fades from green at nominal to "
                               "<b style='color:#6A9CFF'>blue</b> at - amber % (UV alarm); negative rails by magnitude.<br>Current: amber from the set % of the OC "
                               "limit, red and OC alarm at the limit.<br><i>These are app display/alarm settings. The "
                               "sense board's hardware trip thresholds are set separately.</i>"));
    note->setWordWrap(true);
    v->addWidget(note);
    auto *t = new QTableWidget(AOP_RAIL_COUNT, 3);
    t->setHorizontalHeaderLabels({tr("Green ± %"), tr("Amber ± % (red beyond)"), tr("OC limit A")});
    QStringList names;
    for (int r = 0; r < AOP_RAIL_COUNT; r++) names << RailBox::railName(r);
    t->setVerticalHeaderLabels(names);
    t->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    QDoubleSpinBox *g[AOP_RAIL_COUNT], *a[AOP_RAIL_COUNT], *oc[AOP_RAIL_COUNT];
    auto fill = [&](const RailBox::Limits &l) {
        for (int r = 0; r < AOP_RAIL_COUNT; r++) {
            g[r]->setValue(l.greenPct[r]);
            a[r]->setValue(l.amberPct[r]);
            oc[r]->setValue(l.ocA[r]);
        }
    };
    for (int r = 0; r < AOP_RAIL_COUNT; r++) {
        g[r] = new QDoubleSpinBox; g[r]->setRange(0.1, 50); g[r]->setDecimals(1); g[r]->setSuffix(" %");
        a[r] = new QDoubleSpinBox; a[r]->setRange(0.1, 50); a[r]->setDecimals(1); a[r]->setSuffix(" %");
        oc[r] = new QDoubleSpinBox; oc[r]->setRange(0.01, 30); oc[r]->setDecimals(2); oc[r]->setSuffix(" A");
        t->setCellWidget(r, 0, g[r]);
        t->setCellWidget(r, 1, a[r]);
        t->setCellWidget(r, 2, oc[r]);
    }
    t->setMinimumSize(560, 260);
    v->addWidget(t);
    auto *f = new QFormLayout;
    auto *ocAmber = new QDoubleSpinBox;
    ocAmber->setRange(10, 100); ocAmber->setDecimals(0); ocAmber->setSuffix(tr(" % of OC limit"));
    f->addRow(tr("Current amber from"), ocAmber);
    auto *tAmber = new QDoubleSpinBox, *tRed = new QDoubleSpinBox;
    for (auto *sb : {tAmber, tRed}) { sb->setRange(20, 150); sb->setDecimals(0); sb->setSuffix(" °C"); }
    tAmber->setValue(tempAmber_);
    tRed->setValue(tempRed_);
    f->addRow(tr("Temperature amber from"), tAmber);
    f->addRow(tr("Temperature red from"), tRed);
    v->addLayout(f);
    fill(railBox_->limits());
    ocAmber->setValue(railBox_->limits().ocAmberPct);
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::RestoreDefaults);
    connect(bb->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, &dlg, [&] {
        fill(RailBox::defaults());
        ocAmber->setValue(RailBox::defaults().ocAmberPct);
        tAmber->setValue(60);
        tRed->setValue(85);
    });
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    v->addWidget(bb);
    if (dlg.exec() != QDialog::Accepted) return;
    RailBox::Limits l;
    for (int r = 0; r < AOP_RAIL_COUNT; r++) {
        l.greenPct[r] = g[r]->value();
        l.amberPct[r] = std::max(a[r]->value(), g[r]->value());   // amber band can't be inside green
        l.ocA[r] = oc[r]->value();
    }
    l.ocAmberPct = ocAmber->value();
    railBox_->setLimits(l);
    tempAmber_ = tAmber->value();
    tempRed_ = std::max(tRed->value(), tAmber->value());
    saveLimits();
    log("APP", tr("Colour / alarm thresholds updated"));
}

// ================================================================ beep codes (R6)
void MainWindow::onBeepPattern(const BeepDecoder::Pattern &p)
{
    if (testLoop_) testLoop_->onBeepPattern(p.key);
    if (p.key.isEmpty()) return;
    QString meaning = beepDecode_.value(p.key);
    // One short beep after a full POST is the normal "POST OK" beep (AMI / Award / most BIOSes); the tables list
    // 1 short as a fatal error, which only applies when POST stops early (user 2026-12-05: the 486 boots fine).
    // "Full POST" = 20+ codes in this boot - Claude's pick, TO CHECK.
    const int codesThisBoot = runs_.isEmpty() ? 0 : runs_.last().size();
    if (p.key == "1S" && codesThisBoot >= 20)
        meaning = tr("normal POST-complete beep (%1 POST codes this boot)").arg(codesThisBoot);
    QString txt = tr("Beeps: <b>%1</b>").arg(p.text);
    if (p.hz) txt += QString(" (%1 Hz)").arg(p.hz);
    txt += meaning.isEmpty() ? (beepDecode_.isEmpty() ? tr(" - no beep table loaded") : tr(" - not in table")) : " - " + meaning;
    beepLbl_->setText(txt);
    beepLbl_->setStyleSheet("color:#FFC94D;");
    const int r = postTable_->rowCount();
    postTable_->insertRow(r);
    postTable_->setSpan(r, 0, 1, 4);
    auto *it = cell(tr("♪ BEEP  %1%2").arg(p.text, meaning.isEmpty() ? QString() : "  - " + meaning));
    it->setForeground(QColor(0xFF, 0xC9, 0x4D));
    postTable_->setItem(r, 0, it);
    postTable_->scrollToBottom();
    log("BEEP", QString("%1 (%2) %3 Hz %4").arg(p.text, p.key).arg(p.hz).arg(meaning));
    if (alarmSound_->isChecked()) QApplication::beep();
}

void MainWindow::loadBeepTable()
{
    const QString fn = QFileDialog::getOpenFileName(this, tr("Beep code table (CSV: pattern,meaning - e.g. 1L3S or 1-3-4-1)"),
                                                    QString(), "CSV (*.csv *.txt)");
    if (fn.isEmpty()) return;
    QFile f(fn);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return;
    beepDecode_.clear();
    QTextStream ts(&f);
    while (!ts.atEnd()) {
        const QString line = ts.readLine().trimmed();
        if (line.isEmpty() || line.startsWith('#')) continue;
        const int comma = line.indexOf(',');
        if (comma > 0) beepDecode_[line.left(comma).trimmed().toUpper()] = line.mid(comma + 1).trimmed();
    }
    log("APP", tr("Loaded %1 beep patterns from %2").arg(beepDecode_.size()).arg(QFileInfo(fn).fileName()));
}
