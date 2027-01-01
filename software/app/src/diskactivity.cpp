#include "diskactivity.h"
#include "folderdisk.h"
#include "diskserver.h"
#include "hddserver.h"
#include "lamp.h"
#include <QFileInfo>
#include <QGridLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>
#include <algorithm>

static const QColor kRead(0x4C, 0xC3, 0x6A), kWrite(0xFF, 0x60, 0x60);

RateBars::RateBars(QWidget *parent) : QWidget(parent), bars_(60)
{
    setMinimumSize(120, 44);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void RateBars::push(int r, int w) { bars_.removeFirst(); bars_.push_back({r, w}); update(); }

void RateBars::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    int top = 4;
    for (const Bar &b : bars_) top = std::max({top, b.r, b.w});
    const double mid = height() / 2.0, step = width() / 60.0;
    p.setPen(QColor(0x3A, 0x3F, 0x47));
    p.drawLine(QPointF(0, mid), QPointF(width(), mid));
    for (int i = 0; i < 60; i++) {
        const double r = bars_[i].r * (mid - 2) / top, w = bars_[i].w * (mid - 2) / top;
        if (r > 0) p.fillRect(QRectF(i * step, mid - std::max(1.0, r), std::max(1.0, step - 1), std::max(1.0, r)), kRead);
        if (w > 0) p.fillRect(QRectF(i * step, mid + 1, std::max(1.0, step - 1), std::max(1.0, w)), kWrite);
    }
}

static QString sizeText(qint64 b) { return b < 1024 * 1024 ? DiskActivity::tr("%L1 KB").arg((b + 512) / 1024) : DiskActivity::tr("%L1 MB").arg(b / 1048576.0, 0, 'f', 1); }

DiskActivity::DiskActivity(DiskServer *fd, HddServer *hd, QWidget *parent) : QWidget(parent), fd_(fd), hd_(hd)
{
    auto *v = new QVBoxLayout(this);
    auto *g = new QGridLayout;
    g->setHorizontalSpacing(16);
    g->setColumnStretch(1, 1);
    g->setColumnStretch(2, 1);
    const QString names[] = {tr("Drive A"), tr("Drive B"), tr("Hard disk")};
    for (int i = 0; i < DRIVES; i++) {
        Drive &d = d_[i];
        d.lamp = new Lamp(names[i]);
        d.file = new QLabel;
        d.text = new QLabel;
        d.where = new QLabel;
        d.where->setObjectName("muted");
        d.bars = new RateBars;
        d.bars->setToolTip(tr("The last minute. Up: read, down: written."));
        g->addWidget(d.lamp, i * 3, 0);
        g->addWidget(d.file, i * 3, 1);
        g->addWidget(d.text, i * 3 + 1, 1);
        g->addWidget(d.where, i * 3 + 2, 1);
        g->addWidget(d.bars, i * 3, 2, 3, 1);
        for (QLabel *l : {d.file, d.text, d.where}) l->setMinimumWidth(60);
    }
    v->addLayout(g);
    auto *h = new QHBoxLayout;
    auto *hint = new QLabel(tr("Green = read, red = written. Only disks that come from this computer are counted."));
    hint->setObjectName("muted");
    hint->setWordWrap(true);
    auto *zero = new QPushButton(tr("Count from zero"));
    connect(zero, &QPushButton::clicked, this, &DiskActivity::reset);
    h->addWidget(hint, 1);
    h->addWidget(zero);
    v->addLayout(h);
    v->addStretch(1);
    connect(fd_, &DiskServer::sector, this, [this](int unit, bool write, int lba, bool ok) { count(unit & 1, write, uint32_t(lba), 1, !ok); });
    connect(hd_, &HddServer::sectors, this, [this](bool write, uint32_t lba, int n, int bad) { count(Hdd, write, lba, n, bad); });
    connect(fd_, &DiskServer::drivesChanged, this, [this] { refresh(A); refresh(B); });
    connect(hd_, &HddServer::changed, this, [this] { refresh(Hdd); });
    time_.start();
    tick_.setInterval(1000);
    connect(&tick_, &QTimer::timeout, this, &DiskActivity::second);
    tick_.start();
    for (int i = 0; i < DRIVES; i++) refresh(i);
}

void DiskActivity::count(int i, bool write, uint32_t sector, int n, int bad)
{
    Drive &d = d_[i];
    d.bytes[write] += qint64(n - bad) * 512;
    d.sec[write] += qint64(n - bad) * 512;
    d.bad += bad;
    d.at = sector + uint32_t(std::max(0, n - 1));
    d.write = write;
    d.last = time_.elapsed();
    d.dirty = true;
    d.lamp->flash(bad ? QColor(0xFF, 0xC9, 0x4D) : write ? kWrite : kRead);
}

void DiskActivity::reset()
{
    for (int i = 0; i < DRIVES; i++) {
        Drive &d = d_[i];
        d.bytes[0] = d.bytes[1] = d.sec[0] = d.sec[1] = 0;
        d.last = -1;
        d.bad = 0;
        d.bars->clear();
        refresh(i);
    }
}

void DiskActivity::second()
{
    for (int i = 0; i < DRIVES; i++) {
        Drive &d = d_[i];
        d.bars->push(int((d.sec[0] + 1023) / 1024), int((d.sec[1] + 1023) / 1024));
        if (d.dirty || d.last >= 0) refresh(i);
        d.sec[0] = d.sec[1] = 0;
        d.dirty = false;
    }
}

QString DiskActivity::place(int i, uint32_t s) const
{
    int c = 0, h = 0, t = 0;
    if (i != Hdd && DiskServer::floppySize(QFileInfo(fd_->file(i)).size(), &c, &h, &t) && h * t > 0)
        return tr("track %1, side %2, sector %3").arg(s / uint32_t(h * t)).arg(s / uint32_t(t) % uint32_t(h)).arg(s % uint32_t(t) + 1);
    return tr("sector %L1").arg(s);
}

void DiskActivity::refresh(int i)
{
    Drive &d = d_[i];
    const QString file = i == Hdd ? hd_->file() : fd_->file(i);
    d.file->setText(file.isEmpty() ? tr("empty") : FolderDisk::name(file).toHtmlEscaped());
    d.file->setToolTip(file);
    QString s = tr("%1 read, %2 written").arg(sizeText(d.bytes[0]), sizeText(d.bytes[1]));
    const qint64 now = d.sec[0] + d.sec[1];
    if (now) s += " · " + tr("%1 a second now").arg(sizeText(now));
    if (d.bad) s += " · " + (d.bad == 1 ? tr("1 error") : tr("%L1 errors").arg(d.bad));
    d.text->setText(d.bad ? "<span style='color:#FFC94D'>" + s + "</span>" : s);
    if (d.last < 0) d.where->setText(tr("not used yet"));
    else {
        const qint64 ago = (time_.elapsed() - d.last) / 1000;
        const QString p = place(i, d.at), w = ago < 2 ? tr("just now") : ago < 120 ? tr("%1 s ago").arg(ago) : tr("%1 minutes ago").arg(ago / 60);
        d.where->setText((d.write ? tr("last written: %1, %2") : tr("last read: %1, %2")).arg(p, w));
    }
    d.tip = (file.isEmpty() ? tr("empty") : FolderDisk::name(file)) + "\n" + s;
    emit numbersChanged(i);
}

void DiskActivity::showEvent(QShowEvent *e) { QWidget::showEvent(e); for (int i = 0; i < DRIVES; i++) refresh(i); }
