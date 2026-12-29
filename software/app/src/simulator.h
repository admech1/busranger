// Simulated rig: an ISA card + sense board pair that speaks the real wire protocol.
// Lets the app be built and tested before any firmware exists.
#pragma once
#include <QMap>
#include <QObject>
#include <QElapsedTimer>
#include <QTimer>
#include <QVector>
#include "atxovp_proto.h"
#include "aop_kbd.h"
#include "aop_screen.h"
#include <QPair>
#include <QVector>

class Simulator : public QObject {
    Q_OBJECT
public:
    static QMap<int, QString> postMeanings();   // for the simulated POST codes
    static QVector<uint8_t> postCodes();         // in boot order: how the app recognises the simulated BIOS
    explicit Simulator(QObject *parent = nullptr);
    void start();
    void stop();
    void wireIn(const QByteArray &bytes);       // host -> rig bytes

    // Fault scenarios (driven from the app's "Simulator" menu)
    void injectOvercurrent(int rail);
    void setSensorLost(bool on) { simLost_ = on; }       // the DS18B20 on the processor stops answering
    void setHangAtCode(int code) { hangCode_ = code; }   // -1 = no hang

signals:
    void wireOut(const QByteArray &bytes);      // rig -> host bytes

private:
    void tick();
    void handle(const aop_hdr_t *hdr, const uint8_t *payload);
    static void onFrame(void *ctx, const aop_hdr_t *hdr, const uint8_t *payload);
    void emitFrame(uint8_t src, uint16_t type, const void *p, uint16_t len, uint8_t flags = 0, uint8_t seq = 0);
    void powerOn(bool safe);
    void powerOff();
    void trip(int rail, int cause, int value);
    void sendState();
    void railCmd(const aop_rail_cmd_t &c, uint8_t seq);
    void logText(uint8_t src, const QString &t);
    void captureTick(uint64_t t_us);
    void sendEdges(const QVector<QPair<qint64, QPair<int, int>>> &edges, uint8_t flags);
    bool selected(int pin) const { return pin >= 0 && pin < 128 && ((cap_.pin_mask[pin / 64] >> (pin % 64)) & 1); }
    uint64_t now() const { return uint64_t(clock_.nsecsElapsed() / 1000); }

    QTimer        timer_;
    QElapsedTimer clock_;
    aop_rx_t      rx_;
    uint8_t       seqIsa_ = 0, seqSense_ = 0;

    int      state_ = AOP_PS_IDLE;
    uint16_t flags_ = AOP_PSF_ATX | AOP_PSF_CARD_FEED | AOP_PSF_ISA_READY;
    uint64_t tOn_ = 0, tStateChange_ = 0, nextPost_ = 0, nextVitals_ = 0, nextSamples_ = 0, nextSync_ = 0;
    bool     safeMode_ = false;
    double   level_[AOP_RAIL_COUNT] = {};      // 0..1 ramp level per switched rail
    double   rise_us_[AOP_RAIL_COUNT] = {};
    aop_powerup_timing_t timing_{};
    int      postIdx_ = 0;
    int      hangCode_ = -1;
    uint32_t pulse_ = 0;
    QVector<uint8_t> postSeq_;
    uint8_t  manualMask_ = 0;
    bool     manualPg_ = false;
    uint64_t partialDeadline_ = 0, lastTick_ = 0, nextLink_ = 0;
    uint32_t framesTx_ = 0;
    // logic analyser
    aop_capture_cfg_t cap_{};
    bool     capturing_ = false;
    int      lvl_[128] = {};
    qint64   lastGenNs_ = 0, lastEdgeNs_ = 0, trigT_ = -1;
    QVector<QPair<qint64, int>> postWrites_;
    QVector<QPair<uint64_t, uint32_t>> beeps_;   // scheduled (start us, duration us)
    bool hangBeeped_ = false;
    // board-test (ISA Rev 2.17 test firmware)
    void testCmd(const aop_test_cmd_t &c, uint8_t seq);
    void serialOut(uint64_t t, uint8_t port, const char *text);   // R57 sim console
    void snapshotTick(uint64_t t);
    bool snapStream_ = false, fpgaDone_ = false;
    uint16_t simThr_[6] = {2200, 2875, 2469, 1350, 1500, 1500}, simThrKept_[6] = {};
    bool simKeep_ = false;
    aop_temp_limits_t simLim_{0, AOP_TLS_VALID, AOP_TL_BOARD_MAX, AOP_TL_PROBE_DEF, 0};   // DS18B20 sensors and temperature limits
    double simWarm_ = 0;                                                                // 0..1, how warm the simulated PC is
    uint8_t simHot_ = 0;
    bool simLost_ = false;
    aop_crowbar_cfg_t simCb_{};
    aop_calibration_t simCal_{};
    void screenTick(uint64_t t);   // R9: the simulated PC's screen, in step with its POST codes
    aop_screen_t simScr_{};
    bool scrSend_ = false;
    uint64_t nextScr_ = 0;
    void sendScreenRegs();
    bool scrUsed_ = false, scrCursor_ = false;
    void diskTick(uint64_t t);     // the simulated PC reads its floppy
    aop_slot_status_t simSlot_{};
    aop_gfx_status_t simGfx_{};               // graphics card: stored video BIOS
    aop_fw_begin_t simUp_{};
    aop_romemu_status_t simRom_{};
    QByteArray simImg_, simChip_;             // video BIOS being loaded, BIOS chip on the ROM cable
    uint8_t simIp_[4] = {169, 254, 15, 15};
    uint16_t simPort_ = 5015;
    void romCmd(const aop_hdr_t *hdr, const uint8_t *payload);
    aop_hdd_status_t simHdd_{};
    uint32_t simHddLba_ = 0;
    uint64_t nextHdd_ = 0;
    QByteArray simSec_;                       // boot sector as it came: written back once
    void hddTick(uint64_t t);
public:
    int mouseX = 0, mouseY = 0, mouseB = 0, saved = -1;   // what the simulated card got
private:
    aop_disk_mount_t simDisk_[2] = {};
    uint64_t nextDisk_ = 0;
    int simLba_ = 0;
    uint64_t scrDos_ = 0;   // when the simulated DOS started
    void radioCmd(const aop_hdr_t *hdr, const uint8_t *payload);   // the ESP32, with no keyboard adapter
    aop_kbd_state_t simKbd_{};
    uint16_t simScan_ = 0xFFFF;
    bool simCalInit_ = false;
    uint64_t nextSnap_ = 0;
    uint32_t upSize_ = 0, slotSize_[2] = {340604, 0}, slotSeq_ = 2;   // sim: slot A holds an XC6SLX9 bitstream
    void scheduleBeeps(uint64_t t, const QVector<int> &pattern);   // durations ms, gap 250 ms
};
