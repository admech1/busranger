// Simulated rig: an ISA card + sense board pair that speaks the real wire protocol.
// Lets the app be built and tested before any firmware exists.
#pragma once
#include "floppysimrec.h"
#include <QMap>
#include <QObject>
#include <QElapsedTimer>
#include <QTimer>
#include <QVector>
#include "atxovp_proto.h"
#include "aop_kbd.h"
#include "aop_screen.h"
#include "cardbiossim.h"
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
    QImage cardPicture() const { return cb_.picture(); } // the card BIOS's screens; null = the PC's own text screen
    const CardBiosSim &cardBios() const { return cb_; }
    void newCard(bool withMenu);                         // two video BIOSes stored, graphics card and menu on; or a blank card
    enum FloppyFault { FloppyFine, FloppyNone, FloppySlow, FloppyNearSlow, FloppyShaky, FloppyEmpty, FloppyNoIndex, FloppyNoTrack0, FloppyJammed, FloppyLosesIn, FloppyLosesOut, Floppy40, FloppyWpStuck, FloppyFaults };
    static QString floppyFaultName(int f);
    void setFloppyFault(int f) { flFault_ = f; }
    void setFloppySelect0(bool on) { flSel0_ = on; }     // a drive with Shugart pins, jumper on select 0
    int floppyWrites() const { return flWrites_; }       // how often the write gate was asked for
    void setFloppyHead(int t) { simHead_ = t; }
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
    aop_vbios_list_t simVb_{0, 0, 0xFF, AOP_VBIOS_PLACES, {}};
    aop_menu_cfg_t simMenu_{};
    bool vbSplash_[AOP_VBIOS_PLACES] = {}, vbMenu_[AOP_VBIOS_PLACES] = {};   // what the stored image can do: start-up screen, card BIOS
    CardBiosSim cb_;
    CardBiosSim::Set menuSet() const;
    void menuSave(const CardBiosSim::Set &s);
    void cardBiosAt(uint8_t post, uint64_t t);
    void restartPc();
    int slotAt(int nth) const;
    uint8_t keysDown_[AOP_KBD_KEYS] = {};
    aop_gfx_status_t simGfx_{};               // graphics card: stored video BIOS
    aop_fw_begin_t simUp_{};
    aop_romemu_status_t simRom_{};
    QByteArray simImg_, simChip_;             // video BIOS being loaded, BIOS chip on the ROM cable
    uint8_t simIp_[4] = {169, 254, 15, 15};
    uint16_t simPort_ = 5015;
    aop_net_cfg_t simNet_{0, {}, {}, {}, {}, {}, "BUSRANGER"};   // a made-up home network: 192.168.1.x
    aop_wifi_net_t simWifi_{};
    aop_bt_status_t simBt_{0, 0, 0, 0xFF, 0, 0, {}, 0, {}};
    uint64_t wifiAt_ = 0, btAt_ = 0;
    bool wifiGood_ = false;
    void simIp(uint8_t *b, int last) const { b[0] = 192; b[1] = 168; b[2] = 1; b[3] = uint8_t(last); }
    void romCmd(const aop_hdr_t *hdr, const uint8_t *payload);
    void floppyCmd(const aop_hdr_t *hdr, const uint8_t *payload);   // a made-up 1.44 MB drive on the drive adaptor
    void floppyLines(int seq);
    aop_floppy_lines_t simFl_{};
    void floppyMove();
    int flFault_ = 0, flWrites_ = 0, flLeft_ = 0, flDir_ = 0;
    bool flHome_ = false, flSel0_ = false;
    bool flSel(uint16_t l) const { return l & (flSel0_ ? AOP_FL_MOTOR_A : AOP_FL_SELECT_A); }
    bool flMotor(uint16_t l) const { return flSel0_ ? l & AOP_FL_MOTOR_B : l & (AOP_FL_MOTOR_A | AOP_FL_MOTOR_B); }
    uint32_t flEach_ = 0;
    uint64_t flStep_ = 0;
    int simHead_ = 12;                                               // where its heads really are
    bool simChange_ = true, simErased_[2][90] = {};
    FloppySimRec flRec_;
    void floppyRec(const aop_hdr_t *hdr, const uint8_t *payload);
    void floppyRecStatus(int seq, uint8_t err = 0);
    uint64_t flTurn_ = 0, flPc_ = 0;                                 // next index hole, next visit of the PC
    uint64_t flCmd_ = 0, flNext_ = 0, flGate_ = 0;
    aop_hdd_status_t simHdd_{};
    uint32_t simHddLba_ = 0;
    uint64_t nextHdd_ = 0;
    QByteArray simSec_;                       // boot sector as it came: written back once
    void hddTick(uint64_t t);
public:
    int mouseX = 0, mouseY = 0, mouseB = 0, saved = -1; QByteArray menuKeys;   // what the simulated card got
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
