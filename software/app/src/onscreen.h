// Windows open fully on a screen that is there, also after monitors were unplugged, moved or rescaled.
#pragma once
#include <QObject>
#include <QRect>
#include <QVector>

class QWidget;

// Where a window with this outer frame should go. rooms: the free area of each screen, the main one first
QRect fitOnScreen(const QRect &frame, const QVector<QRect> &rooms);

class OnScreen : public QObject {                       // one for the whole program
    Q_OBJECT
public:
    explicit OnScreen(QObject *parent = nullptr);
    static void place(QWidget *w);
protected:
    bool eventFilter(QObject *o, QEvent *e) override;
};
