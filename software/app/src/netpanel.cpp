#include "netpanel.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QHostAddress>
#include <QIntValidator>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QSettings>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <cstring>

namespace {
qint64 nowMs() { return QDateTime::currentMSecsSinceEpoch(); }
QString ipText(const uint8_t *a) { return QString("%1.%2.%3.%4").arg(a[0]).arg(a[1]).arg(a[2]).arg(a[3]); }
bool none(const uint8_t *a) { return !(a[0] | a[1] | a[2] | a[3]); }
QString macText(const uint8_t *m) { QString s; for (int i = 0; i < 6; i++) s += QString("%1%2").arg(i ? ":" : "").arg(m[i], 2, 16, QChar('0')).toUpper(); return s; }
bool toIp(const QString &t, uint8_t out[4])            // empty = 0.0.0.0
{
    if (t.trimmed().isEmpty()) { std::memset(out, 0, 4); return true; }
    static const QRegularExpression four("^\\d{1,3}\\.\\d{1,3}\\.\\d{1,3}\\.\\d{1,3}$");
    const QHostAddress a(t.trimmed());
    if (!four.match(t.trimmed()).hasMatch() || a.protocol() != QAbstractSocket::IPv4Protocol) return false;
    const quint32 n = a.toIPv4Address();
    for (int i = 0; i < 4; i++) out[i] = uint8_t(n >> (24 - 8 * i));
    return true;
}
QLabel *muted(const QString &t) { auto *l = new QLabel(t); l->setObjectName("muted"); l->setWordWrap(true); return l; }
QLabel *words() { auto *l = new QLabel; l->setWordWrap(true); l->setTextInteractionFlags(Qt::TextSelectableByMouse); return l; }
template <class T> bool take(const Frame &f, T &t) { if (f.payload.size() < int(sizeof t)) return false; std::memcpy(&t, f.payload.constData(), sizeof t); return true; }
QTableWidget *table(const QStringList &h)
{
    auto *t = new QTableWidget(0, int(h.size()));
    t->setHorizontalHeaderLabels(h);
    t->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    t->verticalHeader()->hide();
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setMinimumHeight(130);
    return t;
}
void addRow(QTableWidget *t, const QStringList &c) { const int r = t->rowCount(); t->insertRow(r); for (int i = 0; i < c.size(); i++) t->setItem(r, i, new QTableWidgetItem(c[i])); }
}

// ================================================================ the box
NetSetup::NetSetup(QWidget *parent) : QDialog(parent)
{
    setWindowTitle(tr("Network, Wi-Fi and Bluetooth"));
    auto *v = new QVBoxLayout(this);
    tabs_ = new QTabWidget;
    tabs_->addTab(ethPage(), tr("Ethernet"));
    tabs_->addTab(wifiPage(), tr("Wi-Fi"));
    tabs_->addTab(btPage(), tr("Bluetooth"));
    v->addWidget(tabs_);
    auto *b = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(b, &QDialogButtonBox::rejected, this, &QDialog::reject);
    v->addWidget(b);
    resize(560, 560);
    connect(&poll_, &QTimer::timeout, this, &NetSetup::poll);
    setLink(nullptr);
}

void NetSetup::page(int n) { tabs_->setCurrentIndex(n); }
void NetSetup::say(QLabel *l, const QString &t, bool good) { l->setStyleSheet(good ? "color:#4CC36A;" : "color:#FFB040;"); l->setText(t); }
QString NetSetup::message() const { return (tabs_->currentIndex() == Eth ? ethMsg_ : tabs_->currentIndex() == Wifi ? wifiMsg_ : btMsg_)->text(); }

QWidget *NetSetup::ethPage()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    v->addWidget(muted(tr("The card's network jack goes into this computer or into the same gigabit switch. The picture and the fast bus capture come through it.")));
    v->addWidget(ethNow_ = words());
    auto *box = new QGroupBox(tr("Address"));
    auto *g = new QGridLayout(box);
    mode_ = new QComboBox;
    mode_->addItems({tr("Automatic (DHCP)"), tr("Fixed")});
    g->addWidget(new QLabel(tr("How")), 0, 0);
    g->addWidget(mode_, 0, 1);
    const QString nm[4] = {tr("IP address"), tr("Subnet mask"), tr("Gateway"), tr("DNS server")};
    for (int i = 0; i < 4; i++) {
        g->addWidget(new QLabel(nm[i]), 1 + i, 0);
        g->addWidget(a_[i] = new QLineEdit, 1 + i, 1);
        connect(a_[i], &QLineEdit::textEdited, this, [this] { editEth_ = true; });
    }
    connect(mode_, &QComboBox::activated, this, [this] { editEth_ = true; if (mode_->currentIndex() == 1 && a_[0]->text().isEmpty()) for (int i = 0; i < 4; i++) { const uint8_t *p = i == 0 ? net_.ip : i == 1 ? net_.mask : i == 2 ? net_.gateway : net_.dns; a_[i]->setText(none(p) ? QString() : ipText(p)); } showEth(); });
    name_ = new QLineEdit;
    name_->setMaxLength(15);
    name_->setValidator(new QRegularExpressionValidator(QRegularExpression("[A-Za-z0-9]([A-Za-z0-9-]*[A-Za-z0-9])?"), name_));
    connect(name_, &QLineEdit::textEdited, this, [this] { editEth_ = true; });
    g->addWidget(new QLabel(tr("Name")), 5, 0);
    g->addWidget(name_, 5, 1);
    ethSet_ = new QPushButton(tr("Keep in the card"));
    connect(ethSet_, &QPushButton::clicked, this, &NetSetup::sendEth);
    g->addWidget(ethSet_, 6, 1);
    v->addWidget(box);
    follow_ = new QCheckBox(tr("The Screen panel follows the card's address"));
    follow_->setChecked(QSettings().value("screen/follow", true).toBool());
    connect(follow_, &QCheckBox::toggled, this, [this](bool on) { QSettings().setValue("screen/follow", on); follow(); });
    v->addWidget(follow_);
    v->addWidget(ethMsg_ = words());
    v->addStretch(1);
    return w;
}

QWidget *NetSetup::wifiPage()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    v->addWidget(muted(tr("The ESP32 on the card joins your network (2.4 GHz only). The name and the password are kept in the ESP32. The password is never read back or written to a log. Picture and capture stay on the network cable.")));
    v->addWidget(wifiNow_ = words());
    wifiOn_ = new QCheckBox(tr("Wi-Fi on"));
    connect(wifiOn_, &QCheckBox::clicked, this, [this](bool on) { if (on && !wifi_.ssid_len) { say(wifiMsg_, tr("Choose a network first."), false); showWifi(); return; } sendWifi(on ? AOP_WO_ON : AOP_WO_OFF); });
    v->addWidget(wifiOn_);
    nets_ = table({tr("Network"), tr("Signal"), tr("Protection")});
    connect(nets_, &QTableWidget::itemSelectionChanged, this, [this] { if (const auto s = nets_->selectedItems(); !s.isEmpty()) { ssid_->setText(s[0]->text()); editWifi_ = true; pass_->clear(); pass_->setFocus(); } });
    v->addWidget(nets_);
    scan_ = new QPushButton(tr("Search for networks"));
    connect(scan_, &QPushButton::clicked, this, [this] { if (!link_) return; nets_->setRowCount(0); wifiScan_ = true; const aop_wifi_scan_t c{0, 0, 0}; link_->send(AOP_NODE_RADIO, AOP_WIFI_SCAN, &c, sizeof c); showWifi(); });
    v->addWidget(scan_);
    auto *g = new QGridLayout;
    g->addWidget(new QLabel(tr("Name")), 0, 0);
    g->addWidget(ssid_ = new QLineEdit, 0, 1, 1, 3);
    connect(ssid_, &QLineEdit::textEdited, this, [this] { editWifi_ = true; });
    g->addWidget(new QLabel(tr("Password")), 1, 0);
    pass_ = new QLineEdit;
    pass_->setEchoMode(QLineEdit::Password);
    pass_->setMaxLength(63);
    g->addWidget(pass_, 1, 1, 1, 2);
    auto *see = new QCheckBox(tr("Show"));
    connect(see, &QCheckBox::toggled, this, [this](bool on) { pass_->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password); });
    g->addWidget(see, 1, 3);
    wifiFixed_ = new QCheckBox(tr("Fixed address"));
    g->addWidget(wifiFixed_, 2, 0);
    const QString hint[4] = {tr("IP address"), tr("Subnet mask"), tr("Gateway"), tr("DNS server")};
    for (int i = 0; i < 4; i++) { w_[i] = new QLineEdit; w_[i]->setPlaceholderText(hint[i]); w_[i]->hide(); g->addWidget(w_[i], 2 + i / 2, 1 + i % 2); }
    connect(wifiFixed_, &QCheckBox::toggled, this, [this](bool on) { for (auto *e : w_) e->setVisible(on); });
    join_ = new QPushButton(tr("Join"));
    connect(join_, &QPushButton::clicked, this, [this] { sendWifi(AOP_WO_JOIN); });
    forget_ = new QPushButton(tr("Forget this network"));
    connect(forget_, &QPushButton::clicked, this, [this] { editWifi_ = false; sendWifi(AOP_WO_FORGET); });
    g->addWidget(join_, 4, 1);
    g->addWidget(forget_, 4, 2, 1, 2);
    v->addLayout(g);
    v->addWidget(wifiMsg_ = words());
    v->addStretch(1);
    return w;
}

QWidget *NetSetup::btPage()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    v->addWidget(muted(tr("A Bluetooth keyboard that types on the test PC, through the keyboard module. Only Bluetooth Low Energy keyboards work: the ESP32-C3 on the card never finds older ones.")));
    v->addWidget(btNow_ = words());
    btOn_ = new QCheckBox(tr("Bluetooth on"));
    connect(btOn_, &QCheckBox::clicked, this, [this](bool on) { sendBt(on ? AOP_BO_ON : AOP_BO_OFF); });
    v->addWidget(btOn_);
    devs_ = table({tr("Device"), tr("Signal"), tr("Kind")});
    v->addWidget(devs_);
    auto *h = new QHBoxLayout;
    search_ = new QPushButton(tr("Search (8 seconds)"));
    connect(search_, &QPushButton::clicked, this, [this] { devs_->setRowCount(0); found_.clear(); btScan_ = true; sendBt(AOP_BO_SEARCH); showBt(); });
    pair_ = new QPushButton(tr("Pair"));
    connect(pair_, &QPushButton::clicked, this, [this] { const int r = devs_->currentRow(); if (r >= 0 && r < found_.size()) sendBt(AOP_BO_PAIR, &found_[r]); else say(btMsg_, tr("Choose a keyboard in the list first."), false); });
    btForget_ = new QPushButton(tr("Forget this keyboard"));
    connect(btForget_, &QPushButton::clicked, this, [this] { sendBt(AOP_BO_FORGET); });
    h->addWidget(search_); h->addWidget(pair_); h->addWidget(btForget_);
    v->addLayout(h);
    v->addWidget(muted(tr("Put the keyboard in pairing mode before the search.")));
    key_ = words();
    key_->setStyleSheet("font-size:16pt;");
    v->addWidget(key_);
    v->addWidget(btMsg_ = words());
    v->addStretch(1);
    return w;
}

void NetSetup::setLink(Link *l)
{
    link_ = l;
    haveNet_ = haveSt_ = haveWifi_ = haveBt_ = sentEth_ = editEth_ = editWifi_ = sentWifi_ = wifiScan_ = btScan_ = false;
    radioMs_ = 0;
    net_ = {}; st_ = {}; wifi_ = {}; bt_ = {};
    found_.clear(); nets_->setRowCount(0); devs_->setRowCount(0);
    pass_->clear();
    for (auto *m : {ethMsg_, wifiMsg_, btMsg_}) m->clear();
    if (l) { poll_.start(2500); QTimer::singleShot(300, this, &NetSetup::poll); } else poll_.stop();
    showEth(); showWifi(); showBt();
    emit changed();
}

void NetSetup::poll()
{
    if (!link_) return;
    link_->send(AOP_NODE_ISA, AOP_NET_CFG);
    link_->send(AOP_NODE_RADIO, AOP_WIFI_CFG);
    link_->send(AOP_NODE_RADIO, AOP_BT_CMD);
    if (radioMs_ && nowMs() - radioMs_ > 8000) { radioMs_ = 0; haveWifi_ = haveBt_ = false; showWifi(); showBt(); emit changed(); }
}

void NetSetup::onFrame(const Frame &f)
{
    if (f.hdr.src == AOP_NODE_RADIO) radioMs_ = nowMs();
    switch (f.hdr.type) {
    case AOP_STREAM_STATUS: if (take(f, st_)) { haveSt_ = true; showEth(); if (!haveNet_) emit changed(); } break;
    case AOP_NET_STATUS:
        if (!take(f, net_)) break;
        haveNet_ = true;
        if (sentEth_ && (f.hdr.ver_flags & AOP_F_RESPONSE)) {
            sentEth_ = false;
            const QString e[] = {tr("Kept in the card."), tr("This IP address is not possible."), tr("This subnet mask is not possible."), tr("The gateway is not in the same network."), tr("The name may have letters, digits and - only."), tr("This DNS address is not possible.")};
            say(ethMsg_, e[std::min<int>(net_.err, 5)], !net_.err);
            if (!net_.err) editEth_ = false;
        }
        follow();
        showEth();
        emit changed();
        break;
    case AOP_WIFI_NET: if (take(f, wifi_)) { haveWifi_ = true; showWifi(); emit changed(); } break;
    case AOP_WIFI_AP: {
        aop_wifi_ap_t a;
        if (!wifiScan_ || !take(f, a) || !a.ssid_len) break;
        const QString n = QString::fromUtf8(a.ssid, std::min<int>(a.ssid_len, 32));
        for (int r = 0; r < nets_->rowCount(); r++) if (nets_->item(r, 0)->text() == n) return;      // the strongest comes first
        addRow(nets_, {n, tr("%1 dBm").arg(a.rssi_dbm), a.auth ? tr("password") : tr("open")});
        break;
    }
    case AOP_WIFI_SCAN_DONE: if (wifiScan_) { wifiScan_ = false; say(wifiMsg_, nets_->rowCount() ? QString() : tr("No network found."), false); showWifi(); } break;
    case AOP_BT_STATUS: if (take(f, bt_)) { bt_.name[sizeof bt_.name - 1] = 0; haveBt_ = true; showBt(); } break;
    case AOP_BT_DEVICE: {
        aop_bt_device_t d;
        if (!btScan_ || !take(f, d)) break;
        d.name[sizeof d.name - 1] = 0;
        found_.append(d);
        addRow(devs_, {d.name[0] ? QString::fromUtf8(d.name) : tr("(no name)"), tr("%1 dBm").arg(d.rssi_dbm), d.kind == AOP_BK_KEYBOARD ? tr("keyboard") : d.kind == AOP_BK_MOUSE ? tr("mouse") : tr("other")});
        if (d.kind == AOP_BK_KEYBOARD && devs_->currentRow() < 0) devs_->selectRow(devs_->rowCount() - 1);
        break;
    }
    case AOP_BT_DONE: if (btScan_) { btScan_ = false; say(btMsg_, found_.isEmpty() ? tr("Nothing found. Is the keyboard in pairing mode?") : QString(), false); showBt(); } break;
    default: break;
    }
}

// The picture comes from the card's address: with DHCP that can be another one every day
void NetSetup::follow()
{
    if (!haveNet_ || !link_ || link_->name() == "SIM" || !follow_->isChecked()) return;
    if (net_.state < AOP_NS_ASKING || net_.state == AOP_NS_NO_PHY || none(net_.ip)) return;
    const QString a = QString("%1:%2").arg(ipText(net_.ip)).arg(haveSt_ && st_.port ? st_.port : 5015);
    if (QSettings().value("screen/address").toString() == a) return;
    QSettings().setValue("screen/address", a);
    emit addressChanged();
}

bool NetSetup::good() const { return haveNet_ && (net_.state == AOP_NS_DHCP || net_.state == AOP_NS_FIXED || net_.state == AOP_NS_SELF || net_.state == AOP_NS_OLD); }
QString NetSetup::line() const
{
    if (!link_) return tr("Network: not connected");
    QString e;
    if (!haveNet_) e = haveSt_ && st_.gateware ? tr("Ethernet %1").arg(ipText(st_.ip)) : tr("Ethernet: off");
    else switch (net_.state) {
    case AOP_NS_OFF: e = tr("Ethernet: off"); break;
    case AOP_NS_NO_CABLE: e = tr("Ethernet: no cable"); break;
    case AOP_NS_SLOW: e = tr("Ethernet: needs a gigabit port"); break;
    case AOP_NS_ASKING: e = tr("Ethernet: asking for an address"); break;
    case AOP_NS_NO_PHY: e = tr("Ethernet: chip does not answer"); break;
    case AOP_NS_DHCP: e = tr("Ethernet %1 (DHCP)").arg(ipText(net_.ip)); break;
    case AOP_NS_FIXED: e = tr("Ethernet %1 (fixed)").arg(ipText(net_.ip)); break;
    case AOP_NS_SELF: e = tr("Ethernet %1 (no DHCP)").arg(ipText(net_.ip)); break;
    default: e = tr("Ethernet %1").arg(ipText(net_.ip));
    }
    if (haveWifi_ && wifi_.state == AOP_WS_JOINED) e += "   " + tr("Wi-Fi %1 (%2)").arg(ipText(wifi_.ip), wifi_.mode == AOP_NM_FIXED ? tr("fixed") : "DHCP");
    return e;
}

void NetSetup::showEth()
{
    if (!link_) ethNow_->setText(tr("Not connected."));
    else if (!haveNet_) ethNow_->setText(tr("This card can't tell its address set-up: it needs firmware 0.1.32 or later."));
    else {
        static const char *const sp[4] = {"-", "10 Mbit/s", "100 Mbit/s", "1000 Mbit/s"};
        const char *const st[] = {QT_TR_NOOP("The card's network starts together with the test PC."), QT_TR_NOOP("No cable, or the other end is off."), QT_TR_NOOP("The other end is too slow: this card needs a gigabit port."), QT_TR_NOOP("Asking the network for an address (DHCP)."),
            QT_TR_NOOP("Address from the network."), QT_TR_NOOP("Fixed address."), QT_TR_NOOP("Nobody on this network gives out addresses, so the card uses its own. That is normal with a direct cable to this computer."),
            QT_TR_NOOP("The card's FPGA design is older than version 8: no DHCP."), QT_TR_NOOP("The card's network chip does not answer.")};
        QString t = "<b>" + tr(st[std::min<int>(net_.state, 8)]) + "</b>";
        if (!none(net_.ip) && net_.state >= AOP_NS_ASKING && net_.state != AOP_NS_NO_PHY) {
            t += tr("<br>IP address <b>%1</b>, mask %2").arg(ipText(net_.ip), ipText(net_.mask));
            if (!none(net_.gateway)) t += tr(", gateway %1").arg(ipText(net_.gateway));
            if (!none(net_.dns)) t += tr(", DNS %1").arg(ipText(net_.dns));
        }
        if (net_.state == AOP_NS_DHCP) t += tr("<br>Given by %1, %2").arg(ipText(net_.server), net_.lease_s == 0xFFFFFFFFu ? tr("for ever") : tr("renewed by itself, %1 min left").arg(net_.lease_s / 60));
        if (net_.speed) t += tr("<br>Link %1").arg(sp[net_.speed & 3]);
        static const uint8_t no[6] = {};
        if (std::memcmp(net_.mac, no, 6)) t += tr("<br>Hardware address %1").arg(macText(net_.mac));
        if (haveSt_ && st_.gateware) t += tr("<br>Port %1, packets sent %2, lost by the card %3").arg(st_.port).arg(st_.datagrams).arg(st_.drops);
        ethNow_->setText(t);
        if (!editEth_) {
            mode_->setCurrentIndex(net_.cfg.mode == AOP_NM_FIXED);
            const uint8_t *p[4] = {net_.cfg.ip, net_.cfg.mask, net_.cfg.gateway, net_.cfg.dns};
            for (int i = 0; i < 4; i++) a_[i]->setText(none(p[i]) ? QString() : ipText(p[i]));
            name_->setText(QString::fromLatin1(net_.cfg.name, int(strnlen(net_.cfg.name, sizeof net_.cfg.name))));
        }
    }
    const bool on = link_ && haveNet_;
    mode_->setEnabled(on); name_->setEnabled(on); ethSet_->setEnabled(on);
    for (auto *e : a_) e->setEnabled(on && mode_->currentIndex() == 1);
}

void NetSetup::sendEth()
{
    if (!link_ || !haveNet_) return;
    aop_net_cfg_t c{};
    c.mode = mode_->currentIndex() == 1 ? AOP_NM_FIXED : AOP_NM_AUTO;
    uint8_t *p[4] = {c.ip, c.mask, c.gateway, c.dns};
    if (c.mode == AOP_NM_FIXED) for (int i = 0; i < 4; i++) if (!toIp(a_[i]->text(), p[i]) || (i < 2 && none(p[i]))) { say(ethMsg_, tr("Type %1 as four numbers, such as 192.168.1.50.").arg(i == 1 ? tr("the mask") : tr("addresses")), false); return; }
    const QByteArray n = name_->text().toLatin1();
    std::memcpy(c.name, n.constData(), std::min<size_t>(size_t(n.size()), 15));
    sentEth_ = true;
    link_->send(AOP_NODE_ISA, AOP_NET_CFG, &c, sizeof c);
}
void NetSetup::useFixed(const QString &ip, const QString &mask, const QString &gw) { page(Eth); editEth_ = true; mode_->setCurrentIndex(1); a_[0]->setText(ip); a_[1]->setText(mask); a_[2]->setText(gw); a_[3]->clear(); sendEth(); }
void NetSetup::useAutomatic() { page(Eth); editEth_ = true; mode_->setCurrentIndex(0); sendEth(); }
void NetSetup::join(const QString &name, const QString &password) { page(Wifi); editWifi_ = true; ssid_->setText(name); pass_->setText(password); sendWifi(AOP_WO_JOIN); }

void NetSetup::sendWifi(uint8_t op)
{
    if (!link_ || !haveWifi_) return;
    aop_wifi_cfg_t c{};
    c.op = op;
    if (op == AOP_WO_JOIN) {
        const QByteArray s = ssid_->text().toUtf8(), p = pass_->text().toUtf8();
        if (s.isEmpty() || s.size() > 32) { say(wifiMsg_, tr("Choose or type the name of the network."), false); return; }
        if (!p.isEmpty() && (p.size() < 8 || p.size() > 63)) { say(wifiMsg_, tr("A Wi-Fi password has 8 to 63 characters."), false); return; }
        c.ssid_len = uint8_t(s.size()); c.pass_len = uint8_t(p.size());
        std::memcpy(c.ssid, s.constData(), size_t(s.size())); std::memcpy(c.pass, p.constData(), size_t(p.size()));
        c.mode = wifiFixed_->isChecked() ? AOP_NM_FIXED : AOP_NM_AUTO;
        uint8_t *a[4] = {c.ip, c.mask, c.gateway, c.dns};
        if (c.mode == AOP_NM_FIXED) for (int i = 0; i < 4; i++) if (!toIp(w_[i]->text(), a[i]) || (i < 2 && none(a[i]))) { say(wifiMsg_, tr("Type the addresses as four numbers, such as 192.168.1.50."), false); return; }
        pass_->clear();
        editWifi_ = false;
    }
    sentWifi_ = true;
    link_->send(AOP_NODE_RADIO, AOP_WIFI_CFG, &c, sizeof c);
    std::memset(&c, 0, sizeof c);
}

void NetSetup::showWifi()
{
    const bool on = link_ && haveWifi_;
    if (!link_) wifiNow_->setText(tr("Not connected."));
    else if (!on) wifiNow_->setText(radioMs_ ? tr("The ESP32 answers, but it can't join a network: it needs firmware 0.3 or later.") : tr("No answer from an ESP32 on the card."));
    else {
        const QString id = QString::fromUtf8(wifi_.ssid, std::min<int>(wifi_.ssid_len, 32)).toHtmlEscaped();
        QString t;
        if (!wifi_.ssid_len) t = tr("<b>No network chosen.</b>");
        else if (!wifi_.on) t = tr("<b>Off.</b> Network: %1").arg(id);
        else if (wifi_.state == AOP_WS_JOINED)
            t = tr("<b>Joined %1</b><br>IP address <b>%2</b>, mask %3, gateway %4<br>Signal %5 dBm, channel %6").arg(id, ipText(wifi_.ip), ipText(wifi_.mask), ipText(wifi_.gateway)).arg(wifi_.rssi_dbm).arg(wifi_.channel);
        else if (wifi_.state == AOP_WS_JOINING) t = tr("<b>Joining %1...</b>").arg(id);
        else {
            const QString y[] = {tr("waiting"), tr("this network is not there"), tr("the password was not accepted"), tr("joined, but nobody gave an address"), tr("the network was lost"), tr("not possible")};
            t = tr("<b>Not joined to %1:</b> %2. It tries again by itself.").arg(id, y[std::min<int>(wifi_.why, 5)]);
        }
        wifiNow_->setText(t);
        if (sentWifi_) { sentWifi_ = false; say(wifiMsg_, wifi_.why == AOP_WY_BAD ? tr("The card did not take this.") : QString(), false); }
        if (!editWifi_ && !ssid_->hasFocus()) ssid_->setText(QString::fromUtf8(wifi_.ssid, std::min<int>(wifi_.ssid_len, 32)));
        pass_->setPlaceholderText(wifi_.has_pass ? tr("kept in the card") : QString());
    }
    wifiOn_->setChecked(on && wifi_.on);
    for (QWidget *w : std::initializer_list<QWidget *>{wifiOn_, ssid_, pass_, wifiFixed_, join_}) w->setEnabled(on);
    forget_->setEnabled(on && wifi_.ssid_len);
    scan_->setEnabled(on && !wifiScan_);
    scan_->setText(wifiScan_ ? tr("Searching...") : tr("Search for networks"));
}

void NetSetup::sendBt(uint8_t op, const aop_bt_device_t *d)
{
    if (!link_ || !haveBt_) return;
    aop_bt_cmd_t c{};
    c.op = op;
    if (d) { c.type = d->type; std::memcpy(c.addr, d->addr, 6); std::memcpy(c.name, d->name, sizeof c.name); }
    btMsg_->clear();
    link_->send(AOP_NODE_RADIO, AOP_BT_CMD, &c, sizeof c);
}

void NetSetup::showBt()
{
    const bool on = link_ && haveBt_;
    if (!link_) btNow_->setText(tr("Not connected."));
    else if (!on) btNow_->setText(radioMs_ ? tr("The ESP32 answers, but it has no Bluetooth: it needs firmware 0.3 or later.") : tr("No answer from an ESP32 on the card."));
    else {
        const QString n = bt_.name[0] ? QString::fromUtf8(bt_.name).toHtmlEscaped() : tr("the keyboard");
        QString t;
        switch (bt_.state) {
        case AOP_BS_OFF: t = bt_.paired ? tr("<b>Off.</b> Paired with %1.").arg(n) : tr("<b>Off.</b>"); break;
        case AOP_BS_ON: t = tr("<b>On, no keyboard paired.</b>"); break;
        case AOP_BS_SEARCHING: t = tr("<b>Searching...</b>"); break;
        case AOP_BS_WAITING: t = tr("<b>Waiting for %1.</b> Press a key on it to wake it up.").arg(n); break;
        case AOP_BS_PAIRING: t = tr("<b>Pairing with %1...</b>").arg(n); break;
        default: t = tr("<b>%1 is connected.</b>").arg(n) + (bt_.battery <= 100 ? tr(" Battery %1 %.").arg(bt_.battery) : QString());
        }
        btNow_->setText(t);
        const QString e[] = {QString(), tr("Busy, try again."), tr("It does not answer. Is it in pairing mode?"), tr("Pairing failed."), tr("That is not a keyboard this card understands."), tr("The ESP32's radio did not start.")};
        if (bt_.err) say(btMsg_, e[std::min<int>(bt_.err, 5)], false);
    }
    key_->setText(on && bt_.passkey ? tr("Type <b>%1</b> and Enter on the Bluetooth keyboard").arg(bt_.passkey % 1000000, 6, 10, QChar('0')) : QString());
    btOn_->setChecked(on && bt_.state != AOP_BS_OFF);
    btOn_->setEnabled(on);
    const bool busy = btScan_ || bt_.state == AOP_BS_SEARCHING || bt_.state == AOP_BS_PAIRING;
    search_->setEnabled(on && !busy);
    pair_->setEnabled(on && !busy && !found_.isEmpty());
    btForget_->setEnabled(on && bt_.paired);
}

// ================================================================ the panel: one line
NetPanel::NetPanel(QWidget *parent) : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    line_ = words();
    v->addWidget(line_);
    auto *b = new QPushButton(tr("Set up..."));
    connect(b, &QPushButton::clicked, this, [this] { open(); });
    v->addWidget(b, 0, Qt::AlignLeft);
    v->addStretch(1);
    box_ = new NetSetup(this);
    connect(box_, &NetSetup::changed, this, [this] { line_->setText(box_->line()); emit shortLine(box_->line(), box_->good()); });
    line_->setText(box_->line());
}
void NetPanel::open(int page) { box_->page(page); box_->poll(); box_->show(); box_->raise(); box_->activateWindow(); }
