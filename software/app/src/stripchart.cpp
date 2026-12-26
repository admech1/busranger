#include "stripchart.h"
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

StripChart::StripChart(const QString &title, const QString &unit, QWidget *parent)
    : QWidget(parent), title_(title), unit_(unit)
{
    setMinimumHeight(120);
}

int StripChart::addTrace(const QString &name, const QColor &color)
{
    traces_.push_back({name, color, {}});
    return traces_.size() - 1;
}

void StripChart::clear()
{
    for (auto &t : traces_) t.pts.clear();
    update();
}

void StripChart::addPoint(int trace, double t_s, double value)
{
    auto &pts = traces_[trace].pts;
    pts.push_back({t_s, value});
    latest_ = std::max(latest_, t_s);
    while (!pts.isEmpty() && pts.front().x() < latest_ - window_ - 1.0)
        pts.pop_front();
    update();
}

void StripChart::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QPalette pal = palette();
    p.fillRect(rect(), pal.base());
    const QRectF plot = QRectF(rect()).adjusted(52, 20, -8, -18);
    p.setPen(pal.color(QPalette::Mid));
    p.drawRect(plot);

    double lo = lo_, hi = hi_;
    if (autoRange_) {
        lo = 1e300; hi = -1e300;
        for (const auto &t : traces_)
            for (const auto &pt : t.pts) { lo = std::min(lo, pt.y()); hi = std::max(hi, pt.y()); }
        if (lo > hi) { lo = 0; hi = 1; }
        double pad = std::max((hi - lo) * 0.1, 0.05);
        lo -= pad; hi += pad;
    }
    const double t0 = latest_ - window_;
    auto map = [&](const QPointF &pt) {
        return QPointF(plot.left() + (pt.x() - t0) / window_ * plot.width(),
                       plot.bottom() - (pt.y() - lo) / (hi - lo) * plot.height());
    };

    // grid + labels
    p.setPen(pal.color(QPalette::Text));
    QFont f = font();
    if (f.pointSizeF() > 0) f.setPointSizeF(f.pointSizeF() * 0.85); else f.setPixelSize(std::max(9, f.pixelSize() * 85 / 100));
    p.setFont(f);
    for (int i = 0; i <= 4; i++) {
        double v = lo + (hi - lo) * i / 4.0;
        double y = plot.bottom() - plot.height() * i / 4.0;
        p.setPen(QPen(pal.color(QPalette::Midlight), 1, Qt::DotLine));
        p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
        p.setPen(pal.color(QPalette::Text));
        p.drawText(QRectF(0, y - 8, 48, 16), Qt::AlignRight | Qt::AlignVCenter, QString::number(v, 'f', 2));
    }
    p.drawText(QRectF(plot.left(), 2, plot.width(), 16), Qt::AlignLeft, title_ + "  [" + unit_ + "]");
    p.drawText(QRectF(plot.left(), plot.bottom() + 2, plot.width(), 16), Qt::AlignRight,
               tr("last %1 s").arg(window_, 0, 'f', 0));

    // traces
    int legendX = int(plot.right()) - 8;
    for (int i = traces_.size() - 1; i >= 0; i--) {
        const auto &t = traces_[i];
        if (t.pts.size() >= 2) {
            p.save();
            p.setClipRect(plot);
            QPainterPath path(map(t.pts.front()));
            for (int k = 1; k < t.pts.size(); k++) path.lineTo(map(t.pts[k]));
            p.setPen(QPen(t.color, 1.6));
            p.drawPath(path);
            p.restore();
        }
        QString label = t.name + (t.pts.isEmpty() ? QString() : QString(" %1").arg(t.pts.back().y(), 0, 'f', 2));
        int w = p.fontMetrics().horizontalAdvance(label);
        legendX -= w + 14;
        p.setPen(t.color);
        p.drawText(legendX, int(plot.top()) - 5, label);
    }
}
