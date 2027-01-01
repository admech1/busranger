// "Wi-Fi & keyboard" tab: the ESP32-C3 on the card (node 3).
//   - Wi-Fi: is the radio there, what is it doing, network scan.
//   - Keyboard (R59): this PC's keyboard types on the machine under test, through the keyboard adapter. Test mode needs
//     no adapter: the ESP32 answers with the scan codes that would go out on the keyboard socket.
#pragma once
#include <QMap>
#include <QQueue>
#include <QTimer>
#include <QVector>
#include <QWidget>
#include <utility>
#include "links.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTableWidget;

// Takes every key while it has the focus. Works on physical keys (native scan codes), so the layout does not matter.
class KeyPad : public QWidget {
    Q_OBJECT
public:
    explicit KeyPad(QWidget *parent = nullptr);
    void setActive(bool on);
    bool active() const { return active_; }
    void setEscToPc(bool on) { escToPc_ = on; }
    void setLetGoKey(uint8_t usage) { letGo_ = usage; }   // this key ends it (0 = none)
    static uint8_t usageOf(quint32 nativeScan);   // -> HID usage, 0 = unknown
signals:
    void key(uint8_t usage, bool down);
    void activeChanged(bool on);
protected:
    bool event(QEvent *e) override;
    void paintEvent(QPaintEvent *) override;
private:
    friend class RadioPanel;   // self test
    bool active_ = false, escToPc_ = false;
    uint8_t letGo_ = 0;
    QVector<uint8_t> down_;
};

class RadioPanel : public QWidget {
    Q_OBJECT
public:
    explicit RadioPanel(QWidget *parent = nullptr);
    void setLink(Link *l);
    void onFrame(const Frame &f);       // frames from node 3
    static bool canType(QChar c, uint8_t *mods = nullptr, uint8_t *usage = nullptr);   // is it on a US keyboard
    void remoteText(const QString &t) ;
    bool typing() const { return !q_.isEmpty(); }
    void stopTyping() { if (typing()) stopKeys(); }
    static int selfTest();              // ATXOVP_TEST_KBD: key events -> reports, 0 = good
public slots:
    void remoteKey(uint8_t usage, bool down);        // keys taken by the Screen panel: always to the keyboard adapter
    void remoteActive(bool on);
    void remoteTap(uint8_t mods, uint8_t usage);
signals:
    void keyboardState(const QString &text, bool good);
    void chip(const QString &text, const char *state);

private:
    struct Rep { uint8_t mods = 0; QVector<uint8_t> keys; };
    void poll();
    void showWifi();
    void keyEvent(uint8_t usage, bool down);
    void tap(uint8_t mods, uint8_t usage);
    void typeText(const QString &t);
    void push(const Rep &r);
    void pump();
    void sendReport(const Rep &r, uint8_t mode);
    void stopKeys();
    void note(const QString &s);
    Link *link_ = nullptr;
    QTimer poll_, pump_, keep_;
    qint64 seenMs_ = 0, scanMs_ = 0, statusMs_ = 0;
    QString fw_;
    aop_wifi_status_t st_{};
    int scanCount_ = -1;
    bool scanning_ = false;
    QLabel *wifi_ = nullptr, *kbd_ = nullptr;
    QPushButton *scanBtn_ = nullptr, *capBtn_ = nullptr;
    QTableWidget *nets_ = nullptr;
    QComboBox *mode_ = nullptr, *set_ = nullptr;
    QCheckBox *esc_ = nullptr;
    KeyPad *pad_ = nullptr;
    QLineEdit *text_ = nullptr;
    QPlainTextEdit *log_ = nullptr;
    Rep held_, last_;
    uint8_t phys_ = 0;                  // Shift, Ctrl, Alt as they are held here
    QMap<uint8_t, uint8_t> as_;         // key held here -> key held on the test PC
    QQueue<Rep> q_;
    uint8_t seq_ = 0;
    bool linkOn_ = false;               // reports were sent; an OFF is owed
    int unanswered_ = 0;
    bool old_ = false;                                // no answer to "find the port out": firmware before that, so AT is sent
    bool remote_ = false;               // the Screen panel has the keyboard
};
