#include "links.h"
#include "simulator.h"

Link::Link(QObject *parent) : QObject(parent)
{
    aop_rx_init(&rx_, &Link::onFrame, this);
}

void Link::send(uint8_t dst, uint16_t type, const void *payload, uint16_t len, uint8_t flags)
{
    QByteArray out(AOP_MAX_WIRE, 0);
    size_t n = aop_frame_build(reinterpret_cast<uint8_t *>(out.data()), flags, AOP_NODE_HOST, dst, sent_ = seq_++, type,
                               payload, len);
    if (n) {
        out.resize(int(n));
        writeBytes(out);
    }
}

void Link::feed(const QByteArray &bytes)
{
    aop_rx_feed(&rx_, reinterpret_cast<const uint8_t *>(bytes.constData()), size_t(bytes.size()));
}

void Link::onFrame(void *ctx, const aop_hdr_t *hdr, const uint8_t *payload)
{
    auto *self = static_cast<Link *>(ctx);
    Frame f{*hdr, QByteArray(reinterpret_cast<const char *>(payload), hdr->len)};
    emit self->frameReceived(f);
}

// ---------------- serial ----------------
SerialLink::SerialLink(const QString &port, QObject *parent) : Link(parent)
{
    port_.setPortName(port);
    port_.setBaudRate(2000000);   // ignored by USB CDC; matters only for a USB-UART adapter on the Cat6 link
    connect(&port_, &QSerialPort::readyRead, this, [this] { feed(port_.readAll()); });
    connect(&port_, &QSerialPort::errorOccurred, this, [this](QSerialPort::SerialPortError e) {
        if (e == QSerialPort::NoError) return;
        const QString msg = tr("%1: %2").arg(port_.portName(), port_.errorString());
        emit status(msg);
        if (!lost_ && port_.isOpen() &&
            (e == QSerialPort::ResourceError || e == QSerialPort::DeviceNotFoundError || e == QSerialPort::PermissionError)) {
            lost_ = true;
            emit connectionLost(msg);
        }
    });
}

bool SerialLink::open()
{
    lost_ = false;
    if (!port_.open(QIODevice::ReadWrite)) {
        emit status(tr("Cannot open %1: %2").arg(port_.portName(), port_.errorString()));
        return false;
    }
    port_.setDataTerminalReady(true);
    emit status(tr("Opened %1").arg(port_.portName()));
    send(AOP_NODE_BCAST, AOP_DEVICE_INFO);
    return true;
}

// ---------------- simulated ----------------
SimLink::SimLink(QObject *parent) : Link(parent), sim_(new Simulator(this))
{
    connect(sim_, &Simulator::wireOut, this, [this](const QByteArray &b) { feed(b); }, Qt::QueuedConnection);   // an answer never comes inside send(), as on a real port
}

bool SimLink::open()
{
    sim_->start();
    emit status(tr("Simulated rig running (ISA card + sense board)"));
    send(AOP_NODE_BCAST, AOP_DEVICE_INFO);
    return true;
}

void SimLink::close() { sim_->stop(); }

void SimLink::writeBytes(const QByteArray &bytes) { sim_->wireIn(bytes); }
