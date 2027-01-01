#include "hddserver.h"
#include "folderdisk.h"
#include <QDateTime>
#include <QFileInfo>
#include <QSettings>
#include <algorithm>
#include <cstring>

namespace { qint64 nowMs() { return QDateTime::currentMSecsSinceEpoch(); } }

HddServer::HddServer(QObject *parent) : QObject(parent)
{
    QSettings s;
    behind_ = s.value("hdd/behind", false).toBool();
    port_ = std::clamp(s.value("hdd/port", 0).toInt(), 0, 3);
    seg_ = uint16_t(s.value("hdd/rom", 0xC800).toInt());
    connect(&poll_, &QTimer::timeout, this, [this] {
        if (!link_) return;
        link_->send(AOP_NODE_ISA, AOP_HDD_MOUNT);     // empty: only asks
        if (nowMs() - seen_ > 3500) setState(NoAnswer);
    });
    poll_.setInterval(900);
    quiet_.setInterval(300);
    connect(&quiet_, &QTimer::timeout, this, [this] { if (nowMs() - lastWrite_ > 1000) { quiet_.stop(); dirty_ = false; emit written(); } });
}

// The last head and sector of the first partition tell how the disk was laid out (16 heads and 63 sectors if there is none).
bool HddServer::sizeOf(const QString &file, uint32_t *sectors, int *cyls, int *heads, int *spt)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const qint64 n = f.size() / 512;
    const QByteArray b = f.read(512);
    int h = 16, s = 63;
    if (b.size() == 512 && uchar(b[510]) == 0x55 && uchar(b[511]) == 0xAA)
        for (int i = 446; i < 510; i += 16)
            if (b[i + 4] && b[i + 5] && (b[i + 6] & 63)) { h = uchar(b[i + 5]) + 1; s = b[i + 6] & 63; break; }
    if (h > 255) h = 255;
    const qint64 c = std::min<qint64>(1024, n / (h * s));
    if (c < 1 || n > 0xFFFFFFFFll) return false;
    *sectors = uint32_t(n); *cyls = int(c); *heads = h; *spt = s;
    return true;
}

QString HddServer::geometry() const { return name_.isEmpty() ? QString() : tr("%1 cylinders, %2 heads, %3 sectors, %4 MB").arg(cyls_).arg(heads_).arg(spt_).arg(qint64(cyls_) * heads_ * spt_ / 2048); }

uint32_t HddServer::ident() const
{
    const QByteArray p = QFileInfo(name_).absoluteFilePath().toUtf8();
    return aop_crc32(reinterpret_cast<const uint8_t *>(p.constData()), size_t(p.size()), 0) ^ sectors_;
}

void HddServer::setState(State s)
{
    if (s == state_) return;
    state_ = s;
    if (s == On) emit note(tr("The card shows the test PC a hard disk"));
    if (s != On) used_ = false;
    emit changed();
}

void HddServer::setLink(Link *l)
{
    // The drive is not taken away when the app disconnects: a PC that uses it would lose files. It works again after connecting.
    link_ = l;
    st_ = {};
    seen_ = nowMs();
    asked_ = haveCfg_ = got_ = false;
    error_.clear();
    if (l) { setState(Off); poll_.start(); l->send(AOP_NODE_ISA, AOP_HDD_MOUNT); } else { poll_.stop(); setState(NoLink); }
    emit changed();
}

bool HddServer::openFile(QString *err)
{
    f_.close();
    f_.setFileName(name_);
    if (f_.open(ro_ ? QIODevice::ReadOnly : QIODevice::ReadWrite)) return true;
    if (!ro_ && f_.open(QIODevice::ReadOnly)) { ro_ = true; return true; }
    if (err) *err = f_.errorString();
    return false;
}

bool HddServer::open(const QString &file, QString *err)
{
    if (inUse()) { if (err) *err = tr("The test PC is using this hard disk. Switch it off first, or it loses files."); return false; }
    uint32_t n = 0;
    int c = 0, h = 0, s = 0;
    if (!file.isEmpty() && !sizeOf(file, &n, &c, &h, &s)) { if (err) *err = tr("%1 can't be read or is too small for a hard disk image.").arg(QFileInfo(file).fileName()); return false; }
    f_.close();
    name_ = file; sectors_ = n; cyls_ = c; heads_ = h; spt_ = s;
    taken_ = false;
    ro_ = !file.isEmpty() && (!QFileInfo(file).isWritable() || (FolderDisk::isCopy(file) && !QFileInfo::exists(file + ".list")));    // without its list nobody could tell the PC's files apart
    if (!file.isEmpty() && !openFile(err)) { name_.clear(); if (state_ == On || state_ == Armed) mount(false); emit changed(); return false; }
    QSettings().setValue("hdd/last", file);
    if (state_ == On || state_ == Armed) mount(!file.isEmpty());
    emit changed();
    return true;
}

bool HddServer::setReadOnly(bool on)
{
    if (name_.isEmpty() || ro_ == on) return true;
    if (inUse()) return false;
    ro_ = on;
    openFile(nullptr);
    if (state_ == On || state_ == Armed) mount(true);
    emit changed();
    return ro_ == on;
}

bool HddServer::setBehind(bool on)
{
    if (inUse()) return false;
    behind_ = on;
    QSettings().setValue("hdd/behind", on);
    if ((state_ == On || state_ == Armed) && !name_.isEmpty()) mount(true);
    emit changed();
    return true;
}

bool HddServer::setAddress(int port, uint16_t seg)
{
    if (inUse()) return false;
    port_ = port; seg_ = seg;
    QSettings s;
    s.setValue("hdd/port", port);
    s.setValue("hdd/rom", int(seg));
    if (state_ == On || state_ == Armed) config(true);
    emit changed();
    return true;
}

bool HddServer::take()
{
    if (name_.isEmpty()) return true;
    if (inUse()) return false;
    taken_ = true;
    f_.close();
    if (state_ == On || state_ == Armed) mount(false);
    return true;
}

void HddServer::giveBack()
{
    if (!taken_) return;
    taken_ = false;
    QString err;
    if (!openFile(&err)) { emit note(tr("Hard disk: %1").arg(err)); name_.clear(); }
    if ((state_ == On || state_ == Armed) && !name_.isEmpty()) mount(true);
    emit changed();
}

void HddServer::mount(bool in)
{
    if (!link_) return;
    aop_hdd_mount_t m{};
    if (in && f_.isOpen()) {
        m.flags = uint8_t(AOP_HF_PRESENT | (ro_ ? AOP_HF_READONLY : 0) | (behind_ ? AOP_HF_BEHIND : 0));
        m.heads = uint8_t(heads_); m.spt = uint8_t(spt_); m.cyls = uint16_t(cyls_);
        m.sectors = sectors_;
        m.id = ident();
    }
    link_->send(AOP_NODE_ISA, AOP_HDD_MOUNT, &m, sizeof m);
}

void HddServer::config(bool on)                       // the other slot devices keep their settings
{
    aop_slot_cfg_t c = cfg_;
    c.devices = uint8_t(on ? (c.devices | AOP_SD_HDD) & ~AOP_SD_ROM : c.devices & ~AOP_SD_HDD);
    c.hdd_port = uint8_t(port_);
    c.rom_seg = on ? seg_ : 0;
    asked_ = true;
    link_->send(AOP_NODE_ISA, AOP_SLOT_CFG, &c, sizeof c);
}

void HddServer::setRunning(bool on)
{
    if (!link_ || !haveCfg_ || (!on && inUse())) return;
    error_.clear();
    if (on) mount(true);
    config(on);
}

void HddServer::onFrame(const Frame &f)
{
    const char *p = f.payload.constData();
    const int n = int(f.payload.size());
    if (!link_) return;
    if (f.hdr.type == AOP_SLOT_STATUS && n >= int(sizeof(aop_slot_status_t))) {
        aop_slot_status_t s;
        std::memcpy(&s, p, sizeof s);
        cfg_ = s.cfg;
        haveCfg_ = true;
        if (state_ == NoAnswer) return;
        const bool want = s.cfg.devices & AOP_SD_HDD;
        if (asked_ && s.err && s.err != AOP_SE_NO_DESIGN) {
            error_ = s.err == AOP_SE_OLD ? tr("the card's FPGA design is too old for a hard disk") : s.err == AOP_SE_DRIVE ? tr("the card refused to drive the slot") : tr("the card refused the settings (error %1)").arg(s.err);
        }
        asked_ = false;
        setState(!want ? Off : s.running ? On : Armed);
        emit changed();
    } else if (f.hdr.type == AOP_HDD_STATUS && n >= int(sizeof st_)) {
        std::memcpy(&st_, p, sizeof st_);
        got_ = true;
        seen_ = nowMs();
        if (state_ == NoAnswer) setState(Off);
        if (st_.err == AOP_HE_BAD) error_ = tr("the card can't use an image of this size");
        else if (st_.err == AOP_HE_IN_USE) error_ = tr("the test PC is still using another image");
        // The PC already uses the other copy of the same folder: serve that one, the newer one comes later.
        // used_ stays as it is: right after a reset this can be the card's last word about the PC before it
        if (st_.in_use && (st_.disk.flags & AOP_HF_PRESENT) && FolderDisk::isCopy(name_) && st_.disk.id != ident())
            for (const QString &c : FolderDisk::copies()) {
                uint32_t s = 0; int cy, h, t;
                if (c == name_ || !sizeOf(c, &s, &cy, &h, &t)) continue;
                const QString was = name_;
                const uint32_t ws = sectors_;
                name_ = c; sectors_ = s;
                if (ident() == st_.disk.id && openFile(nullptr)) { cyls_ = cy; heads_ = h; spt_ = t; error_.clear(); QSettings().setValue("hdd/last", c); }
                else { name_ = was; sectors_ = ws; openFile(nullptr); }
                break;
            }
        // The app was closed while the PC had the disk: go on with the same image
        const QString last = QSettings().value("hdd/last").toString();
        if ((st_.disk.flags & AOP_HF_PRESENT) && name_.isEmpty() && !last.isEmpty() && QFileInfo::exists(last)) {
            uint32_t s = 0; int c, h, t;
            if (sizeOf(last, &s, &c, &h, &t)) {
                name_ = last; sectors_ = s;
                if (ident() == st_.disk.id) {
                    cyls_ = c; heads_ = h; spt_ = t;
                    ro_ = st_.disk.flags & AOP_HF_READONLY;
                    behind_ = st_.disk.flags & AOP_HF_BEHIND;
                    QString err;
                    if (openFile(&err)) emit note(tr("Going on with the hard disk %1").arg(FolderDisk::name(last)));
                    else { emit note(err); name_.clear(); }
                } else name_.clear();
            }
        }
        if ((state_ == On || state_ == Armed) && !(st_.disk.flags & AOP_HF_PRESENT) && !name_.isEmpty() && !taken_ && !st_.err) mount(true);   // the card starts with a hard disk by itself
        emit changed();
    } else if (f.hdr.type == AOP_RESET_EDGE) {
        used_ = false;                                // the PC starts again and reads everything afresh
        st_.in_use = 0;                               // the next status says if the card sees it differently
        emit changed();
    } else if (f.hdr.type == AOP_HDD_READ && n >= int(sizeof(aop_hdd_read_t))) {
        aop_hdd_read_t r;
        std::memcpy(&r, p, sizeof r);
        used_ = true;
        int bad = 0;
        for (uint32_t i = 0; i < std::min<uint32_t>(r.count, 64); i++) {
            char b[sizeof(aop_hdd_data_t) + 512] = {};
            aop_hdd_data_t h{};
            h.lba = r.lba + i;
            const bool ok = f_.isOpen() && mine() && h.lba < sectors_ && f_.seek(qint64(h.lba) * 512) && f_.read(b + sizeof h, 512) == 512;
            h.status = ok ? 0 : 1;
            bad += !ok;
            std::memcpy(b, &h, sizeof h);
            link_->send(AOP_NODE_ISA, AOP_HDD_DATA, b, sizeof b);
        }
        emit activity(false);
        emit sectors(false, r.lba, int(std::min<uint32_t>(r.count, 64)), bad);
    } else if (f.hdr.type == AOP_HDD_WRITE && n >= int(sizeof(aop_hdd_data_t))) {
        aop_hdd_data_t h;
        std::memcpy(&h, p, sizeof h);
        used_ = true;
        const bool ok = n == int(sizeof h) + 512 && f_.isOpen() && mine() && !ro_ && h.lba < sectors_ && f_.seek(qint64(h.lba) * 512) && f_.write(p + sizeof h, 512) == 512 && f_.flush();
        aop_hdd_data_t a{};
        a.lba = h.lba;
        a.status = ok ? 0 : 1;
        link_->send(AOP_NODE_ISA, AOP_HDD_DONE, &a, sizeof a);
        lastWrite_ = nowMs();
        dirty_ = true;
        if (!quiet_.isActive()) quiet_.start();
        emit activity(true);
        emit sectors(true, h.lba, 1, !ok);
    }
}
