// Panels about the card itself: "Connections", "Network", "Keyboard and mouse", and the features that have a place on the screen but no software yet.
#pragma once
#include <QTimer>
#include <QWidget>
#include "links.h"

class QCheckBox;
class QComboBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QPushButton;

// One line for each way into or out of the card: is it there, and what runs on it.
class ConnPanel : public QWidget {
    Q_OBJECT
public:
    enum Line { Card, Fpga, Usb2, Net, Wireless, Keyboard, Sense, Bios, Lines };
    enum State { Off, Good, Warn };
    explicit ConnPanel(QWidget *details, QWidget *parent = nullptr);   // details: the table with all numbers, folded away
    void setLink(Link *l);
    void onFrame(const Frame &f);
    void setLine(Line n, State s, const QString &text);
    QString text(Line n) const;
signals:
    void updateWanted();
private:
    Link *link_ = nullptr;
    QLabel *dot_[Lines], *text_[Lines];
    QTimer poll_;
    qint64 seen_[Lines] = {};
};

class InputPanel : public QWidget {
    Q_OBJECT
public:
    explicit InputPanel(class MouseCapture *mouse, QWidget *parent = nullptr);
    void showLayout();
    void setKeyboard(const QString &text, bool good);
    void setTaken(bool on);
signals:
    void typeWanted();
private:
    QComboBox *mine_, *pc_;                 // keyboards here and as the test PC takes it
    void showMouse();
    MouseCapture *mouse_;
    QLabel *state_, *kbd_, *mouseState_;
    QCheckBox *mouseOn_;
    QComboBox *port_;
};

class StartUp : public QWidget {                       // what the card and this program do by themselves
    Q_OBJECT
public:
    explicit StartUp(QWidget *parent = nullptr);
    void setLink(Link *l);
    void onFrame(const Frame &f);
    void save(int on);
    QString message() const;
private:
    void show();
    Link *link_ = nullptr;
    QLabel *now_, *msg_;
    QPushButton *keep_, *forget_;
    aop_slot_cfg_t cfg_{};
    bool have_ = false;
    int asked_ = -1;
    uint8_t seq_ = 0;
};
QWidget *soundPanel();
