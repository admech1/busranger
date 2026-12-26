#include "fwupdate.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSerialPortInfo>
#include <QSettings>
#include <QStorageInfo>
#include <QVBoxLayout>
#include <cstring>

static qint64 nowMs() { return QDateTime::currentMSecsSinceEpoch(); }

FwUpdateDialog::FwUpdateDialog(Link *link, std::function<void()> disconnectFn, QWidget *parent)
    : QDialog(parent), link_(link), disconnect_(std::move(disconnectFn))
{
    setWindowTitle(tr("Firmware update"));
    resize(640, 420);
    auto *v = new QVBoxLayout(this);
    auto *n = new QLabel(tr("<b>Sense board</b>: pick <i>atxovp_sense.bin</i>. The board restarts into its bootloader on "
                            "its own USB (rear USB-B or the module USB-C), the new firmware is written and checked, then "
                            "it restarts. All rails are switched OFF first.<br><b>ISA card</b>: pick <i>atxovp_isa.uf2</i>. "
                            "The card's RP2350 must be on this PC through its module USB-C; it restarts as a USB drive and "
                            "the file is copied onto it.<br>FPGA bitstreams: Board test window, tab 3."));
    n->setWordWrap(true);
    v->addWidget(n);
    auto *h = new QHBoxLayout;
    senseBtn_ = new QPushButton(tr("Update sense board..."));
    isaBtn_ = new QPushButton(tr("Update ISA card..."));
    senseBtn_->setObjectName("primary");
    connect(senseBtn_, &QPushButton::clicked, this, &FwUpdateDialog::startSense);
    connect(isaBtn_, &QPushButton::clicked, this, &FwUpdateDialog::startIsa);
    h->addWidget(senseBtn_);
    h->addWidget(isaBtn_);
    h->addStretch(1);
    v->addLayout(h);
    state_ = new QLabel(tr("Idle"));
    v->addWidget(state_);
    bar_ = new QProgressBar;
    bar_->setRange(0, 100);
    v->addWidget(bar_);
    log_ = new QPlainTextEdit;
    log_->setReadOnly(true);
    v->addWidget(log_, 1);
    timer_.setInterval(300);
    connect(&timer_, &QTimer::timeout, this, [this] {
        if (phase_) senseStep();
        if (isaPhase_) isaStep();
    });
}

FwUpdateDialog::~FwUpdateDialog() { if (boot_) boot_->close(); }

void FwUpdateDialog::say(const QString &t)
{
    state_->setText(t);
    log_->appendPlainText(QDateTime::currentDateTime().toString("HH:mm:ss  ") + t);
}

void FwUpdateDialog::finish(bool ok, const QString &t)
{
    phase_ = 0;
    isaPhase_ = 0;
    timer_.stop();
    if (boot_) { boot_->close(); boot_->deleteLater(); boot_ = nullptr; }
    senseBtn_->setEnabled(true);
    isaBtn_->setEnabled(true);
    say(t);
    if (ok) bar_->setValue(100);
    QMessageBox::information(this, tr("Firmware update"), t);
}

// ---------------------------------------------------------------- sense board
static QString bootPort()
{
    for (const auto &p : QSerialPortInfo::availablePorts())
        if (p.hasVendorIdentifier() && p.vendorIdentifier() == AOP_USB_VID && p.productIdentifier() == AOP_USB_PID_BOOT)
            return p.portName();
    return {};
}

void FwUpdateDialog::startSense()
{
    QSettings st;
    const QString fn = QFileDialog::getOpenFileName(this, tr("Sense firmware (.bin)"), st.value("fw/dir").toString(),
                                                    tr("Firmware (*.bin)"));
    if (fn.isEmpty()) return;
    st.setValue("fw/dir", QFileInfo(fn).absolutePath());
    QFile f(fn);
    if (!f.open(QIODevice::ReadOnly)) { say(f.errorString()); return; }
    image_ = f.readAll();
    if (image_.size() < 1024 || image_.size() > 0x79000) { say(tr("%1 bytes is not a sense app image").arg(image_.size())); return; }
    uint32_t sp, pc;
    std::memcpy(&sp, image_.constData(), 4);
    std::memcpy(&pc, image_.constData() + 4, 4);
    if (sp < 0x20000000u || sp > 0x20018000u || pc < 0x08006000u || pc >= 0x0807F000u) {
        say(tr("This .bin is not built for 0x08006000 (behind the bootloader) - use atxovp_sense.bin from the same build."));
        return;
    }
    if (QMessageBox::question(this, tr("Update sense board"),
                              tr("Write %1 (%2 bytes) to the sense board?\n\nAll rails go OFF and the PC loses power.")
                                  .arg(QFileInfo(fn).fileName()).arg(image_.size())) != QMessageBox::Yes)
        return;
    file_ = fn;
    senseBtn_->setEnabled(false);
    isaBtn_->setEnabled(false);
    bar_->setValue(0);
    if (bootPort().isEmpty()) {
        if (!link_) { finish(false, tr("Not connected and no bootloader found. Connect to the sense board first.")); return; }
        const uint8_t one = 1;
        link_->send(AOP_NODE_SENSE, AOP_REBOOT, &one, 1);
        link_->flush();
        say(tr("Sense board restarting into its bootloader..."));
        if (disconnect_) disconnect_();
        link_ = nullptr;
    }
    phase_ = 1;
    deadline_ = nowMs() + 20000;
    timer_.start();
}

void FwUpdateDialog::senseStep()
{
    if (nowMs() > deadline_) {
        finish(false, phase_ == 1 ? tr("The bootloader did not appear (USB 1209:0002). Is the sense board's own USB on this "
                                       "PC? If it was connected through the ISA card, connect the sense USB directly.")
                                  : tr("No answer from the bootloader - try again (the board stays in its bootloader)."));
        return;
    }
    if (phase_ != 1) return;
    const QString port = bootPort();
    if (port.isEmpty()) return;
    boot_ = new SerialLink(port, this);
    connect(boot_, &Link::frameReceived, this, &FwUpdateDialog::onBootFrame);
    if (!boot_->open()) { boot_->deleteLater(); boot_ = nullptr; return; }   // driver still settling: retry
    say(tr("Bootloader on %1 - erasing...").arg(port));
    aop_fw_begin_t b{};
    b.target = 0;
    b.size = uint32_t(image_.size());
    b.crc32 = aop_crc32(reinterpret_cast<const uint8_t *>(image_.constData()), size_t(image_.size()), 0);
    log_->appendPlainText(tr("image %1 bytes, CRC32 %2").arg(image_.size()).arg(b.crc32, 8, 16, QChar('0')));
    phase_ = 2;
    deadline_ = nowMs() + 30000;   // erase can take seconds
    boot_->send(AOP_NODE_SENSE, AOP_FW_BEGIN, &b, sizeof b);
}

void FwUpdateDialog::sendChunk()
{
    const uint32_t n = qMin<uint32_t>(AOP_FW_CHUNK_MAX, uint32_t(image_.size()) - offset_);
    QByteArray p(4, 0);
    std::memcpy(p.data(), &offset_, 4);
    p += image_.mid(int(offset_), int(n));
    deadline_ = nowMs() + 5000;
    boot_->send(AOP_NODE_SENSE, AOP_FW_CHUNK, p.constData(), uint16_t(p.size()));
}

void FwUpdateDialog::onBootFrame(const Frame &f)
{
    if (f.hdr.type != AOP_FW_STATUS || f.payload.size() < int(sizeof(aop_fw_status_t))) return;
    aop_fw_status_t s;
    std::memcpy(&s, f.payload.constData(), sizeof s);
    static const char *names[] = {"OK", "bad size", "bad offset", "flash error", "CRC error", "not started", "done, rebooting"};
    if (s.status != AOP_FWS_OK && s.status != AOP_FWS_DONE_REBOOTING) {
        finish(false, tr("Bootloader reported: %1 (offset %2). The board stays in its bootloader - try again.")
                          .arg(names[s.status < 7 ? s.status : 0]).arg(s.offset));
        return;
    }
    if (phase_ == 2) { phase_ = 3; offset_ = 0; say(tr("Writing...")); sendChunk(); return; }
    if (phase_ == 3) {
        offset_ += qMin<uint32_t>(AOP_FW_CHUNK_MAX, uint32_t(image_.size()) - offset_);
        bar_->setValue(int(100.0 * offset_ / image_.size()));
        if (offset_ < uint32_t(image_.size())) { sendChunk(); return; }
        phase_ = 4;
        deadline_ = nowMs() + 10000;
        say(tr("Checking CRC..."));
        boot_->send(AOP_NODE_SENSE, AOP_FW_END);
        return;
    }
    if (phase_ == 4 && s.status == AOP_FWS_DONE_REBOOTING)
        finish(true, tr("Sense board updated (%1). It restarts now - reconnect in the main window (Refresh, then "
                        "Connect).").arg(QFileInfo(file_).fileName()));
}

// ---------------------------------------------------------------- ISA card
static QString rpDrive()
{
    for (const QStorageInfo &v : QStorageInfo::mountedVolumes()) {
        QFile info(QDir(v.rootPath()).filePath("INFO_UF2.TXT"));
        if (info.open(QIODevice::ReadOnly) && info.readAll().contains("RP2350")) return v.rootPath();
    }
    return {};
}

void FwUpdateDialog::startIsa()
{
    QSettings st;
    const QString fn = QFileDialog::getOpenFileName(this, tr("ISA card firmware (.uf2)"), st.value("fw/dir").toString(),
                                                    tr("UF2 (*.uf2)"));
    if (fn.isEmpty()) return;
    st.setValue("fw/dir", QFileInfo(fn).absolutePath());
    file_ = fn;
    senseBtn_->setEnabled(false);
    isaBtn_->setEnabled(false);
    bar_->setValue(0);
    if (rpDrive().isEmpty()) {
        if (link_) {
            const uint8_t one = 1;
            link_->send(AOP_NODE_ISA, AOP_REBOOT, &one, 1);
            link_->flush();
            say(tr("ISA card restarting as a USB drive..."));
            if (disconnect_) disconnect_();
            link_ = nullptr;
        } else {
            say(tr("Waiting for the RP2350 drive - or hold BOOTSEL on the module and plug its USB-C in."));
        }
    }
    isaPhase_ = 1;
    deadline_ = nowMs() + 30000;
    timer_.start();
}

void FwUpdateDialog::isaStep()
{
    const QString drive = rpDrive();
    if (drive.isEmpty()) {
        if (nowMs() > deadline_)
            finish(false, tr("No RP2350 drive appeared. The card's module USB-C must be on this PC (the rear USB-B is "
                             "the sense board's). Hold BOOTSEL, plug it in, then try again."));
        return;
    }
    say(tr("RP2350 drive at %1 - copying...").arg(QDir::toNativeSeparators(drive)));
    const QString dst = QDir(drive).filePath(QFileInfo(file_).fileName());
    QFile::remove(dst);
    const bool ok = QFile::copy(file_, dst);
    finish(ok, ok ? tr("ISA firmware copied. The RP2350 restarts by itself - reconnect in the main window.")
                  : tr("Copy to %1 failed.").arg(QDir::toNativeSeparators(drive)));
}
