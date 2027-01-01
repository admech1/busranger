// Activity lights and a few numbers for the floppy drives and the hard disk the app serves to the test PC.
#pragma once
#include <QElapsedTimer>
#include <QTimer>
#include <QVector>
#include <QWidget>

class DiskServer;
class HddServer;
class Lamp;
class QLabel;
class QPushButton;

class RateBars : public QWidget {                       // the last minute: reads up, writes down
public:
    explicit RateBars(QWidget *parent = nullptr);
    void push(int readKb, int writeKb);
    void clear() { for (auto &b : bars_) b = {}; update(); }
protected:
    void paintEvent(QPaintEvent *) override;
private:
    struct Bar { int r = 0, w = 0; };
    QVector<Bar> bars_;
};

class DiskActivity : public QWidget {
    Q_OBJECT
public:
    enum { A, B, Hdd, DRIVES };
    DiskActivity(DiskServer *fd, HddServer *hd, QWidget *parent = nullptr);
    void count(int drive, bool write, uint32_t sector, int sectors, int bad);
    void reset();
    qint64 bytes(int drive, bool write) const { return d_[drive].bytes[write]; }
    int errors(int drive) const { return d_[drive].bad; }
    QString numbers(int drive) const { return d_[drive].tip; }                      // short, for the light at the bottom
signals:
    void numbersChanged(int drive);
protected:
    void showEvent(QShowEvent *) override;
private:
    struct Drive {
        qint64 bytes[2] = {}, sec[2] = {}, last = -1;
        uint32_t at = 0;
        int bad = 0;
        bool write = false, dirty = true;
        QString tip;
        Lamp *lamp = nullptr;
        QLabel *file = nullptr, *text = nullptr, *where = nullptr;
        RateBars *bars = nullptr;
    };
    void second();
    void refresh(int i);
    QString place(int drive, uint32_t sector) const;
    DiskServer *fd_;
    HddServer *hd_;
    Drive d_[DRIVES];
    QTimer tick_;
    QElapsedTimer time_;
};
