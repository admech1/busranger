// Firmware update from the app (REQUESTS R1).
//  Sense board: REBOOT{1} -> the G474 bootloader enumerates (USB 1209:0002) -> FW_BEGIN / CHUNK / END with the .bin
//               (the bootloader writes the first page last, so an interrupted update stays in the bootloader).
//  ISA card:    REBOOT{1} -> RP2350 boot-ROM USB drive (RP2350) -> the .uf2 is copied onto it (needs the card's
//               module USB-C on this PC; the boot ROM cannot be damaged).
#pragma once
#include <QDialog>
#include <QTimer>
#include <functional>
#include "links.h"

class QLabel;
class QProgressBar;
class QPushButton;
class QPlainTextEdit;

class FwUpdateDialog : public QDialog {
    Q_OBJECT
public:
    // link = current connection (may be null); disconnectFn closes it in the main window
    FwUpdateDialog(Link *link, std::function<void()> disconnectFn, QWidget *parent = nullptr);
    ~FwUpdateDialog() override;

private:
    void startSense();
    void startIsa();
    void say(const QString &t);
    void finish(bool ok, const QString &t);
    void senseStep();
    void onBootFrame(const Frame &f);
    void sendChunk();
    void isaStep();

    Link *link_;
    std::function<void()> disconnect_;
    QLabel *state_ = nullptr;
    QProgressBar *bar_ = nullptr;
    QPlainTextEdit *log_ = nullptr;
    QPushButton *senseBtn_ = nullptr, *isaBtn_ = nullptr;
    QTimer timer_;
    // sense
    QByteArray image_;
    QString file_;
    int phase_ = 0;           // 1 wait for bootloader port, 2 BEGIN sent, 3 chunks, 4 END sent
    uint32_t offset_ = 0;
    qint64 deadline_ = 0;
    SerialLink *boot_ = nullptr;
    // isa
    int isaPhase_ = 0;
};
