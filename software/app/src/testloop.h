// Automated test loop (REQUESTS R56, first stage on Rev 2.17; scripting R26). A script is one command per line:
//   power on|off|cycle            sequence <name> [armed]        reset [ms]            wait <ms>
//   expect post <hex> [timeout_ms]                  expect post_seq <hex hex ...> [timeout_ms]
//   expect serial "<text>" [timeout_ms] [COM1..COM4|E9]          expect beep <1L2S|3S|1-3-4-1> [timeout_ms]
//   expect no_beep <ms>           expect no_trip <ms>            expect rail <+12|+5|+3.3|-12|-5|5VSB> <min> <max>
//   expect power <idle|running|manual|pg_hold> [timeout_ms]      log <text>      mark <name>
//   repeat <n> ... end            allow trip / fail on trip (default: any trip fails the run)
//   mount <image> / type "<text>" - need Rev 3 (R55) / the keyboard emulator (R59): reported as not available.
// '#' starts a comment. Every step is logged with its result; a report (HTML + JSON) is saved per run.
#pragma once
#include <QDialog>
#include <QDateTime>
#include <QElapsedTimer>
#include <QTimer>
#include <QVector>
#include <functional>
#include "links.h"

class QPlainTextEdit;
class QTableWidget;
class QLabel;
class QPushButton;
class QSpinBox;
class QComboBox;

struct TestHooks {
    std::function<bool()> connected;
    std::function<void(int)> power;                         // AOP_PWR_*
    std::function<void(int)> reset;                         // ms
    std::function<QString(const QString &, bool)> sequence; // name, armed -> "" ok or error text
    std::function<void(const QString &, const QString &)> log;   // type, text (main Events log)
    std::function<QString()> machine;                       // machine name for the report
};

class TestLoop : public QDialog {
    Q_OBJECT
public:
    TestLoop(TestHooks hooks, QWidget *parent = nullptr);
    void onFrame(const Frame &f, double tSense);   // every frame from the main window
    void onBeepPattern(const QString &key) { beeps_ << key.toUpper(); }   // decoded by the main window (1L3S, 1-3-4-1)
    // Parse only (also used by the screenshot/CI hook). Returns the error text or "" and fills the step count.
    static QString check(const QString &script, int *steps);
    bool running() const { return running_; }
    int passed() const { return pass_; }
    int failed() const { return fail_; }
    QStringList runLog() const { return allLog_; }
    void runScript(const QString &text, int repeats);   // no dialogs (test hook)

private:
    struct Step { QString cmd; QStringList a; int line = 0; };
    struct Res { int line; QString step, result, detail; double ms; };
    static QStringList tokens(const QString &line);
    static QString parse(const QString &script, QVector<Step> *out);
    void start();
    void stop(const QString &why);
    void tick();
    void beginStep();
    void finishStep(bool pass, const QString &detail);
    void endRun(bool pass, const QString &why);
    void saveReport();
    void loadExamples();

    TestHooks h_;
    QPlainTextEdit *edit_ = nullptr;
    QTableWidget *table_ = nullptr;
    QLabel *state_ = nullptr;
    QPushButton *runBtn_ = nullptr, *stopBtn_ = nullptr;
    QSpinBox *repeats_ = nullptr;
    QComboBox *scripts_ = nullptr;
    QTimer timer_;
    QElapsedTimer stepClock_;
    QVector<Step> steps_;
    QVector<int> loopStack_, loopLeft_;
    int pc_ = 0, pass_ = 0, fail_ = 0, runNo_ = 0, runsWanted_ = 1;
    bool running_ = false, stepActive_ = false, failOnTrip_ = true, runFailed_ = false;
    QString scriptName_;
    QVector<Res> results_;
    QDateTime started_;
    // observations since the current step started
    QVector<int> post_;
    QString serial_[5];
    QStringList beeps_;
    int trips_ = 0, power_ = -1, tripMark_ = 0, beepMark_ = 0;
    void clearSeen();
    double rail_[6] = {};
    bool haveRails_ = false;
    QStringList allLog_;
};
