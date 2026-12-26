// Lightweight scrolling strip chart (QPainter), several traces, fixed time window.
#pragma once
#include <QWidget>
#include <QVector>
#include <QPointF>
#include <QColor>

class StripChart : public QWidget {
    Q_OBJECT
public:
    explicit StripChart(const QString &title, const QString &unit, QWidget *parent = nullptr);
    int  addTrace(const QString &name, const QColor &color);
    void addPoint(int trace, double t_s, double value);
    void setRange(double lo, double hi) { lo_ = lo; hi_ = hi; autoRange_ = false; }
    void setWindow(double seconds) { window_ = seconds; }
    void clear();
    void resetTraces() { traces_.clear(); latest_ = 0; update(); }   // drop all traces (custom plot, ripple)
    QSize sizeHint() const override { return {420, 160}; }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    struct Trace { QString name; QColor color; QVector<QPointF> pts; };
    QVector<Trace> traces_;
    QString title_, unit_;
    double  window_ = 10.0, lo_ = 0, hi_ = 1, latest_ = 0;
    bool    autoRange_ = true;
};
