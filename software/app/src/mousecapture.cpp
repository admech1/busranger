#include "mousecapture.h"
#include <QSettings>
#include <algorithm>
#include <cstring>

MouseCapture::MouseCapture(QObject *parent) : QObject(parent)
{
    speed_ = std::clamp(QSettings().value("mouse/speed", 10).toInt(), 1, 30);
    t_.setInterval(10);                                // a serial mouse reports 40 times a second: no need to be faster
    connect(&t_, &QTimer::timeout, this, &MouseCapture::send);
}

int MouseCapture::port() const { return on() ? st_.cfg.com_port & 3 : std::clamp(QSettings().value("mouse/port", 0).toInt(), 0, 3); }
void MouseCapture::setSpeed(int s) { speed_ = std::clamp(s, 1, 30); QSettings().setValue("mouse/speed", speed_); }

void MouseCapture::setLink(Link *l)
{
    link_ = l;
    have_ = false;
    st_ = {};
    x_ = y_ = b_ = 0;
    t_.stop();
    emit changed();
}

void MouseCapture::setOn(bool on, int port)            // the other slot devices keep their settings
{
    QSettings().setValue("mouse/port", port);
    if (!link_ || !have_) return;
    aop_slot_cfg_t c = st_.cfg;
    c.devices = uint8_t(on ? c.devices | AOP_SD_COM : c.devices & ~AOP_SD_COM);
    c.options = uint8_t(on ? c.options | AOP_SO_MOUSE : c.options & ~AOP_SO_MOUSE);
    if (on) { c.com_port = uint8_t(port); c.com_irq = port & 1 ? 3 : 4; }
    link_->send(AOP_NODE_ISA, AOP_SLOT_CFG, &c, sizeof c);
}

void MouseCapture::onFrame(const Frame &f)
{
    if (!link_ || f.hdr.type != AOP_SLOT_STATUS || f.payload.size() < int(sizeof st_)) return;
    std::memcpy(&st_, f.payload.constData(), sizeof st_);
    have_ = true;
    emit changed();
}

void MouseCapture::move(int dx, int dy)
{
    if (!running()) return;
    x_ += dx * speed_;
    y_ += dy * speed_;
    if (!t_.isActive()) t_.start();
}

void MouseCapture::buttons(uint8_t b)
{
    if (!running() || b == b_) return;
    send();                                            // the way there first, then the click
    b_ = b;
    const aop_mouse_t m{0, 0, b_, {}};
    link_->send(AOP_NODE_ISA, AOP_MOUSE, &m, sizeof m);
}

void MouseCapture::send()
{
    aop_mouse_t m{};
    m.dx = int16_t(std::clamp(x_ / 10, -30000, 30000));
    m.dy = int16_t(std::clamp(y_ / 10, -30000, 30000));
    m.buttons = b_;
    if (!link_ || (!m.dx && !m.dy)) { t_.stop(); return; }
    x_ -= m.dx * 10;                                   // the rest of a step waits for the next movement
    y_ -= m.dy * 10;
    link_->send(AOP_NODE_ISA, AOP_MOUSE, &m, sizeof m);
}
