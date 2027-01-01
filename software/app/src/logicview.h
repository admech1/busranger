// Logic analyser waveform view: one lane per pin or per bus (hex), shared ns timebase,
// wheel = zoom at mouse, drag = pan, left click = cursor A, right click = cursor B.
#pragma once
#include <QWidget>
#include <QVector>
#include <QColor>

class LogicView : public QWidget {
    Q_OBJECT
public:
    struct Lane { QString name; QVector<int> pins; QColor color; };   // pins.size() > 1 = bus, LSB first
    explicit LogicView(QWidget *parent = nullptr);
    void setLanes(const QVector<Lane> &lanes);
    void addEdge(int pin, qint64 t_ns, int level);
    void setLatest(qint64 t_ns);
    void clear();
    void setMarker(qint64 t_ns) { mark_ = t_ns; update(); }  // where the trigger was, -1 = none
    void setFollow(bool f) { follow_ = f; update(); }
    void zoomToFit();
    void setSpanNs(double ns) { spanNs_ = ns; update(); }   // follow mode shows the last ns (0 = keep zoom)
    qint64 latest() const { return latest_; }
    // For export
    const QVector<QPair<qint64, quint8>> &transitions(int pin) const;
    const QVector<Lane> &lanes() const { return lanes_; }
    qint64 earliest() const;
    QSize sizeHint() const override { return {900, 500}; }

signals:
    void cursorsChanged(qint64 a_ns, qint64 b_ns);

protected:
    void paintEvent(QPaintEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;

private:
    int level(int pin, qint64 t) const;            // -1 unknown
    double xOf(qint64 t) const;
    qint64 tOf(double x) const;
    static QString fmtTime(double ns);

    QVector<QVector<QPair<qint64, quint8>>> tr_;   // per pin id
    QVector<Lane> lanes_;
    qint64 latest_ = 0;
    double t0_ = 0, nsPerPx_ = 1000;                // view
    bool follow_ = true;
    double spanNs_ = 0;
    qint64 curA_ = -1, curB_ = -1, mark_ = -1;
    int dragX_ = -1;
    double dragT0_ = 0;
    bool dragged_ = false;
    static constexpr int kNameW = 120, kRulerH = 24, kLaneH = 26;
};
