// Connects the AI server (aiserver) to the rest of the app: what each tool reads or does, the question bar at the top of the window,
// and the panel "AI assistants".
#pragma once
#include <QDateTime>
#include <QObject>
#include <QTimer>
#include "aiserver.h"
#include "links.h"

class MainWindow;
class QCheckBox;
class QComboBox;
class QFrame;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QToolBar;
class QWidget;

class AiBridge : public QObject {
    Q_OBJECT
public:
    explicit AiBridge(MainWindow *w);
    QWidget *panel() const { return panel_; }
    AiServer *server() const { return srv_; }
    void startIfWanted();                              // was on when the app was closed
    void onFrame(const Frame &f);
    void onLink();                                     // connected or disconnected
    void onEstop();
    QString report();                                  // everything an AI needs to know, as text for a chat window
    QString folder() const;                            // the only folder whose files an AI can put into a drive
private:
    using Done = AiServer::Done;
    QString look(const QString &tool, const QJsonObject &a, QString *group, QString *question);
    void run(const QString &tool, const QJsonObject &a, const Done &done);
    QJsonObject status();
    QJsonObject postLog(int starts);
    QJsonObject disks(const QJsonObject &a, QString *err);
    void waitFor(const QJsonObject &a, const Done &done);
    void power(const QString &act, const Done &done);
    void makeDisk(const QJsonObject &a, const Done &done);
    AiResult insert(const QString &drive, const QString &file);
    AiResult readFile(const QString &drive, const QString &name);
    AiResult writeFile(const QString &drive, const QString &name, const QByteArray &data);
    void typed(const Done &done, int count);
    void after(int ms, int every, std::function<bool(bool last)> check);   // until it says true, or once with last = true
    bool sense() const;
    QString stateName() const;
    int pcState() const;                               // AOP_PS_..., -1 = not known
    QString image(const QString &name, QString *err) const;   // file in the AI folder
    QString inDrive(const QString &drive) const;
    QString driveState(const QString &drive) const;
    void acted();                                      // the screen as it is now is the old one for wait_for
    QString screenText() const;
    QWidget *makePanel();
    void makeBar();
    void showAll();
    void showHow();
    bool turnOn(bool on);
    MainWindow *w_;
    AiServer *srv_;
    QWidget *panel_ = nullptr;
    QToolBar *bar_ = nullptr;
    QLabel *ask_ = nullptr, *state_ = nullptr, *left_ = nullptr, *dir_ = nullptr;
    QPushButton *yes_ = nullptr, *ten_ = nullptr, *no_ = nullptr;
    QCheckBox *on_ = nullptr, *free_ = nullptr;
    QSpinBox *minutes_ = nullptr;
    QComboBox *may_[5] = {}, *kind_ = nullptr;
    QPlainTextEdit *how_ = nullptr, *log_ = nullptr;
    class Lamp *lamp_ = nullptr;
    QTimer watch_;
    // the last of everything
    aop_rail_samples_t rails_{};
    aop_slot_rails_t slot_{};
    aop_bus_vitals_t vit_{};
    aop_sense_status_t sense_{};
    aop_trip_event_t trip_{};
    QDateTime tripAt_;
    QByteArray temps_;
    qint64 railsMs_ = 0, slotMs_ = 0, vitMs_ = 0, senseMs_ = 0, kbdMs_ = 0, resetMs_ = 0;
    int kbdLink_ = -1, pwr_ = -1;
    QMap<int, QJsonObject> dev_;
    QString old_, seen_;                               // screen at the last action, screen now
    bool fresh_ = true;
    qint64 changedMs_ = 0;
    QString serial_;                                   // from the test PC, printable, all ports
    quint64 serialCut_ = 0;
};
