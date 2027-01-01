// SID tester: page for testing C64 sound chips in the tester board on the card's slot connector, with the warnings about 9 and 12 V.
#pragma once
#include <QTimer>
#include <QWidget>
#include <memory>
#include "sidtest.h"

class Link;
class QBoxLayout;
class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class SidPicture;
class SwitchPicture;

class SidPanel : public QWidget {
    Q_OBJECT
public:
    explicit SidPanel(QWidget *parent = nullptr);
    void setLink(Link *l);
    void start();
    void stop();                                             // ends the test, chip off
    bool running() const { return test_ != nullptr; }
    QString report() const;
    std::function<bool()> allow12;                           // tests: the answer instead of the question
    void choose(SidTest::Say s, int simChip);
    void setReady(bool on);
    void setRecord(bool on);
    void setSwitch(const QString &c);   // SW1: "470p" = all OFF, "22n" = all ON, or empty
    int highest() const { return highest_; }                 // tests: the highest voltage the simulated chip got
signals:
    void runningChanged(bool on);
    void estopWanted();                                      // Esc in the question about 12 V
    void recorded(const std::vector<float> &pcm, const QString &type, const QString &caps);   // the test run, at SidRun::Rate
protected:
    void hideEvent(QHideEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
private:
    void tick();
    void refresh();
    void finish();
    Link *link_ = nullptr;
    std::unique_ptr<SidSim> sim_;
    std::unique_ptr<SidTest> test_;
    QVector<SidTest::Line> lines_;
    QString verdict_;
    int highest_ = 0, mv_ = -1;                              // mv_: after the test, -1 = not measured yet
    bool question12();
    bool asking_ = false, faulty_ = false;
    QTimer clock_;
    QLabel *not_, *warn_, *volts_, *head_, *list_, *simText_;
    bool switchOk() const;
    SwitchPicture *sw_ = nullptr;
    QLabel *capHint_ = nullptr, *swText_ = nullptr;
    QComboBox *chip_, *simChip_, *caps_;
    QCheckBox *ready_, *pin1_, *record_;
    QPushButton *run_, *off_, *copy_;
    SidPicture *pic_;
    QBoxLayout *two_ = nullptr;
};
