#include "logicview.h"
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

LogicView::LogicView(QWidget *parent) : QWidget(parent)
{
    tr_.resize(128);
    setMouseTracking(false);
    setMinimumHeight(200);
}

void LogicView::setLanes(const QVector<Lane> &lanes)
{
    lanes_ = lanes;
    setMinimumHeight(kRulerH + int(lanes_.size()) * kLaneH + 30);
    update();
}

void LogicView::addEdge(int pin, qint64 t_ns, int level)
{
    if (pin < 0 || pin >= tr_.size()) return;
    auto &v = tr_[pin];
    if (!v.isEmpty() && v.back().second == level) return;           // not a change
    if (!v.isEmpty() && t_ns < v.back().first) t_ns = v.back().first;
    v.push_back({t_ns, quint8(level)});
    if (v.size() > 2000000) v.remove(0, 500000);                   // keep memory bounded
    latest_ = std::max(latest_, t_ns);
}

void LogicView::setLatest(qint64 t_ns)
{
    latest_ = std::max(latest_, t_ns);
    if (follow_) {
        if (spanNs_ > 0) nsPerPx_ = spanNs_ / std::max(50, width() - kNameW - 10);
        t0_ = latest_ - nsPerPx_ * (width() - kNameW - 10);
    }
    update();
}

void LogicView::clear()
{
    for (auto &v : tr_) v.clear();
    latest_ = 0;
    curA_ = curB_ = -1;
    update();
}

qint64 LogicView::earliest() const
{
    qint64 e = latest_;
    for (const auto &v : tr_) if (!v.isEmpty()) e = std::min(e, v.front().first);
    return e;
}

const QVector<QPair<qint64, quint8>> &LogicView::transitions(int pin) const { return tr_[pin]; }

void LogicView::zoomToFit()
{
    const qint64 e = earliest();
    const double span = std::max<double>(1000, double(latest_ - e));
    nsPerPx_ = span / std::max(50, width() - kNameW - 10);
    t0_ = double(e);
    follow_ = false;
    update();
}

int LogicView::level(int pin, qint64 t) const
{
    const auto &v = tr_[pin];
    auto it = std::upper_bound(v.begin(), v.end(), t, [](qint64 x, const QPair<qint64, quint8> &p) { return x < p.first; });
    if (it == v.begin()) return -1;
    return (it - 1)->second;
}

double LogicView::xOf(qint64 t) const { return kNameW + (double(t) - t0_) / nsPerPx_; }
qint64 LogicView::tOf(double x) const { return qint64(t0_ + (x - kNameW) * nsPerPx_); }

QString LogicView::fmtTime(double ns)
{
    const double a = std::abs(ns);
    if (a < 1e3) return QString("%1 ns").arg(ns, 0, 'f', 0);
    if (a < 1e6) return QString("%1 µs").arg(ns / 1e3, 0, 'f', a < 1e4 ? 3 : 1);
    if (a < 1e9) return QString("%1 ms").arg(ns / 1e6, 0, 'f', a < 1e7 ? 3 : 1);
    return QString("%1 s").arg(ns / 1e9, 0, 'f', 3);
}

void LogicView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), QColor(0x14, 0x16, 0x1A));
    const int plotW = width() - kNameW;
    const qint64 t1 = tOf(width());
    QFont small = font();
    if (small.pointSizeF() > 0) small.setPointSizeF(small.pointSizeF() * 0.85);
    else small.setPixelSize(std::max(9, small.pixelSize() * 85 / 100));
    p.setFont(small);

    // ruler with nice steps
    const double target = nsPerPx_ * 110;
    double step = std::pow(10.0, std::floor(std::log10(std::max(1.0, target))));
    for (double m : {1.0, 2.0, 5.0, 10.0}) if (step * m >= target) { step *= m; break; }
    p.fillRect(QRect(0, 0, width(), kRulerH), QColor(0x1F, 0x22, 0x27));
    for (double t = std::floor(t0_ / step) * step; t < t1; t += step) {
        const double x = xOf(qint64(t));
        if (x < kNameW) continue;
        p.setPen(QColor(0x2C, 0x30, 0x36));
        p.drawLine(QPointF(x, kRulerH), QPointF(x, height()));
        p.setPen(QColor(0x8A, 0x90, 0x99));
        // label relative to the first sample, with enough decimals to resolve the grid step
        const double rel = t - (latest_ ? double(earliest()) : 0);
        const double unit = step >= 1e9 ? 1e9 : step >= 1e6 ? 1e6 : step >= 1e3 ? 1e3 : 1;
        const char *un = unit == 1e9 ? "s" : unit == 1e6 ? "ms" : unit == 1e3 ? "µs" : "ns";
        const int dec = std::max(0, int(std::ceil(-std::log10(step / unit) + 1e-9)));
        p.drawText(QPointF(x + 3, 16), QString("%1 %2").arg(rel / unit, 0, 'f', dec).arg(un));
    }

    // lanes
    for (int li = 0; li < lanes_.size(); li++) {
        const Lane &ln = lanes_[li];
        const int y0 = kRulerH + li * kLaneH + 4, yHi = y0 + 3, yLo = y0 + kLaneH - 7;
        p.setPen(li % 2 ? QColor(0x1A, 0x1D, 0x21) : QColor(0x17, 0x19, 0x1D));
        p.fillRect(QRect(0, y0 - 2, width(), kLaneH), li % 2 ? QColor(0x18, 0x1B, 0x1F) : QColor(0x14, 0x16, 0x1A));
        p.setPen(ln.color);
        p.drawText(QRect(6, y0 - 2, kNameW - 10, kLaneH), Qt::AlignVCenter | Qt::AlignLeft, ln.name);
        p.save();
        p.setClipRect(QRect(kNameW, kRulerH, plotW, height()));
        if (ln.pins.size() == 1) {
            const auto &v = tr_[ln.pins[0]];
            if (v.isEmpty()) { p.restore(); continue; }
            auto it = std::upper_bound(v.begin(), v.end(), qint64(t0_),
                                       [](qint64 x, const QPair<qint64, quint8> &q) { return x < q.first; });
            int lvl = it == v.begin() ? -1 : (it - 1)->second;
            double x = kNameW;
            int lastPx = -1, busyCount = 0;
            p.setPen(QPen(ln.color, 1.4));
            for (; it != v.end() && it->first <= t1; ++it) {
                const double nx = xOf(it->first);
                const int px = int(nx);
                if (px == lastPx) {
                    if (++busyCount == 1) p.drawLine(QPointF(nx, yHi), QPointF(nx, yLo));   // many edges in one px
                } else {
                    busyCount = 0;
                    if (lvl >= 0) p.drawLine(QPointF(x, lvl ? yHi : yLo), QPointF(nx, lvl ? yHi : yLo));
                    p.drawLine(QPointF(nx, yHi), QPointF(nx, yLo));
                }
                lastPx = px;
                x = nx;
                lvl = it->second;
            }
            const double xe = std::min<double>(xOf(latest_), width());
            if (lvl >= 0 && xe > x) p.drawLine(QPointF(x, lvl ? yHi : yLo), QPointF(xe, lvl ? yHi : yLo));
        } else {
            // bus lane: merge member transitions in view, draw value boxes in hex
            QVector<qint64> ts;
            for (int pin : ln.pins) {
                const auto &v = tr_[pin];
                auto it = std::upper_bound(v.begin(), v.end(), qint64(t0_),
                                           [](qint64 x, const QPair<qint64, quint8> &q) { return x < q.first; });
                for (; it != v.end() && it->first <= t1; ++it) ts << it->first;
                if (ts.size() > 20000) break;
            }
            std::sort(ts.begin(), ts.end());
            ts.erase(std::unique(ts.begin(), ts.end()), ts.end());
            ts.prepend(qint64(t0_));
            ts.append(std::min<qint64>(latest_, t1));
            const int digits = (int(ln.pins.size()) + 3) / 4;
            p.setPen(QPen(ln.color, 1.2));
            double lastX = -1e9;
            for (int k = 0; k + 1 < ts.size(); k++) {
                const double xa = std::max<double>(kNameW, xOf(ts[k])), xb = xOf(ts[k + 1]);
                if (xb - xa < 1.0 && xa - lastX < 1.0) continue;
                lastX = xa;
                int val = 0;
                bool known = true;
                for (int b = 0; b < ln.pins.size(); b++) {
                    const int l = level(ln.pins[b], ts[k]);
                    if (l < 0) { known = false; break; }
                    val |= l << b;
                }
                if (!known) continue;
                QPolygonF poly;
                const double ym = (yHi + yLo) / 2.0, sl = std::min(3.0, (xb - xa) / 2);
                poly << QPointF(xa, ym) << QPointF(xa + sl, yHi) << QPointF(xb - sl, yHi) << QPointF(xb, ym)
                     << QPointF(xb - sl, yLo) << QPointF(xa + sl, yLo) << QPointF(xa, ym);
                p.drawPolyline(poly);
                const QString txt = QString("%1").arg(val, digits, 16, QChar('0')).toUpper();
                if (xb - xa > p.fontMetrics().horizontalAdvance(txt) + 8)
                    p.drawText(QRectF(xa, yHi, xb - xa, yLo - yHi), Qt::AlignCenter, txt);
            }
        }
        p.restore();
    }

    // cursors
    auto drawCursor = [&](qint64 t, const QColor &c, const char *label) {
        if (t < 0) return;
        const double x = xOf(t);
        if (x < kNameW || x > width()) return;
        p.setPen(QPen(c, 1, Qt::DashLine));
        p.drawLine(QPointF(x, kRulerH), QPointF(x, height()));
        p.setPen(c);
        p.drawText(QPointF(x + 3, kRulerH + 12), label);
    };
    drawCursor(mark_, QColor(0xFF, 0x5C, 0x5C), "T");
    drawCursor(curA_, QColor(0x4D, 0xA3, 0xFF), "A");
    drawCursor(curB_, QColor(0xFF, 0xC9, 0x4D), "B");
    if (curA_ >= 0 && curB_ >= 0) {
        const double d = double(curB_ - curA_);
        p.setPen(Qt::white);
        p.drawText(QRect(kNameW, height() - 20, plotW - 8, 18), Qt::AlignRight,
                   QString("Δt = %1   (%2)").arg(fmtTime(d)).arg(d != 0 ? QString("%1 kHz").arg(1e6 / std::abs(d), 0, 'f', 3) : "-"));
    }
    p.setPen(QColor(0x8A, 0x90, 0x99));
    p.drawText(QRect(4, height() - 20, kNameW + 300, 18), Qt::AlignLeft,
               QString("%1/div   wheel zoom · drag pan · L/R click cursors").arg(fmtTime(step)));
}

void LogicView::wheelEvent(QWheelEvent *e)
{
    const double x = e->position().x();
    const qint64 tAt = tOf(x);
    const double f = e->angleDelta().y() > 0 ? 0.8 : 1.25;
    nsPerPx_ = std::clamp(nsPerPx_ * f, 0.05, 5e8);
    t0_ = double(tAt) - (x - kNameW) * nsPerPx_;
    follow_ = false;
    update();
}

void LogicView::mousePressEvent(QMouseEvent *e)
{
    dragX_ = int(e->position().x());
    dragT0_ = t0_;
    dragged_ = false;
}

void LogicView::mouseMoveEvent(QMouseEvent *e)
{
    if (dragX_ < 0) return;
    const int dx = int(e->position().x()) - dragX_;
    if (std::abs(dx) > 3) dragged_ = true;
    if (dragged_) {
        t0_ = dragT0_ - dx * nsPerPx_;
        follow_ = false;
        update();
    }
}

void LogicView::mouseReleaseEvent(QMouseEvent *e)
{
    if (!dragged_ && e->position().x() > kNameW) {
        const qint64 t = tOf(e->position().x());
        if (e->button() == Qt::RightButton) curB_ = t; else curA_ = t;
        emit cursorsChanged(curA_, curB_);
        update();
    }
    dragX_ = -1;
}
