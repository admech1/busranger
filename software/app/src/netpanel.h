// The card's network: one short line in the panel and at the bottom of the window (Ethernet, and Wi-Fi when it is up); everything else in a box, NetSetup.
#pragma once
#include <QDialog>
#include <QTimer>
#include <QWidget>
#include "links.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTabWidget;
class QTableWidget;

class NetSetup : public QDialog {
    Q_OBJECT
public:
    explicit NetSetup(QWidget *parent = nullptr);
    void setLink(Link *l);
    void onFrame(const Frame &f);
    QString line() const;                              // "Ethernet 192.168.1.77 (DHCP)   Wi-Fi 192.168.1.88 (DHCP)"
    bool good() const;                                 // there is an address that works
    void page(int n);                                  // 0 Ethernet, 1 Wi-Fi, 2 Bluetooth
    void poll();
    // for the tests: as if typed and clicked
    void useFixed(const QString &ip, const QString &mask, const QString &gw);
    void useAutomatic();
    void join(const QString &name, const QString &password);
    QString message() const;
signals:
    void changed();
    void addressChanged();                             // "screen/address" was changed here
private:
    enum { Eth, Wifi, Bt };
    QWidget *ethPage();
    QWidget *wifiPage();
    QWidget *btPage();
    void showEth();
    void showWifi();
    void showBt();
    void sendEth();
    void sendWifi(uint8_t op);
    void sendBt(uint8_t op, const aop_bt_device_t *d = nullptr);
    void say(QLabel *l, const QString &t, bool good);
    void follow();
    Link *link_ = nullptr;
    QTimer poll_;
    QTabWidget *tabs_;
    aop_net_status_t net_{};
    aop_stream_status_t st_{};
    aop_wifi_net_t wifi_{};
    aop_bt_status_t bt_{};
    bool haveNet_ = false, haveSt_ = false, haveWifi_ = false, haveBt_ = false, sentEth_ = false, editEth_ = false, editWifi_ = false, sentWifi_ = false, wifiScan_ = false, btScan_ = false;
    qint64 radioMs_ = 0;
    QLabel *ethNow_, *ethMsg_, *wifiNow_, *wifiMsg_, *btNow_, *btMsg_, *key_;
    QComboBox *mode_;
    QLineEdit *a_[4], *name_, *port_, *ssid_, *pass_, *w_[4];
    QCheckBox *follow_, *wifiOn_, *btOn_, *wifiFixed_;
    QPushButton *ethSet_, *scan_, *join_, *forget_, *search_, *pair_, *btForget_;
    QTableWidget *nets_, *devs_;
    QVector<aop_bt_device_t> found_;
};

class NetPanel : public QWidget {
    Q_OBJECT
public:
    explicit NetPanel(QWidget *parent = nullptr);
    NetSetup *box() const { return box_; }
    void open(int page = 0);
signals:
    void shortLine(const QString &text, bool good);
private:
    NetSetup *box_;
    QLabel *line_;
};
