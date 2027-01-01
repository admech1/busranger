#include "radiopanel.h"
#include "aop_kbd.h"
#include "keylayout.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QEventLoop>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QSplitter>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {
qint64 nowMs() { return QDateTime::currentMSecsSinceEpoch(); }
QString hex(const uint8_t *p, int n)
{
    QStringList l;
    for (int i = 0; i < n; i++) l << QString("%1").arg(p[i], 2, 16, QChar('0')).toUpper();
    return l.join(' ');
}
bool charKey(QChar ch, uint8_t &mods, uint8_t &usage) { return kl::key(kl::testPc(), ch, mods, usage); }
}

// ================================================================ key capture
KeyPad::KeyPad(QWidget *parent) : QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_InputMethodEnabled, false);
    setMinimumHeight(90);
}

bool RadioPanel::canType(QChar c, uint8_t *mods, uint8_t *usage)
{
    uint8_t m = 0, u = 0;
    const bool ok = charKey(c, m, u);
    if (mods) *mods = m;
    if (usage) *usage = u;
    return ok;
}

uint8_t KeyPad::usageOf(quint32 sc)
{
    static const QMap<quint32, uint8_t> m = [] {
        QMap<quint32, uint8_t> r;
        uint8_t b[8];
        for (int u = 4; u < 256; u++) {
            if (u == 0x46 || u == 0x48) continue;
            const size_t n = aop_kbd_code(1, uint8_t(u), 1, b);
            const quint32 k = n == 2 ? 0x100u | b[1] : n == 1 ? b[0] : 0;
            if (k && !r.contains(k)) r[k] = uint8_t(u);
        }
        r[0x45] = 0x48; r[0x145] = 0x53;    // Windows: Pause has no extended bit, Num Lock has one
        r[0x146] = 0x48;                    // Ctrl + Pause
        r[0x137] = r[0x54] = 0x46;          // Print Screen, with Alt
        return r;
    }();
    return m.value(sc, 0);                  // 0x21D (the Ctrl that Windows adds to AltGr) is not in the table on purpose
}

void KeyPad::setActive(bool on)
{
    if (on == active_) return;
    active_ = on;
    if (on) setFocus(Qt::OtherFocusReason);
    else for (uint8_t u : std::exchange(down_, {})) emit key(u, false);
    update();
    emit activeChanged(on);
}

bool KeyPad::event(QEvent *e)
{
    const auto t = e->type();
    if (t == QEvent::MouseButtonPress) { setActive(true); e->accept(); return true; }
    if (t == QEvent::FocusOut || t == QEvent::WindowDeactivate) setActive(false);   // never leave a key down
    if (active_ && (t == QEvent::ShortcutOverride || t == QEvent::KeyPress || t == QEvent::KeyRelease)) {
        auto *k = static_cast<QKeyEvent *>(e);
        const uint8_t u = usageOf(k->nativeScanCode());
        if (u == 0x29 && !escToPc_) { if (t == QEvent::ShortcutOverride) e->ignore(); else e->accept(); return true; }   // Esc = E-STOP
        if (letGo_ && u == letGo_) { e->accept(); if (t == QEvent::KeyRelease) setActive(false); return true; }
        e->accept();                        // keeps Tab, Alt+letter and the app's shortcuts away from the app
        if (t == QEvent::ShortcutOverride || k->isAutoRepeat() || !u) return true;
        if (t == QEvent::KeyPress) {
            if (!down_.contains(u)) { down_ << u; emit key(u, true); }
        } else {
            if (!down_.contains(u)) emit key(u, true);   // Print Screen: Windows only reports the release
            down_.removeAll(u);
            emit key(u, false);
        }
        return true;
    }
    return QWidget::event(e);
}

void KeyPad::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setPen(QPen(active_ ? QColor(0x4C, 0xC3, 0x6A) : QColor(0x3A, 0x3F, 0x47), active_ ? 2 : 1));
    p.setBrush(active_ ? QColor(0x1E, 0x33, 0x25) : QColor(0x14, 0x16, 0x1A));
    p.drawRoundedRect(rect().adjusted(2, 2, -2, -2), 6, 6);
    p.setPen(QColor(0xE6, 0xE8, 0xEB));
    p.drawText(rect().adjusted(10, 6, -10, -6), Qt::AlignCenter | Qt::TextWordWrap,
               !active_ ? tr("Click here, then type")
                        : escToPc_ ? tr("Typing goes to the machine under test, Esc included.\nClick anywhere else to stop. E-STOP: red button only.")
                                   : tr("Typing goes to the machine under test.\nClick anywhere else to stop. Esc is still E-STOP."));
}

// ================================================================ panel
RadioPanel::RadioPanel(QWidget *parent) : QWidget(parent)
{
    auto *top = new QHBoxLayout(this);
    auto *split = new QSplitter;
    top->addWidget(split);

    auto *l = new QWidget;
    auto *lv = new QVBoxLayout(l);
    lv->setContentsMargins(0, 0, 6, 0);
    lv->addWidget(new QLabel(tr("<b>Wi-Fi</b> (ESP32-C3 on the card)")));
    wifi_ = new QLabel;
    wifi_->setWordWrap(true);
    lv->addWidget(wifi_);
    scanBtn_ = new QPushButton(tr("Scan networks"));
    lv->addWidget(scanBtn_);
    nets_ = new QTableWidget(0, 4);
    nets_->setHorizontalHeaderLabels({tr("Network"), tr("dBm"), tr("Channel"), tr("Security")});
    nets_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    nets_->verticalHeader()->hide();
    nets_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    lv->addWidget(nets_, 1);
    split->addWidget(l);

    auto *r = new QWidget;
    auto *rv = new QVBoxLayout(r);
    rv->setContentsMargins(6, 0, 0, 0);
    rv->addWidget(new QLabel(tr("<b>Keyboard for the machine under test</b>")));
    auto *g = new QGridLayout;
    mode_ = new QComboBox;
    mode_->addItem(tr("Test: show the scan codes only"), int(AOP_KBD_TEST));
    mode_->addItem(tr("Keyboard adapter"), int(AOP_KBD_ADAPTER));
    set_ = new QComboBox;
    set_->addItem(tr("Finds out by itself"), 0);
    set_->setToolTip(tr("The keyboard module looks which kind of port the PC has. Choose AT or XT only if that goes wrong."));
    set_->addItem(tr("AT / PS/2 (set 2)"), 2);
    set_->addItem(tr("XT (set 1)"), 1);
    esc_ = new QCheckBox(tr("Esc goes to the machine (E-STOP by the red button only)"));   // off at every start
    g->addWidget(new QLabel(tr("Send to")), 0, 0);
    g->addWidget(mode_, 0, 1);
    g->addWidget(new QLabel(tr("Keyboard type")), 0, 2);
    g->addWidget(set_, 0, 3);
    g->addWidget(esc_, 1, 0, 1, 4);
    g->setColumnStretch(1, 1);
    g->setColumnStretch(3, 1);
    rv->addLayout(g);
    pad_ = new KeyPad;
    rv->addWidget(pad_);
    auto *b = new QHBoxLayout;
    const struct { const char *t; uint8_t m, u; } keys[] = {{"Ctrl+Alt+Del", 5, 0x4C}, {"Esc", 0, 0x29}, {"Del", 0, 0x4C},
        {"F1", 0, 0x3A}, {"F2", 0, 0x3B}, {"Print Screen", 0, 0x46}, {"Pause", 0, 0x48}};
    for (const auto &k : keys) {
        auto *btn = new QPushButton(k.t);
        btn->setFocusPolicy(Qt::NoFocus);   // the pad keeps the keyboard
        connect(btn, &QPushButton::clicked, this, [this, k] { tap(k.m, k.u); });
        b->addWidget(btn);
    }
    rv->addLayout(b);
    auto *tl = new QHBoxLayout;
    text_ = new QLineEdit;
    text_->setPlaceholderText(tr("Text to type"));
    auto *typ = new QPushButton(tr("Type it"));
    auto *typEnter = new QPushButton(tr("Type it + Enter"));
    tl->addWidget(text_, 1);
    tl->addWidget(typ);
    tl->addWidget(typEnter);
    rv->addLayout(tl);
    connect(typ, &QPushButton::clicked, this, [this] { typeText(text_->text()); });
    connect(typEnter, &QPushButton::clicked, this, [this] { typeText(text_->text() + "\n"); });
    kbd_ = new QLabel(" ");
    kbd_->setWordWrap(true);
    rv->addWidget(kbd_);
    log_ = new QPlainTextEdit;
    log_->setReadOnly(true);
    log_->setFont(QFont("Consolas", 9));
    log_->setMaximumBlockCount(2000);
    rv->addWidget(log_, 1);
    split->addWidget(r);
    split->setStretchFactor(0, 2);
    split->setStretchFactor(1, 3);

    QSettings s;
    set_->setCurrentIndex(std::max(0, set_->findData(s.value("kbd/set", 0).toInt())));
    connect(set_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this] { stopKeys(); QSettings().setValue("kbd/set", set_->currentData().toInt()); });
    connect(mode_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { stopKeys(); kbd_->setText(" "); });
    connect(esc_, &QCheckBox::toggled, this, [this](bool on) { pad_->setEscToPc(on); pad_->update(); });
    connect(pad_, &KeyPad::key, this, &RadioPanel::keyEvent);
    connect(pad_, &KeyPad::activeChanged, this, [this](bool on) { if (on && !link_) kbd_->setText(tr("Not connected - connect to the card first.")); });
    connect(scanBtn_, &QPushButton::clicked, this, [this] {
        if (!link_) return;
        nets_->setRowCount(0);
        scanning_ = true;
        scanMs_ = nowMs();
        link_->send(AOP_NODE_RADIO, AOP_WIFI_SCAN);
        showWifi();
    });
    connect(&poll_, &QTimer::timeout, this, &RadioPanel::poll);
    connect(&pump_, &QTimer::timeout, this, &RadioPanel::pump);
    connect(&keep_, &QTimer::timeout, this, [this] {
        const int m = mode_->currentData().toInt();   // also with no key down while typing, so the adapter link stays up
        if (q_.isEmpty() && (last_.mods || !last_.keys.isEmpty() || (m == AOP_KBD_ADAPTER && (pad_->active() || remote_)))) sendReport(last_, uint8_t(m));
    });
    pump_.setInterval(20);
    keep_.setInterval(300);
    showWifi();
}

void RadioPanel::setLink(Link *l)
{
    link_ = l;
    poll_.stop(); pump_.stop(); keep_.stop();
    q_.clear();
    held_ = last_ = Rep();
    phys_ = 0;
    as_.clear();
    linkOn_ = scanning_ = false;
    seenMs_ = statusMs_ = 0;
    scanCount_ = -1;
    fw_.clear();
    st_ = {};
    unanswered_ = 0;
    old_ = false;
    pad_->setActive(false);
    if (l) {
        poll_.start(2000);
        keep_.start();
        QTimer::singleShot(200, this, &RadioPanel::poll);
    }
    showWifi();
}

void RadioPanel::poll()
{
    if (!link_) return;
    if (fw_.isEmpty()) link_->send(AOP_NODE_RADIO, AOP_DEVICE_INFO);
    link_->send(AOP_NODE_RADIO, AOP_WIFI_STATUS);
    if (!statusMs_) link_->send(AOP_NODE_RADIO, AOP_PING);   // firmware 0.1.0 knows no WIFI_STATUS
    if (scanning_ && nowMs() - scanMs_ > 25000) scanning_ = false;
    if (seenMs_ && nowMs() - seenMs_ > 7000) { fw_.clear(); statusMs_ = 0; }   // gone, or restarted with other firmware
    showWifi();
}

void RadioPanel::showWifi()
{
    const bool up = link_ && seenMs_ && nowMs() - seenMs_ <= 7000;
    scanBtn_->setEnabled(up && !scanning_);
    if (!link_) { wifi_->setText(tr("Not connected.")); emit chip(tr("WiFi -"), "off"); return; }
    if (!up) { wifi_->setText(tr("No answer from an ESP32 on the card.")); emit chip(tr("WiFi none"), "off"); return; }
    const int st = scanning_ ? int(AOP_WS_SCANNING) : int(st_.state);
    QString s = tr("ESP32-C3 firmware %1<br>").arg(fw_.isEmpty() ? "?" : fw_), c;
    const char *lvl = "ok";
    switch (st) {
    case AOP_WS_SCANNING: s += tr("Scanning..."); c = tr("WiFi scan"); lvl = "warn"; break;
    case AOP_WS_KBD_LINK: s += tr("On, channel %1: link to the keyboard adapter").arg(st_.channel); c = tr("WiFi keyboard"); break;
    case AOP_WS_JOINING: s += tr("Joining %1...").arg(QString::fromUtf8(st_.ssid, std::min<int>(st_.ssid_len, 32)).toHtmlEscaped()); c = tr("WiFi joining"); lvl = "warn"; break;
    case AOP_WS_JOINED:
        s += tr("Joined %1, %2 dBm, %3.%4.%5.%6").arg(QString::fromUtf8(st_.ssid, std::min<int>(st_.ssid_len, 32)).toHtmlEscaped())
                 .arg(st_.rssi_dbm).arg(st_.ip[0]).arg(st_.ip[1]).arg(st_.ip[2]).arg(st_.ip[3]);
        c = tr("WiFi %1 dBm").arg(st_.rssi_dbm);
        break;
    default: s += statusMs_ ? tr("Ready, Wi-Fi off. Join a network in the Network panel, Set up.")
                            : tr("Ready. This firmware does not report its Wi-Fi state (needs 0.2.0)."); c = tr("WiFi ready");
    }
    if (scanCount_ >= 0) s += tr("<br>Last scan: %1 networks").arg(scanCount_);
    if (statusMs_) s += tr("<br>Running for %1 min, %2 KB memory free").arg(st_.uptime_s / 60).arg(st_.free_heap / 1024);
    wifi_->setText(s);
    emit chip(c, lvl);
}

void RadioPanel::onFrame(const Frame &f)
{
    seenMs_ = nowMs();
    const char *p = f.payload.constData();
    const int n = int(f.payload.size());
    switch (f.hdr.type) {
    case AOP_DEVICE_INFO: {
        aop_device_info_t d;
        if (n < int(sizeof d)) break;
        std::memcpy(&d, p, sizeof d);
        fw_ = QString("%1.%2.%3").arg(d.fw_major).arg(d.fw_minor).arg(d.fw_patch);
        showWifi();
        break;
    }
    case AOP_WIFI_STATUS:
        if (n < int(sizeof st_)) break;
        std::memcpy(&st_, p, sizeof st_);
        statusMs_ = nowMs();
        if (st_.last_scan_count != 0xFFFF) scanCount_ = st_.last_scan_count;
        showWifi();
        break;
    case AOP_WIFI_AP: {
        aop_wifi_ap_t a;
        if (n < int(sizeof a) || !scanning_) break;      // the set-up box searches too
        std::memcpy(&a, p, sizeof a);
        static const char *const auth[] = {"open", "WEP", "WPA", "WPA2", "WPA/WPA2", "WPA2 Enterprise", "WPA3", "WPA2/WPA3", "WAPI", "OWE"};
        const QString name = a.ssid_len ? QString::fromUtf8(a.ssid, std::min<int>(a.ssid_len, 32)) : tr("(hidden)");
        const int r = nets_->rowCount();
        nets_->insertRow(r);
        const QStringList c{name, QString::number(a.rssi_dbm), QString::number(a.channel), a.auth < 10 ? QString(auth[a.auth]) : QString::number(a.auth)};
        for (int i = 0; i < 4; i++) nets_->setItem(r, i, new QTableWidgetItem(c[i]));
        break;
    }
    case AOP_WIFI_SCAN_DONE: {
        aop_wifi_scan_done_t d;
        if (n < int(sizeof d)) break;
        std::memcpy(&d, p, sizeof d);
        if (d.status == AOP_WSS_BUSY) break;
        scanning_ = false;
        if (d.status == AOP_WSS_OK) scanCount_ = d.count;
        else note(tr("Wi-Fi scan failed"));
        showWifi();
        break;
    }
    case AOP_KBD_STATUS: {
        aop_kbd_status_t s;
        if (n < int(sizeof s)) break;
        std::memcpy(&s, p, sizeof s);
        unanswered_ = 0;
        const bool tells = s.link == AOP_KL_DELIVERED && (s.leds & 0xF8);         // module firmware 0.2 or later
        const QString port = s.leds >> 6 == 1 ? tr(" (XT keyboard port)") : s.leds >> 6 == 2 ? tr(" (AT or PS/2 keyboard port)") : QString();
        const QString no = !tells ? QString() : s.leds & 0x20 ? tr("The keyboard module says that the test PC is off")
                         : !(s.leds & 8) ? (s.leds & 0x10 ? tr("The real keyboard has the test PC now") : tr("The keyboard module is not working as the PC's keyboard yet")) : QString();
        if (remote_) emit keyboardState(!no.isEmpty() ? no : s.link == AOP_KL_DELIVERED ? tr("Typing on the test PC") + port : s.link == AOP_KL_NO_ADAPTER ? tr("Keyboard module not found: keys go nowhere") : s.link == AOP_KL_FAILED ? tr("Key not delivered") : QString(), s.link == AOP_KL_DELIVERED && no.isEmpty());
        const QString leds = QString("%1%2%3").arg(s.leds & 2 ? " Num" : "", s.leds & 4 ? " Caps" : "", s.leds & 1 ? " Scroll" : "");
        switch (s.link) {
        case AOP_KL_TEST: kbd_->setText(tr("Test mode: codes come back from the ESP32, nothing reaches the machine.")); break;
        case AOP_KL_NO_ADAPTER: kbd_->setText(tr("<span style='color:#FFB040'>No keyboard adapter heard - keys go nowhere.</span>")); break;
        case AOP_KL_DELIVERED: kbd_->setText(tr("Adapter %1, %2 dBm, lock lights:%3").arg(hex(s.adapter, 6).replace(' ', ':')).arg(s.rssi_dbm).arg(leds.isEmpty() ? tr(" off") : leds) + port + (no.isEmpty() ? QString() : "<br><span style='color:#FFB040'>" + no + "</span>")); break;
        case AOP_KL_FAILED: kbd_->setText(tr("<span style='color:#FF6060'>Key not delivered to the adapter.</span>")); break;
        default: break;
        }
        if (s.ncodes) note(tr("scan codes: %1").arg(hex(s.codes, std::min<int>(s.ncodes, sizeof s.codes))));
        break;
    }
    default: break;
    }
}

void RadioPanel::keyEvent(uint8_t u, bool down)
{
    const kl::Layout from = kl::mine(), to = kl::testPc();
    if (u >= 0xE0) phys_ = uint8_t(down ? phys_ | (1 << (u - 0xE0)) : phys_ & ~(1 << (u - 0xE0)));
    else if (!down) { held_.keys.removeAll(as_.value(u, u)); as_.remove(u); }
    else if (!as_.contains(u) && held_.keys.size() < int(AOP_KBD_KEYS)) {
        uint8_t k = u, m = phys_;
        if (from != to) {                              // the key that gives the same character on the test PC
            const bool shift = phys_ & 0x22, gr = phys_ & 0x40, combo = phys_ & 0x15;      // with Ctrl or Alt only the letter counts
            const QChar c = kl::character(from, u, shift && !combo, gr && !combo);
            uint8_t cm = 0;
            if (!c.isNull()) {
                if (!kl::key(to, c, cm, k)) { note(tr("not on the test PC's keyboard, left out: %1").arg(c)); return; }
                m = combo ? phys_ : uint8_t((phys_ & ~0x62) | cm);
            }
        }
        as_[u] = k;
        if (m != held_.mods) { held_.mods = m; push(held_); }     // Shift first, then the key
        if (!held_.keys.contains(k)) held_.keys << k;
        held_.mods = m;
        push(held_);
        return;
    }
    if (from == to || held_.keys.isEmpty()) held_.mods = from == to ? phys_ : uint8_t(phys_ & (to == kl::US ? ~0x40 : ~0));
    push(held_);
}

void RadioPanel::remoteActive(bool on)
{
    remote_ = on;
    if (on) old_ = false;                              // it may only have been starting
    if (on) mode_->setCurrentIndex(mode_->findData(int(AOP_KBD_ADAPTER)));
}
void RadioPanel::remoteTap(uint8_t mods, uint8_t usage)
{
    if (!remote_) mode_->setCurrentIndex(mode_->findData(int(AOP_KBD_ADAPTER)));
    tap(mods, usage);
}
void RadioPanel::remoteText(const QString &t)
{
    if (!remote_) mode_->setCurrentIndex(mode_->findData(int(AOP_KBD_ADAPTER)));
    typeText(t);
}
void RadioPanel::remoteKey(uint8_t usage, bool down) { keyEvent(usage, down); }

void RadioPanel::tap(uint8_t mods, uint8_t usage)
{
    if (!link_) { kbd_->setText(tr("Not connected - connect to the card first.")); return; }
    for (int i = 0, m = 0; i < 8; i++)   // modifiers one after the other, then the key
        if (mods >> i & 1) push({uint8_t(m |= 1 << i), {}});
    push({mods, {usage}});
    push(held_);
}

void RadioPanel::typeText(const QString &t)
{
    QString bad;
    for (const QChar c : t) {
        uint8_t m, u;
        if (charKey(c, m, u)) tap(m, u); else bad += c;
    }
    if (!bad.isEmpty()) note(tr("not on the test PC's keyboard, left out: %1").arg(bad));
}

void RadioPanel::push(const Rep &r)
{
    if (!link_) return;
    q_.enqueue(r);
    if (!pump_.isActive()) { pump_.start(); pump(); }
}

void RadioPanel::pump()   // one state every 20 ms, so a short tap is never swallowed
{
    if (q_.isEmpty()) { pump_.stop(); return; }
    last_ = q_.dequeue();
    sendReport(last_, uint8_t(mode_->currentData().toInt()));
}

void RadioPanel::sendReport(const Rep &r, uint8_t mode)
{
    if (!link_) return;
    aop_kbd_report_t k{};
    k.mode = mode;
    k.set = uint8_t(set_->currentData().toInt());
    if (!k.set && old_) k.set = 2;
    k.seq = seq_++;
    k.mods = r.mods;
    k.nkeys = uint8_t(std::min<int>(int(r.keys.size()), AOP_KBD_KEYS));
    for (int i = 0; i < k.nkeys; i++) k.keys[i] = r.keys[i];
    link_->send(AOP_NODE_RADIO, AOP_KBD_REPORT, &k, sizeof k);
    linkOn_ = mode != AOP_KBD_OFF;
    ++unanswered_;
    if (linkOn_ && !k.set && unanswered_ > 4) {
        old_ = true;
        note(tr("no answer: the ESP32 may be too old to find the PC's port out, trying AT / PS/2"));
    }
    if (linkOn_ && unanswered_ > 8) {
        if (remote_) emit keyboardState(tr("The card's ESP32 does not answer: keys go nowhere"), false);
        kbd_->setText(tr("<span style='color:#FFB040'>No answer to the keys: the ESP32 needs firmware 0.2.0, or is not there.</span>"));
    }
}

void RadioPanel::stopKeys()   // other mode or set: everything up, then off
{
    pad_->setActive(false);
    q_.clear();
    held_ = last_ = Rep();
    if (!linkOn_) return;
    for (uint8_t m : {uint8_t(AOP_KBD_ADAPTER), uint8_t(AOP_KBD_OFF)})
        sendReport(Rep(), m);
    unanswered_ = 0;
}

void RadioPanel::note(const QString &s)
{
    log_->appendPlainText(QDateTime::currentDateTime().toString("HH:mm:ss.zzz  ") + s);
}

// ================================================================ self test (CI and by hand: ATXOVP_TEST_KBD=1)
namespace {
class TapLink : public Link {
public:
    QString name() const override { return "TEST"; }
    bool open() override { return true; }
    void close() override {}
    QVector<aop_kbd_report_t> reps;
    aop_rx_t rx;
    TapLink() { aop_rx_init(&rx, [](void *c, const aop_hdr_t *h, const uint8_t *p) {
        if (h->type != AOP_KBD_REPORT || h->dst != AOP_NODE_RADIO) return;
        aop_kbd_report_t r;
        std::memcpy(&r, p, sizeof r);
        static_cast<TapLink *>(c)->reps << r;
    }, this); }
protected:
    void writeBytes(const QByteArray &b) override { aop_rx_feed(&rx, reinterpret_cast<const uint8_t *>(b.constData()), size_t(b.size())); }
};
}

int RadioPanel::selfTest()
{
    int bad = 0;
    auto check = [&bad](const char *what, bool ok) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; };
    TapLink l;
    RadioPanel w;
    w.setLink(&l);
    w.resize(900, 600);
    w.show();
    auto run = [](int ms) { QEventLoop e; QTimer::singleShot(ms, &e, &QEventLoop::quit); e.exec(); };
    auto send = [&w](QEvent::Type t, int key, quint32 sc, bool rep = false) {
        QKeyEvent e(t, key, Qt::NoModifier, sc, 0, 0, QString(), rep);
        QApplication::sendEvent(w.pad_, &e);
        return e.isAccepted();
    };
    using R = QVector<aop_kbd_report_t>;
    auto is = [](const aop_kbd_report_t &r, uint8_t m, std::initializer_list<uint8_t> k) {
        return r.mods == m && r.nkeys == k.size() && std::equal(k.begin(), k.end(), r.keys);
    };
    check("key map: A, right Ctrl, Num Lock, Pause, Print Screen, cursor up, keypad 8, unknown",
          KeyPad::usageOf(0x1E) == 0x04 && KeyPad::usageOf(0x11D) == 0xE4 && KeyPad::usageOf(0x145) == 0x53 && KeyPad::usageOf(0x45) == 0x48
          && KeyPad::usageOf(0x137) == 0x46 && KeyPad::usageOf(0x148) == 0x52 && KeyPad::usageOf(0x48) == 0x60 && KeyPad::usageOf(0x21D) == 0);
    send(QEvent::KeyPress, Qt::Key_A, 0x1E); send(QEvent::KeyRelease, Qt::Key_A, 0x1E); run(80);
    check("not capturing: nothing sent", l.reps.isEmpty());
    w.pad_->active_ = true;             // no real window focus needed here
    send(QEvent::KeyPress, Qt::Key_Shift, 0x2A); send(QEvent::KeyPress, Qt::Key_A, 0x1E); send(QEvent::KeyPress, Qt::Key_A, 0x1E, true);
    send(QEvent::KeyRelease, Qt::Key_A, 0x1E); send(QEvent::KeyRelease, Qt::Key_Shift, 0x2A); run(150);
    check("Shift+A, auto-repeat left out", l.reps.size() == 4 && is(l.reps[0], 2, {}) && is(l.reps[1], 2, {4}) && is(l.reps[2], 2, {}) && is(l.reps[3], 0, {}));
    l.reps = R();
    check("Esc stays E-STOP", !send(QEvent::ShortcutOverride, Qt::Key_Escape, 0x01));
    send(QEvent::KeyPress, Qt::Key_Escape, 0x01); send(QEvent::KeyRelease, Qt::Key_Escape, 0x01); run(60);
    check("Esc not sent", l.reps.isEmpty());
    w.esc_->setChecked(true);
    check("Esc to the machine when ticked", send(QEvent::ShortcutOverride, Qt::Key_Escape, 0x01));
    send(QEvent::KeyPress, Qt::Key_Escape, 0x01); send(QEvent::KeyRelease, Qt::Key_Escape, 0x01); run(80);
    check("Esc sent", l.reps.size() == 2 && is(l.reps[0], 0, {0x29}));
    l.reps = R();
    check("Tab and Alt+F stay in the pad", send(QEvent::ShortcutOverride, Qt::Key_Tab, 0x0F) && send(QEvent::ShortcutOverride, Qt::Key_F, 0x21));
    send(QEvent::KeyPress, Qt::Key_X, 0x2D); run(700);
    check("held key is repeated as keep-alive", l.reps.size() >= 3 && is(l.reps.last(), 0, {0x1B}));
    w.pad_->setActive(false); run(60);
    check("focus lost: key released", is(l.reps.last(), 0, {}));
    l.reps = R();
    w.tap(5, 0x4C); run(150);
    check("Ctrl+Alt+Del", l.reps.size() == 4 && is(l.reps[0], 1, {}) && is(l.reps[1], 5, {}) && is(l.reps[2], 5, {0x4C}) && is(l.reps[3], 0, {}));
    l.reps = R();
    w.typeText("dir C:\\*.*\n"); run(900);
    QString got;
    for (const auto &r : l.reps)
        for (int c = 1; c < 127 && r.nkeys; c++) { uint8_t m, u; if (charKey(QChar(c), m, u) && m == r.mods && u == r.keys[0]) got += QChar(c); }
    check("text \"dir C:\\*.*\" + Enter", got == "dir C:\\*.*\n");
    l.reps = R();
    w.set_->setCurrentIndex(w.set_->currentIndex() ? 0 : 1); run(40);
    check("keyboard type changed: released, then off", l.reps.size() == 2 && l.reps[1].mode == AOP_KBD_OFF);
    w.set_->setCurrentIndex(0); run(40);
    // the test's link never answers: first "find out", then AT
    w.setLink(&l);
    w.mode_->setCurrentIndex(w.mode_->findData(int(AOP_KBD_ADAPTER)));
    l.reps = R();
    w.typeText("abc"); run(200);
    check("the module finds the port out; no answer: AT", l.reps.size() == 6 && l.reps[0].set == 0 && l.reps[5].set == 2);
    QString said;
    bool good = false;
    connect(&w, &RadioPanel::keyboardState, &w, [&](const QString &t, bool g) { said = t; good = g; });
    w.remoteActive(true);
    const auto status = [&w](uint8_t leds) {
        aop_kbd_status_t s{};
        s.link = AOP_KL_DELIVERED; s.leds = leds;
        Frame f;
        f.hdr = {};
        f.hdr.type = AOP_KBD_STATUS; f.hdr.src = AOP_NODE_RADIO;
        f.payload = QByteArray(reinterpret_cast<const char *>(&s), sizeof s);
        w.onFrame(f);
    };
    status(0x48); check("XT port, module is the keyboard", good && said.contains("XT"));
    status(0x88); check("AT port, module is the keyboard", good && said.contains("AT"));
    status(0xA0); check("PC off", !good && said.contains("off"));
    status(0x02); check("older module: still typing", good);
    // German keyboard here, test PC in BIOS or plain DOS: the characters on the keys arrive
    const auto us = [&](std::initializer_list<quint32> down) {
        l.reps = R();
        for (quint32 k : down) send(QEvent::KeyPress, 0, k);
        for (auto k = std::rbegin(down); k != std::rend(down); ++k) send(QEvent::KeyRelease, 0, *k);
        run(200);
        for (const auto &r : l.reps) if (r.nkeys) return int(r.mods) << 8 | r.keys[0];
        return -1;
    };
    w.setLink(&l);
    w.pad_->active_ = true;
    kl::set(kl::German, kl::US);
    check("QWERTZ: Y and Z", us({0x2C}) == 0x1C && us({0x15}) == 0x1D);
    check("QWERTZ: / : \\ @ | < arrive as on a US keyboard", us({0x2A, 0x08}) == 0x38 && us({0x2A, 0x34}) == 0x233 && us({0x138, 0x0C}) == 0x31 && us({0x138, 0x10}) == 0x21F && us({0x138, 0x56}) == 0x231 && us({0x56}) == 0x236);
    check("QWERTZ: Shift is let go for / and nothing stays down", l.reps.size() >= 2 && us({0x2A, 0x08}) == 0x38 && is(l.reps[1], 0, {}) && is(l.reps.last(), 0, {}));
    check("QWERTZ: Ctrl+Z, F1 and cursor keys", us({0x1D, 0x15}) == 0x11D && us({0x3B}) == 0x3A && us({0x148}) == 0x52);
    check("QWERTZ: a-umlaut is not on a US keyboard, left out", us({0x28}) == -1);
    kl::set(kl::German, kl::German);
    check("both German: keys by their place", us({0x2C}) == 0x1D && us({0x28}) == 0x34 && us({0x138, 0x0C}) == 0x402D);
    uint8_t um = 0, uu = 0;
    check("text for a German test PC", charKey('\\', um, uu) && um == 0x40 && uu == 0x2D && charKey(QChar(0xE4), um, uu) && uu == 0x34 && charKey('z', um, uu) && uu == 0x1C);
    kl::set(kl::US, kl::US);
    w.setLink(nullptr);
    std::puts(bad ? "FAILED" : "all passed");
    std::fflush(stdout);
    return bad ? 1 : 0;
}
