// Small light with a name: flashes on activity, or stays on.
#pragma once
#include <QColor>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>
#include <QWidget>
#include <functional>

class Lamp : public QWidget {
public:
    explicit Lamp(const QString &name = {}, QWidget *parent = nullptr) : QWidget(parent), name_(name)
    {
        off_.setSingleShot(true);
        connect(&off_, &QTimer::timeout, this, [this] { lit_ = false; update(); });
        setAccessibleName(name);
    }
    void flash(const QColor &c) { col_ = c; lit_ = true; off_.start(140); update(); }
    void hold(bool on, const QColor &c = QColor(0x4C, 0xC3, 0x6A)) { off_.stop(); col_ = c; lit_ = on; update(); }
    void setClick(std::function<void()> f) { click_ = std::move(f); setCursor(Qt::PointingHandCursor); }
    bool lit() const { return lit_; }
    QSize sizeHint() const override { return {20 + (name_.isEmpty() ? 0 : fontMetrics().horizontalAdvance(name_) + 8), 22}; }
    QSize minimumSizeHint() const override { return sizeHint(); }
protected:
    void mouseReleaseEvent(QMouseEvent *e) override { if (click_ && rect().contains(e->position().toPoint())) click_(); }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r(5, height() / 2.0 - 5, 10, 10);
        if (lit_) { QColor g = col_; g.setAlpha(70); p.setPen(Qt::NoPen); p.setBrush(g); p.drawEllipse(r.adjusted(-3, -3, 3, 3)); }
        p.setPen(QPen(lit_ ? col_ : QColor(0x4A, 0x4F, 0x57), 1));
        p.setBrush(lit_ ? col_ : QColor(0x23, 0x26, 0x2B));
        p.drawEllipse(r);
        p.setPen(lit_ ? QColor(0xE6, 0xE8, 0xEB) : QColor(0x8A, 0x90, 0x99));
        if (!name_.isEmpty()) p.drawText(rect().adjusted(20, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, name_);
    }
private:
    QString name_;
    QColor col_;
    std::function<void()> click_;
    bool lit_ = false;
    QTimer off_;
};
