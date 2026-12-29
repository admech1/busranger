#include "diskserver.h"
#include <QDateTime>
#include <QFileInfo>
#include <QSettings>
#include <cstring>

namespace {
qint64 nowMs() { return QDateTime::currentMSecsSinceEpoch(); }
const struct { int kb, cyls, heads, spt; } kGeom[] = {{160, 40, 1, 8}, {180, 40, 1, 9}, {320, 40, 2, 8}, {360, 40, 2, 9}, {720, 80, 2, 9}, {1200, 80, 2, 15}, {1440, 80, 2, 18}, {2880, 80, 2, 36}};
}

DiskServer::DiskServer(QObject *parent) : QObject(parent)
{
    opt_ = uint8_t(QSettings().value("floppy/options", int(AOP_SO_DIR3F7)).toInt());
    connect(&poll_, &QTimer::timeout, this, [this] {
        if (!link_) return;
        link_->send(AOP_NODE_ISA, AOP_SLOT_CFG);     // empty: only asks
        if (nowMs() - seen_ > 3500) setState(NoAnswer);
    });
    poll_.setInterval(700);
    connect(&quiet_, &QTimer::timeout, this, [this] {
        bool left = false;
        for (int u = 0; u < 2; u++) {
            if (!dirty_[u]) continue;
            if (nowMs() - d_[u].lastWrite < 1000) { left = true; continue; }
            dirty_[u] = false;
            emit written(u);
        }
        if (!left) quiet_.stop();
    });
    quiet_.setInterval(300);
}

bool DiskServer::floppySize(qint64 bytes, int *c, int *h, int *s)
{
    for (const auto &g : kGeom) if (bytes == qint64(g.kb) * 1024) { if (c) *c = g.cyls; if (h) *h = g.heads; if (s) *s = g.spt; return true; }
    return false;
}

QString DiskServer::geometry(int u) const
{
    const Drive &d = d_[u];
    if (d.name.isEmpty()) return {};
    const int kb = d.cyls * d.heads * d.spt / 2;
    return tr("%1, %2 tracks, %3, %4 sectors").arg(kb == 1200 ? "1.2 MB" : kb == 1440 ? "1.44 MB" : kb == 2880 ? "2.88 MB" : QString("%1 KB").arg(kb))
        .arg(d.cyls).arg(d.heads == 2 ? tr("2 sides") : tr("1 side")).arg(d.spt);
}

void DiskServer::setState(State s)
{
    if (s == state_) return;
    const State was = state_;
    state_ = s;
    if (s == On) emit note(tr("The test PC has the floppy drives of this app now"));
    else if (was == On && s != Armed) emit note(s == Off ? tr("Floppy drives taken away from the test PC") : tr("The card no longer runs the floppy drives"));
    emit stateChanged();
}

void DiskServer::setLink(Link *l)
{
    if (link_ && !l && running()) { sendConfig(false); link_->flush(); }
    link_ = l;
    st_ = {};
    seen_ = nowMs();
    asked_ = mounted_ = false;
    error_.clear();
    if (l) { setState(Off); poll_.start(); l->send(AOP_NODE_ISA, AOP_SLOT_CFG); }
    else { poll_.stop(); setState(NoLink); }
    emit statusChanged();
}

bool DiskServer::openFile(int u, QString *err)
{
    Drive &d = d_[u];
    d.f.close();
    d.f.setFileName(d.name);
    if (d.f.open(d.ro ? QIODevice::ReadOnly : QIODevice::ReadWrite)) return true;
    if (!d.ro && d.f.open(QIODevice::ReadOnly)) { d.ro = true; return true; }
    if (err) *err = d.f.errorString();
    return false;
}

bool DiskServer::insert(int u, const QString &file, QString *err)
{
    int c, h, s;
    if (!floppySize(QFileInfo(file).size(), &c, &h, &s)) {
        if (err) *err = tr("%1 has %2 bytes. That is not the size of a plain floppy image (160 KB to 2.88 MB).").arg(QFileInfo(file).fileName()).arg(QFileInfo(file).size());
        return false;
    }
    if (d_[1 - u].name == file) { if (err) *err = tr("This disk is already in drive %1.").arg(u ? "A" : "B"); return false; }
    Drive &d = d_[u];
    d.f.close();
    const QString old = d.name;
    d.name = file; d.cyls = c; d.heads = h; d.spt = s; d.taken = false; d.ro = !QFileInfo(file).isWritable();
    if (!openFile(u, err)) { d.name.clear(); if (!old.isEmpty()) sendMount(u); emit drivesChanged(); return false; }
    QSettings().setValue(QString("floppy/last%1").arg(u), file);
    sendMount(u);
    emit note(tr("%1 is in drive %2").arg(QFileInfo(file).fileName(), u ? "B" : "A"));
    emit drivesChanged();
    return true;
}

void DiskServer::eject(int u)
{
    d_[u].f.close();
    d_[u].name.clear();
    d_[u].taken = false;
    QSettings().setValue(QString("floppy/last%1").arg(u), QString());
    sendMount(u);
    emit drivesChanged();
}

void DiskServer::setProtected(int u, bool on)
{
    if (d_[u].name.isEmpty() || d_[u].ro == on) return;
    d_[u].ro = on;
    if (!d_[u].taken) openFile(u, nullptr);
    sendMount(u);
    emit drivesChanged();
}

bool DiskServer::take(int u)
{
    Drive &d = d_[u];
    if (d.name.isEmpty()) return true;
    if (state_ == On && nowMs() - d.lastWrite < 2000) return false;
    d.taken = true;
    d.f.close();
    sendMount(u);
    return true;
}

void DiskServer::giveBack(int u)
{
    if (!d_[u].taken) return;
    d_[u].taken = false;
    QString err;
    if (!openFile(u, &err)) { emit note(tr("Drive %1: %2").arg(u ? "B" : "A", err)); d_[u].name.clear(); emit drivesChanged(); }
    sendMount(u);
}

void DiskServer::sendMount(int u)
{
    if (!link_ || !running()) return;
    const Drive &d = d_[u];
    aop_disk_mount_t m{};
    m.unit = uint8_t(u);
    if (!d.name.isEmpty() && !d.taken) {
        m.flags = uint8_t(AOP_DF_PRESENT | (d.ro ? AOP_DF_READONLY : 0));
        m.cyls = uint8_t(d.cyls); m.heads = uint8_t(d.heads); m.spt = uint8_t(d.spt);
    }
    link_->send(AOP_NODE_ISA, AOP_DISK_MOUNT, &m, sizeof m);
}

void DiskServer::setOptions(uint8_t o)
{
    opt_ = o;
    QSettings().setValue("floppy/options", int(o));
    if (running()) sendConfig(true);
}

void DiskServer::sendConfig(bool floppy)              // the other slot devices keep their settings
{
    aop_slot_cfg_t c = st_.cfg;
    c.devices = uint8_t(floppy ? c.devices | AOP_SD_FLOPPY : c.devices & ~AOP_SD_FLOPPY);
    if (floppy) { c.options = uint8_t(opt_ | (c.options & AOP_SO_MOUSE)); c.fdc_irq = 6; }
    link_->send(AOP_NODE_ISA, AOP_SLOT_CFG, &c, sizeof c);
}

void DiskServer::setRunning(bool on)
{
    if (!link_) return;
    error_.clear();
    asked_ = true;
    if (on) {
        const State s = state_;
        state_ = On;                                  // so that the disks are sent first
        for (int u = 0; u < 2; u++) sendMount(u);
        state_ = s;
        mounted_ = true;
    } else mounted_ = false;
    sendConfig(on);
}

void DiskServer::onFrame(const Frame &f)
{
    const char *p = f.payload.constData();
    const int n = int(f.payload.size());
    if (!link_) return;
    if (f.hdr.type == AOP_SLOT_STATUS && n >= int(sizeof st_)) {
        std::memcpy(&st_, p, sizeof st_);
        seen_ = nowMs();
        const bool want = st_.cfg.devices & AOP_SD_FLOPPY;
        if (st_.err && asked_ && !(want && st_.err == AOP_SE_NO_DESIGN)) {
            static const char *const why[] = {"", QT_TR_NOOP("the PC is off, or the card has not loaded its FPGA design"), QT_TR_NOOP("the card does not know this setting"),
                                              QT_TR_NOOP("the serial port and the floppy drives want interrupts of the same group"), QT_TR_NOOP("no valid ROM image"), QT_TR_NOOP("the card refused to drive the slot")};
            error_ = st_.err < 6 ? tr(why[st_.err]) : tr("error %1").arg(st_.err);
        }
        asked_ = false;
        setState(st_.err == AOP_SE_NO_DESIGN ? (want ? Armed : NoDesign) : want && st_.running ? On : Off);
        if (running() && !mounted_) { mounted_ = true; for (int u = 0; u < 2; u++) if (!d_[u].name.isEmpty()) sendMount(u); }   // the card had the drives set up already
        emit statusChanged();
    } else if (f.hdr.type == AOP_DISK_READ && n >= int(sizeof(aop_disk_read_t))) {
        aop_disk_read_t r;
        std::memcpy(&r, p, sizeof r);
        if (r.unit > 1) return;
        Drive &d = d_[r.unit];
        for (int i = r.lba; i < r.lba + r.count; i++) {
            char b[sizeof(aop_disk_data_t) + 512] = {};
            aop_disk_data_t h{r.unit, 1, uint16_t(i)};
            const bool ok = d.f.isOpen() && i < d.cyls * d.heads * d.spt && d.f.seek(qint64(i) * 512) && d.f.read(b + sizeof h, 512) == 512;
            h.status = ok ? 0 : 1;
            std::memcpy(b, &h, sizeof h);
            link_->send(AOP_NODE_ISA, AOP_DISK_DATA, b, uint16_t(ok ? sizeof b : sizeof h));
            emit sector(r.unit, false, i, ok);
        }
        emit activity(r.unit, false);
    } else if (f.hdr.type == AOP_DISK_WRITE && n >= int(sizeof(aop_disk_data_t))) {
        aop_disk_data_t h;
        std::memcpy(&h, p, sizeof h);
        if (h.unit > 1) return;
        Drive &d = d_[h.unit];
        const bool ok = n == int(sizeof h) + 512 && d.f.isOpen() && !d.ro && h.lba < d.cyls * d.heads * d.spt && d.f.seek(qint64(h.lba) * 512) && d.f.write(p + sizeof h, 512) == 512 && d.f.flush();
        d.lastWrite = nowMs();
        dirty_[h.unit] = true;
        if (!quiet_.isActive()) quiet_.start();
        const aop_disk_data_t a{h.unit, uint8_t(ok ? 0 : 1), h.lba};
        link_->send(AOP_NODE_ISA, AOP_DISK_DONE, &a, sizeof a);
        emit sector(h.unit, true, h.lba, ok);
        emit activity(h.unit, true);
    }
}
