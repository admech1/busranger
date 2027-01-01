// Transports carrying protocol frames: simulated rig, or a USB CDC serial port (COM port).
#pragma once
#include <QObject>
#include <QByteArray>
#include <QSerialPort>
#include "atxovp_proto.h"

struct Frame {
    aop_hdr_t  hdr;
    QByteArray payload;
};
Q_DECLARE_METATYPE(Frame)

class Link : public QObject {
    Q_OBJECT
public:
    explicit Link(QObject *parent = nullptr);
    ~Link() override = default;
    virtual QString name() const = 0;
    virtual bool open() = 0;
    virtual void close() = 0;
    virtual void flush() {}   // push queued bytes out before a close (e.g. REBOOT)
    // Build and send one frame to a node.
    void send(uint8_t dst, uint16_t type, const void *payload = nullptr, uint16_t len = 0, uint8_t flags = 0);
    uint8_t lastSeq() const { return sent_; }          // sequence number of the frame sent last: its answer has the same
    const aop_rx_t &rxStats() const { return rx_; }

signals:
    void frameReceived(const Frame &f);
    void status(const QString &text);
    void connectionLost(const QString &reason);

protected:
    virtual void writeBytes(const QByteArray &bytes) = 0;
    void feed(const QByteArray &bytes);   // raw wire bytes in

private:
    static void onFrame(void *ctx, const aop_hdr_t *hdr, const uint8_t *payload);
    aop_rx_t rx_;
    uint8_t  seq_ = 0, sent_ = 0;
};

class SerialLink : public Link {
    Q_OBJECT
public:
    explicit SerialLink(const QString &port, QObject *parent = nullptr);
    QString name() const override { return port_.portName(); }
    bool open() override;
    void close() override { port_.close(); }
    void flush() override { port_.waitForBytesWritten(300); }
protected:
    void writeBytes(const QByteArray &bytes) override { port_.write(bytes); }
private:
    QSerialPort port_;
    bool lost_ = false;
};

class Simulator;
class SimLink : public Link {
    Q_OBJECT
public:
    explicit SimLink(QObject *parent = nullptr);
    QString name() const override { return QStringLiteral("SIM"); }
    bool open() override;
    void close() override;
    Simulator *sim() const { return sim_; }
protected:
    void writeBytes(const QByteArray &bytes) override;
private:
    Simulator *sim_;
};
