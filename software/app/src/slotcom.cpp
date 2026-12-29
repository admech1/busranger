#include "slotcom.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QFile>
#include <QFileDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIntValidator>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>
#include <algorithm>
#include <cstring>

SlotCom::SlotCom(QWidget *parent) : QGroupBox(tr("The card as a serial port of the test PC"), parent)
{
    QSettings s;
    auto *g = new QGridLayout(this);
    on_ = new QCheckBox(tr("On, as"));
    connect(on_, &QCheckBox::clicked, this, &SlotCom::setOn);
    port_ = new QComboBox;
    port_->addItems({"COM1 (3F8, IRQ 4)", "COM2 (2F8, IRQ 3)", "COM3 (3E8, IRQ 4)", "COM4 (2E8, IRQ 3)"});
    port_->setCurrentIndex(std::clamp(s.value("com/port", 1).toInt(), 0, 3));
    port_->setToolTip(tr("Pick one that the test PC does not have already, or switch its own off (jumper or BIOS setup)"));
    connect(port_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int i) { QSettings().setValue("com/port", i); if (cfg_.devices & AOP_SD_COM && !(cfg_.options & AOP_SO_MOUSE)) config(); });
    state_ = new QLabel;
    state_->setObjectName("muted");
    state_->setWordWrap(true);
    g->addWidget(on_, 0, 0);
    g->addWidget(port_, 0, 1);
    g->addWidget(state_, 0, 2, 1, 2);
    out_ = new QPlainTextEdit;
    out_->setReadOnly(true);
    out_->setMaximumBlockCount(20000);
    out_->setMinimumHeight(70);
    QFont f("Consolas");
    f.setStyleHint(QFont::Monospace);
    out_->setFont(f);
    out_->setPlaceholderText(tr("What the test PC sends to this port"));
    g->addWidget(out_, 1, 0, 1, 4);
    auto *h = new QHBoxLayout;
    text_ = new QLineEdit;
    text_->setPlaceholderText(tr("Text to send to the test PC"));
    end_ = new QComboBox;
    end_->addItem(tr("+ Enter"), "\r");
    end_->addItem(tr("+ CR LF"), "\r\n");
    end_->addItem(tr("as it is"), "");
    send_ = new QPushButton(tr("Send"));
    file_ = new QPushButton(tr("Send file..."));
    const auto go = [this] { if (run_) { sendText(text_->text().toLatin1() + end_->currentData().toByteArray()); text_->clear(); } };
    connect(send_, &QPushButton::clicked, this, go);
    connect(text_, &QLineEdit::returnPressed, this, go);
    connect(file_, &QPushButton::clicked, this, [this] {
        const QString fn = QFileDialog::getOpenFileName(this, tr("Send a file as it is"));
        QFile f(fn);
        if (!fn.isEmpty() && f.open(QIODevice::ReadOnly)) sendText(f.read(8 << 20));
    });
    h->addWidget(text_, 1);
    h->addWidget(end_);
    h->addWidget(send_);
    h->addWidget(file_);
    g->addLayout(h, 2, 0, 1, 4);
    auto *n = new QHBoxLayout;
    net_ = new QCheckBox(tr("For PuTTY and other programs: connection type Raw, host localhost, port"));
    net_->setToolTip(tr("Only programs on this computer can connect"));
    tcp_ = new QLineEdit(s.value("com/tcp", 2300).toString());
    tcp_->setValidator(new QIntValidator(1024, 65535, tcp_));
    tcp_->setMaximumWidth(60);
    connect(net_, &QCheckBox::clicked, this, [this](bool on) { if (!setNet(on, tcp_->text().toInt())) net_->setChecked(false); });
    n->addWidget(net_);
    n->addWidget(tcp_);
    n->addStretch(1);
    g->addLayout(n, 3, 0, 1, 4);
    g->setColumnStretch(2, 1);
    pump_.setInterval(20);
    connect(&pump_, &QTimer::timeout, this, &SlotCom::pump);
    setLink(nullptr);
}

QString SlotCom::received() const { return out_->toPlainText(); }
int SlotCom::netPort() const { return srv_ ? srv_->serverPort() : 0; }

void SlotCom::setLink(Link *l)
{
    link_ = l;
    have_ = run_ = asked_ = false;
    err_ = 0;
    q_.clear();
    pump_.stop();
    show();
}

void SlotCom::show()
{
    const bool mouse = have_ && (cfg_.devices & AOP_SD_COM) && (cfg_.options & AOP_SO_MOUSE), want = have_ && (cfg_.devices & AOP_SD_COM) && !mouse;
    on_->setEnabled(have_);
    on_->setChecked(want);
    for (QWidget *w : {static_cast<QWidget *>(text_), static_cast<QWidget *>(send_), static_cast<QWidget *>(file_)}) w->setEnabled(run_);
    state_->setText(!link_ ? tr("Not connected.") : !have_ ? tr("Needs a rev 15 or later card.")
                  : mouse ? tr("The card is a mouse now. It can be a mouse or a serial port, not both.")
                  : err_ == AOP_SE_IRQ ? tr("Not possible together with the floppy drives on this card: their interrupts share a line.")
                  : err_ && err_ != AOP_SE_NO_DESIGN && want ? tr("The card refused (error %1).").arg(err_)
                  : run_ ? (q_.isEmpty() ? tr("The test PC has this port.") : tr("Sending, %1 bytes to go.").arg(q_.size())) : want ? tr("Ready: the test PC gets it when you switch it on.") : tr("Off."));
}

void SlotCom::config()                                 // the other slot devices keep their settings
{
    aop_slot_cfg_t c = cfg_;
    c.devices |= AOP_SD_COM;
    c.options = uint8_t(c.options & ~AOP_SO_MOUSE);
    c.com_port = uint8_t(port_->currentIndex());
    c.com_irq = port_->currentIndex() & 1 ? 3 : 4;
    link_->send(AOP_NODE_ISA, AOP_SLOT_CFG, &c, sizeof c);
}

void SlotCom::setOn(bool on)
{
    if (!link_ || !have_) return;
    if (on) { config(); return; }
    aop_slot_cfg_t c = cfg_;
    c.devices = uint8_t(c.devices & ~AOP_SD_COM);
    q_.clear();
    link_->send(AOP_NODE_ISA, AOP_SLOT_CFG, &c, sizeof c);
}

void SlotCom::sendText(const QByteArray &d)
{
    if (!run_ || d.isEmpty()) return;
    q_ += d;
    if (!pump_.isActive()) pump_.start();
    pump();
}

// One piece at a time: the next one waits for the card's answer, and is never larger than the room the card has told.
void SlotCom::pump()
{
    if (!link_ || !run_ || q_.isEmpty()) { pump_.stop(); return; }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now < wait_) return;
    const int n = int(std::min<qsizetype>({qsizetype(room_), 256, q_.size()}));
    const QByteArray p = QByteArray(int(sizeof(aop_slot_com_t)), 0) + q_.left(n);
    q_.remove(0, n);
    room_ = 0;
    wait_ = now + 500;
    link_->send(AOP_NODE_ISA, AOP_SLOT_COM, p.constData(), uint16_t(p.size()));
    show();
}

void SlotCom::fromPc(const QByteArray &d)
{
    for (QTcpSocket *c : std::as_const(clients_)) c->write(d);
    QString t;
    for (char ch : d) {
        const uchar u = uchar(ch);
        if (u == '\r' || u == 0) continue;
        if (u == 8) {                                  // a backspace takes the last character back
            if (!t.isEmpty()) { if (t.back() != '\n') t.chop(1); continue; }
            QTextCursor c(out_->document());
            c.movePosition(QTextCursor::End);
            if (!c.atBlockStart()) c.deletePreviousChar();
            continue;
        }
        t += u >= 32 || u == '\n' || u == '\t' ? QChar::fromLatin1(ch) : QChar('.');
    }
    out_->moveCursor(QTextCursor::End);
    out_->insertPlainText(t);
    out_->ensureCursorVisible();
}

bool SlotCom::setNet(bool on, int port)
{
    for (QTcpSocket *c : std::as_const(clients_)) c->deleteLater();
    clients_.clear();
    delete srv_;
    srv_ = nullptr;
    if (!on) return true;
    srv_ = new QTcpServer(this);
    if (!srv_->listen(QHostAddress::LocalHost, quint16(port))) { state_->setText(tr("Port %1 can't be used: %2").arg(port).arg(srv_->errorString())); delete srv_; srv_ = nullptr; return false; }
    if (port) QSettings().setValue("com/tcp", port);
    connect(srv_, &QTcpServer::newConnection, this, [this] {
        while (QTcpSocket *c = srv_->nextPendingConnection()) {
            clients_ << c;
            connect(c, &QTcpSocket::readyRead, this, [this, c] { sendText(c->readAll()); });
            connect(c, &QTcpSocket::disconnected, this, [this, c] { clients_.removeAll(c); c->deleteLater(); });
        }
    });
    return true;
}

void SlotCom::onFrame(const Frame &f)
{
    if (!link_) return;
    if (f.hdr.type == AOP_SLOT_STATUS && f.payload.size() >= int(sizeof(aop_slot_status_t))) {
        aop_slot_status_t s;
        std::memcpy(&s, f.payload.constData(), sizeof s);
        cfg_ = s.cfg;
        have_ = true;
        err_ = s.err;
        const bool was = run_;
        run_ = s.running && (s.cfg.devices & AOP_SD_COM) && !(s.cfg.options & AOP_SO_MOUSE);
        if (run_ && !was) { room_ = 0; wait_ = 0; const aop_slot_com_t c{}; link_->send(AOP_NODE_ISA, AOP_SLOT_COM, &c, sizeof c); }   // how much room is there?
        if (!run_) q_.clear();
        if ((s.cfg.devices & AOP_SD_COM) && !(s.cfg.options & AOP_SO_MOUSE) && s.cfg.com_port < 4) { port_->blockSignals(true); port_->setCurrentIndex(s.cfg.com_port); port_->blockSignals(false); }
        show();
    } else if (f.hdr.type == AOP_SLOT_COM && f.payload.size() >= int(sizeof(aop_slot_com_t))) {
        aop_slot_com_t c;
        std::memcpy(&c, f.payload.constData(), sizeof c);
        room_ = c.room;
        if (f.hdr.ver_flags & AOP_F_RESPONSE) wait_ = QDateTime::currentMSecsSinceEpoch() + (room_ ? 0 : 20);
        if (f.payload.size() > int(sizeof c)) fromPc(f.payload.mid(int(sizeof c)));
        if (!q_.isEmpty() && room_) pump();
        show();
    }
}
