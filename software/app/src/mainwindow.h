#pragma once
#include <QMainWindow>
#include <QHash>
#include <QMap>
#include <QTimer>
#include <QDateTime>
#include <QVector>
#include <QPointF>
#include <QColor>
#include "links.h"
#include "machinedb.h"
#include "beeps.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QTableWidget;
class QPlainTextEdit;
class QPushButton;
class QToolButton;
class StripChart;
class RailBox;
class LogicAnalyzer;
class BoardTest;

class MainWindow : public QMainWindow {
    Q_OBJECT
    friend class AiBridge;                            // AI assistants
    class AiBridge *ai_ = nullptr;
public:
    void autoStart();                                 // last disks back in, connect to the card
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;
    // Headless test run (ATXOVP_TEST_SCRIPT): connects the current source, runs the script, prints the log and quits
    // with exit code 0 = all runs passed, 1 = a run failed, 2 = script error.
    void runTestHeadless(const QString &file, int runs);

protected:
    void closeEvent(QCloseEvent *e) override;

private:
    void chooseLanguage(const QString &code);
    QWidget *buildPostPanel();
    QWidget *buildPowerPanel();
    QWidget *buildCentre();
    QWidget *buildRailsTab();
    QWidget *buildBusTab();
    QWidget *buildTimingTab();
    QWidget *buildMachinesTab();
    QWidget *buildLinksTab();
    void buildMenus();

    void refreshSources();
    void connectSource();
    void disconnectSource();
    void onFrame(const Frame &f);
    void sendPower(int cmd);
    void sendRails();
    void estop();
    void warmReset();
    void updateFirmware();
    void fullScreen();
    bool fsOwn_ = false, fsOpen_ = true;
    void log(const QString &type, const QString &text);
    double toSense(uint8_t node, uint64_t ts_us) const;
    void loadDecodeTable();
    void exportPostLog();
    void reloadMachines();
    void editMachine(bool create);
    void showRuns();
    void updateArm();
    void disarm();
    class TestLoop *testLoop();           // R56
    class TestLoop *testLoop_ = nullptr;
    void reloadSequences();               // R2
    void editSequence();
    void runSequence();
    QComboBox *seqCombo_ = nullptr;
    QLabel *seqLbl_ = nullptr;
    void startOverride();                 // R3
    void endOverride(const QString &why);
    void updateOverride();
    int overrideSecondsLeft_ = 0;
    QTimer overrideTimer_;
    QLabel *overrideLbl_ = nullptr;
    void setTemps(int16_t fet, int16_t shunt);
    void onTempSensors(const Frame &f);     // DS18B20 on the 1-Wire header
    void openProtection(bool temperatures);
    QLabel *probeLbl_ = nullptr;
    class QScrollArea *probeArea_ = nullptr;
    QByteArray lastProbes_;
    void startRun();
    void showPostLibrary();                                  // R54
    void useLibrary(const struct PostRef &r, bool remember);
    bool loadLibraryBase(const QString &base);
    void learnFingerprint(const QString &key);   // R7 method 1
    void guessBios();
    QLabel *biosGuess_ = nullptr;
    QString romVendor_, romDate_;   // system BIOS maker / date read from the snooped F0000 ROM image
    class RadioPanel *radio_ = nullptr;
    bool tablePicked_ = false;     // the user chose the POST table for this PC (cleared when the slot goes off)
    bool loadVendorTable(const QString &vendor);
    bool romLearned_ = false;       // fingerprint stored for the ROM-confirmed table (once per session)
    bool tableMatchesRomVendor() const;
    void setGuessText(const QString &t);
    class ProtectionDialog *prot_ = nullptr;   // R45 / R46 / R49
    class RipplePanel *ripple_ = nullptr;      // R53
    class SerialPanel *serial_ = nullptr;      // R57
    class SnoopPanel *snoop_ = nullptr;        // monitor v8: CMOS / LPT / KBC / POST ports / ROM snoop
    class SidPanel *sid_ = nullptr;           // C64 sound chips in the tester board
    class FaultPanel *faults_ = nullptr;      // finds stuck and shorted bus lines
    class CapturePanel *capture_ = nullptr;    // rev 15: USB 2.0 / Ethernet stream
    void simPostTable(bool on);   // the simulated BIOS has its own code meanings
    QMap<int, QString> savedDecode_;
    QString savedDecodeName_, savedLibBase_;
    class ScreenPanel *screen_ = nullptr;      // R9: live text screen (monitor v10)
    class PostLibraryDialog *postLib_ = nullptr;
    QString postLibBase_;
    void feedSignal(const QString &name, const QColor &color, double t, double v);   // R48: any input -> custom plot
    void fillCustomMenu();
    void rebuildCustom();
    struct Sig { QColor color; QVector<QPointF> pts; };
    QHash<QString, Sig> sig_;
    QStringList sigOrder_, sigSel_;
    QHash<QString, int> sigTrace_;
    class StripChart *customChart_ = nullptr;
    QToolButton *customPick_ = nullptr;
    void refreshRuns();
    static constexpr int kMaxRuns = 8;
    QTableWidget *runTable_ = nullptr;
    QVector<QVector<QPair<int, double>>> runs_;   // R47: per boot/reset: (code, ms to the next code)
    QVector<QDateTime> runStarted_;
    void editLimits();
    void loadLimits();
    void saveLimits();

    void onPostCode(const aop_post_code_t &pc, double t);
    void onRailSamples(const aop_rail_samples_t &s);
    void onVitals(const aop_bus_vitals_t &v);
    void onPowerState(const aop_power_state_t &s);
public:
    static QString probeText(const QByteArray &payload, double amber);   // sensors, bus trouble and limits as rich text
    static QStringList senseWarnings(const aop_sense_status_t &st);   // rev 15 parts and flags -> status line
private:
    void pressPowerButton(int ms);
    void onPwrStatus(const aop_isa_pwr_status_t &s);
    int isaHwRev_ = 0;
    bool leadMoved_ = false, pwrAnswered_ = true;   // Rev 2.17: the reset lead sits on the power header (until the card restarts)
    void onTiming(const aop_powerup_timing_t &tm);
    void onDeviceInfo(const aop_device_info_t &d);
    void onLinkStats(uint8_t node, const aop_link_stats_t &ls);

    Link *link_ = nullptr;
    MachineDb db_;
    int runId_ = -1;
    double isaOffset_s_ = 0;
    double lastPost_t_ = -1, releaseT_ = -1;
    QMap<int, QString> decode_;
    QMap<QString, QString> beepDecode_;
    BeepDecoder beeps_;
    qint64 lastBeepWallMs_ = 0;
    QLabel *beepLbl_ = nullptr;
    void onBeepPattern(const BeepDecoder::Pattern &p);
    void loadBeepTable();
    QString decodeName_;
    int powerState_ = -1;
    uint16_t powerFlags_ = 0;
    int armSecondsLeft_ = 0;
    QTimer armTimer_;
    quint64 framesSeen_ = 0, framesLastSec_ = 0;
    QHash<uint8_t, QString> nodePort_;

    // the features as panels
    class Workspace *ws_ = nullptr;
    class DiskServer *disks_ = nullptr;
    class FloppyPanel *floppy_ = nullptr;
    class FloppyDebug *floppyDebug_ = nullptr;
    class HddServer *hddSrv_ = nullptr;
    class Lamp *lampHdd_ = nullptr;
    class DiskActivity *diskAct_ = nullptr;
    class SlotCom *com_ = nullptr;
    class MouseCapture *mouse_ = nullptr;
    class DocsPanel *docs_ = nullptr;
    class CardMenu *menu_ = nullptr;
    class StartUp *startUp_ = nullptr;
    class RomEmu *romEmu_ = nullptr;
    class BiosTools *bios_ = nullptr;
    class VideoBios *vbios_ = nullptr;
    class ConnPanel *conn_ = nullptr;
    class NetPanel *net_ = nullptr;
    class InputPanel *input_ = nullptr;
    class HddPanel *hdd_ = nullptr;
    QWidget *graphs_ = nullptr, *bus_ = nullptr, *machines_ = nullptr, *devices_ = nullptr;
    class Lamp *lampKeys_ = nullptr, *lampDisk_[2] = {};
    QLabel *pcState_ = nullptr;
    QList<QAction *> quickSense_;
    QAction *quickIsa_ = nullptr;
    QAction *quickReset_ = nullptr;
    void updateConnectionUi();
    void exportEvents();
    void saveDiagnosticBundle();
    void watchPorts();                                // every 2 s while disconnected: port list, and the card again if wanted
    void applyEventFilter();
    QString eventLogText() const { return eventLines_.join('\n'); }   // every event, also the ones a filter hides
    QString postLogCsv() const;
    QString timingSummary() const;
    void showShortcuts();

    // toolbar / status
    QComboBox *source_ = nullptr, *machine_ = nullptr, *rate_ = nullptr;
    QPushButton *connectBtn_ = nullptr;
    QLabel *chipIsa_ = nullptr, *chipSense_ = nullptr, *chipCat6_ = nullptr, *chipSync_ = nullptr, *chipWifi_ = nullptr;
    // POST panel
    QLabel *postBig_ = nullptr, *postPrev_ = nullptr, *postDesc_ = nullptr, *postSince_ = nullptr;
    QTableWidget *postTable_ = nullptr;
    // power panel
    QLabel *stateLbl_ = nullptr, *flagsLbl_ = nullptr, *armLbl_ = nullptr, *senseLbl_ = nullptr;
    int lastSenseParts_ = -1;
    bool lastPsuBad_ = false;
    // Decision 48: without a sense board the rails come from the ISA card (AOP_SLOT_RAILS); sense-only controls greyed
    qint64 lastSenseMs_ = 0, lastSlotMs_ = 0;
    bool isaOnly_ = false;
    QList<QWidget *> senseOnly_;
    void onSlotRails(const aop_slot_rails_t &s);
    void updateSenseMode();
    QLabel *tempLbl_[2] = {};
    int senseHwRev_ = 0;   // from SENSE_STATUS, 0 = not known yet
    double tempAmber_ = 60, tempRed_ = 85;
    QToolButton *railBtn_[4] = {};
    QPushButton *armBtn_ = nullptr, *ackBtn_ = nullptr;
    QCheckBox *releasePg_ = nullptr, *alarmSound_ = nullptr;
    // centre
    RailBox *railBox_ = nullptr;
    LogicAnalyzer *analyzer_ = nullptr;
    BoardTest *boardTest_ = nullptr;
    class LogicView *busLanes_ = nullptr;
    QTableWidget *timingTable_ = nullptr, *machTable_ = nullptr, *linkTable_ = nullptr;
    QPlainTextEdit *events_ = nullptr;
    QStringList eventLines_;                          // every event line, also the ones a filter hides
    QHash<QString, QToolButton *> eventFilter_;       // ALARM, CMD, LINK, BIOS, SERIAL, OTHER
    QTimer portTimer_;
    bool cardSeen_ = false;                           // a BUSRANGER card was in the port list at the last check
    QString cardPort_;                                // the port the card was connected on, for reconnecting
    StripChart *chartV_[AOP_RAIL_COUNT] = {};
    StripChart *chartI_ = nullptr;
    int traceI_[AOP_RAIL_COUNT] = {};
    QLabel *vit_[12] = {};
    QLabel *irqLed_[16] = {}, *drqLed_[8] = {};
    QHash<QString, int> devRow_;
};
