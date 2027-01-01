#include "onscreen.h"
#include <QApplication>
#include <QEvent>
#include <QPointer>
#include <QScreen>
#include <QTimer>
#include <QWidget>
#include <algorithm>

QRect fitOnScreen(const QRect &f, const QVector<QRect> &rooms)
{
    if (rooms.isEmpty()) return f;
    const QRect *best = &rooms[0];
    qint64 most = 0;
    for (const QRect &r : rooms) {
        const QRect i = r & f;
        const qint64 a = i.isEmpty() ? 0 : qint64(i.width()) * i.height();
        if (a > most) { most = a; best = &r; }
    }
    const QSize s = f.size().boundedTo(best->size());
    if (!most) return QRect(QPoint(best->x() + (best->width() - s.width()) / 2, best->y() + (best->height() - s.height()) / 2), s);    // not on any screen: middle of the main one
    return QRect(QPoint(std::clamp(f.x(), best->x(), best->right() + 1 - s.width()), std::clamp(f.y(), best->y(), best->bottom() + 1 - s.height())), s);
}

OnScreen::OnScreen(QObject *parent) : QObject(parent)
{
    qApp->installEventFilter(this);
    const auto all = [this] {
        QTimer::singleShot(500, this, [] { for (QWidget *w : QApplication::topLevelWidgets()) if (w->isVisible() && w->windowType() == Qt::Window) place(w); });   // Windows moves some by itself first
    };
    const auto watch = [this, all](QScreen *s) { connect(s, &QScreen::availableGeometryChanged, this, all); };
    for (QScreen *s : QGuiApplication::screens()) watch(s);
    connect(qApp, &QGuiApplication::screenAdded, this, watch);
    connect(qApp, &QGuiApplication::screenRemoved, this, all);
    connect(qApp, &QGuiApplication::primaryScreenChanged, this, all);
}

void OnScreen::place(QWidget *w)
{
    if (w->windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen | Qt::WindowMinimized)) return;
    QVector<QRect> rooms{QGuiApplication::primaryScreen()->availableGeometry()};
    for (QScreen *s : QGuiApplication::screens()) if (s != QGuiApplication::primaryScreen()) rooms << s->availableGeometry();
    const QRect f = w->frameGeometry(), to = fitOnScreen(f, rooms);
    if (to == f) return;
    const QSize border = f.size() - w->size();
    if (to.size() != f.size()) w->resize(to.size() - border);
    w->move(to.topLeft());                              // move() counts the frame
}

bool OnScreen::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() == QEvent::Show && !e->spontaneous() && o->isWidgetType()) {
        auto *w = static_cast<QWidget *>(o);
        if (w->isWindow() && w->windowType() == Qt::Window)
            for (int ms : {0, 300})                     // the frame's size is known only now; a screen with another scale changes it once more
                QTimer::singleShot(ms, this, [p = QPointer<QWidget>(w)] { if (p && p->isVisible()) place(p); });
    }
    return false;
}
