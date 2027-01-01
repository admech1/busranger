#include "simulator.h"
#include <QCoreApplication>
#include <algorithm>
#include "simbus.h"
#include "floppylines.h"
#include <QRandomGenerator>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace {
const int32_t kNominal[AOP_RAIL_COUNT] = {12000, 5000, 3300, -12000, -5000, 5000};
const int32_t kLoad[AOP_RAIL_COUNT]    = {2100, 6500, 1200, 80, 20, 300};
double noise(double amp) { return (QRandomGenerator::global()->generateDouble() * 2.0 - 1.0) * amp; }
}

Simulator::Simulator(QObject *parent) : QObject(parent)
{
    aop_rx_init(&rx_, &Simulator::onFrame, this);
    timer_.setInterval(5);
    connect(&timer_, &QTimer::timeout, this, &Simulator::tick);
    newCard(!QCoreApplication::applicationName().endsWith("-test"));
    postSeq_ = postCodes();
}

QVector<uint8_t> Simulator::postCodes()
{
    // Simulated POST sequence (generic, not any real BIOS)
    return {0x01, 0x02, 0x03, 0x05, 0x07, 0x08, 0x0A, 0x0C, 0x0E, 0x10, 0x12, 0x14, 0x16, 0x18, 0x1A, 0x1C,
            0x20, 0x22, 0x24, 0x26, 0x28, 0x2A, 0x2C, 0x2E, 0x30, 0x32, 0x34, 0x36, 0x38, 0x3A, 0x3C, 0x3E,
            0x40, 0x42, 0x45, 0x4E, 0x52, 0x55, 0x60, 0x63, 0x00};
}

// Written for the simulated BIOS only: not taken from any real BIOS or card manual
QMap<int, QString> Simulator::postMeanings()
{
    return {
        {0x01, tr("CPU has left reset")},
        {0x02, tr("CPU registers and flags checked")},
        {0x03, tr("BIOS ROM checksum is right")},
        {0x05, tr("CMOS memory can be read and written")},
        {0x07, tr("Chipset set to safe defaults")},
        {0x08, tr("Timer 0 is counting")},
        {0x0A, tr("Memory refresh is running")},
        {0x0C, tr("Keyboard controller answers")},
        {0x0E, tr("Keyboard controller passed its own test")},
        {0x10, tr("First 64 KB of RAM found")},
        {0x12, tr("First 64 KB of RAM checked")},
        {0x14, tr("Stack placed in RAM")},
        {0x16, tr("Interrupt vectors filled in")},
        {0x18, tr("First interrupt controller set up")},
        {0x1A, tr("Second interrupt controller set up")},
        {0x1C, tr("DMA controllers set up")},
        {0x20, tr("Real-time clock is ticking")},
        {0x22, tr("CMOS checksum is right")},
        {0x24, tr("Speaker checked")},
        {0x26, tr("Looking for the video card")},
        {0x28, tr("Video BIOS found and started")},
        {0x2A, tr("Text mode on, start page shown")},
        {0x2C, tr("Counting memory below 1 MB")},
        {0x2E, tr("Counting memory above 1 MB")},
        {0x30, tr("Memory patterns checked")},
        {0x32, tr("Memory size stored")},
        {0x34, tr("Address line A20 works")},
        {0x36, tr("Cache switched on")},
        {0x38, tr("Keyboard reset sent")},
        {0x3A, tr("Keyboard answers")},
        {0x3C, tr("Keyboard lights set")},
        {0x3E, tr("Setup key not pressed")},
        {0x40, tr("Serial ports found")},
        {0x42, tr("Printer ports found")},
        {0x45, tr("Maths coprocessor found")},
        {0x4E, tr("Floppy controller answers")},
        {0x52, tr("Drive A found")},
        {0x55, tr("Looking for option ROMs")},
        {0x60, tr("Option ROMs done")},
        {0x63, tr("Settings table shown")},
        {0x00, tr("POST finished, starting DOS")},
    };
}

void Simulator::start()
{
    clock_.start();
    timer_.start();
    nextSync_ = 1000000;
    QTimer::singleShot(0, this, &Simulator::sendState);      // so that the app knows at once whether the PC is on
}

void Simulator::stop() { timer_.stop(); }

void Simulator::wireIn(const QByteArray &bytes)
{
    aop_rx_feed(&rx_, reinterpret_cast<const uint8_t *>(bytes.constData()), size_t(bytes.size()));
}

void Simulator::onFrame(void *ctx, const aop_hdr_t *hdr, const uint8_t *payload)
{
    static_cast<Simulator *>(ctx)->handle(hdr, payload);
}

void Simulator::emitFrame(uint8_t src, uint16_t type, const void *p, uint16_t len, uint8_t flags, uint8_t seq)
{
    QByteArray out(AOP_MAX_WIRE, 0);
    if (!(flags & AOP_F_RESPONSE))
        seq = (src == AOP_NODE_ISA) ? seqIsa_++ : seqSense_++;
    size_t n = aop_frame_build(reinterpret_cast<uint8_t *>(out.data()), flags, src, AOP_NODE_HOST, seq, type, p, len);
    out.resize(int(n));
    framesTx_++;
    emit wireOut(out);
}

void Simulator::radioCmd(const aop_hdr_t *hdr, const uint8_t *payload)
{
    auto answer = [&](uint16_t type, const void *p, size_t n) { emitFrame(AOP_NODE_RADIO, type, p, uint16_t(n), AOP_F_RESPONSE, hdr->seq); };
    switch (hdr->type) {
    case AOP_PING: answer(AOP_PING, payload, hdr->len); break;
    case AOP_DEVICE_INFO: {
        aop_device_info_t d{};
        d.node = AOP_NODE_RADIO;
        d.fw_minor = 3;
        std::strncpy(d.fw_build, "sim", sizeof d.fw_build);
        answer(AOP_DEVICE_INFO, &d, sizeof d);
        break;
    }
    case AOP_WIFI_STATUS: {
        aop_wifi_status_t s{};
        s.last_scan_count = simScan_;
        if (simWifi_.on && wifiGood_ && now() >= wifiAt_) { s.state = AOP_WS_JOINED; s.channel = 6; s.rssi_dbm = -48; s.ssid_len = simWifi_.ssid_len; std::memcpy(s.ssid, simWifi_.ssid, 32); simIp(s.ip, 88); }
        s.uptime_s = uint32_t(now() / 1000000);
        s.free_heap = 200 * 1024;
        answer(AOP_WIFI_STATUS, &s, sizeof s);
        break;
    }
    case AOP_WIFI_SCAN:
        simScan_ = 3;
        for (int i = 0; i < 3; i++) {
            aop_wifi_ap_t a{};
            a.index = uint16_t(i); a.count = 3; a.rssi_dbm = int8_t(-45 - 15 * i); a.channel = uint8_t(1 + 5 * i); a.auth = 3;
            a.ssid_len = uint8_t(std::snprintf(a.ssid, sizeof a.ssid, "simulated-%d", i + 1));
            answer(AOP_WIFI_AP, &a, sizeof a);
        }
        { aop_wifi_scan_done_t d{AOP_WSS_OK, 0, 3, 2500}; answer(AOP_WIFI_SCAN_DONE, &d, sizeof d); }
        break;
    case AOP_WIFI_CFG: {                               // joins any network whose password is not "wrong..."
        aop_wifi_cfg_t c;
        aop_wifi_net_t &s = simWifi_;
        uint8_t bad = 0;
        if (hdr->len >= sizeof c) {
            std::memcpy(&c, payload, sizeof c);
            if (c.op == AOP_WO_JOIN && (!c.ssid_len || c.ssid_len > 32 || (c.pass_len && c.pass_len < 8) || c.pass_len > 64)) bad = 1;
            else if (c.op == AOP_WO_JOIN) {
                s = {};
                s.on = 1; s.mode = c.mode; s.has_pass = c.pass_len != 0; s.ssid_len = c.ssid_len; std::memcpy(s.ssid, c.ssid, c.ssid_len); std::memcpy(s.ip, c.ip, 16);
                wifiGood_ = std::memcmp(c.pass, "wrong", 5) != 0;
                wifiAt_ = now() + 1500000;
            } else if (c.op == AOP_WO_OFF) s.on = 0;
            else if (c.op == AOP_WO_ON) { s.on = s.ssid_len != 0; wifiAt_ = now() + 1500000; }
            else if (c.op == AOP_WO_FORGET) s = {};
        }
        aop_wifi_net_t o = s;
        if (o.on) {
            const bool done = now() >= wifiAt_;
            o.state = !done ? AOP_WS_JOINING : wifiGood_ ? AOP_WS_JOINED : AOP_WS_KBD_LINK;
            o.why = done && !wifiGood_ ? AOP_WY_PASSWORD : AOP_WY_OK;
            if (done && wifiGood_) { o.channel = 6; o.rssi_dbm = -48; if (o.mode == AOP_NM_AUTO) { simIp(o.ip, 88); simIp(o.gateway, 1); simIp(o.dns, 1); const uint8_t m[4] = {255, 255, 255, 0}; std::memcpy(o.mask, m, 4); } }
        }
        if (bad) o.why = AOP_WY_BAD;
        cb_.wifi = o.state == AOP_WS_JOINED ? QString("%1.%2.%3.%4").arg(o.ip[0]).arg(o.ip[1]).arg(o.ip[2]).arg(o.ip[3]) : QString();
        answer(AOP_WIFI_NET, &o, sizeof o);
        break;
    }
    case AOP_BT_CMD: {                                 // one made-up keyboard; pairing asks for six digits and takes 4 s
        aop_bt_cmd_t c;
        aop_bt_status_t &s = simBt_;
        if (hdr->len >= sizeof c) {
            std::memcpy(&c, payload, sizeof c);
            if (c.op == AOP_BO_ON) s.state = s.paired ? AOP_BS_CONNECTED : AOP_BS_ON;
            else if (c.op == AOP_BO_OFF) s.state = AOP_BS_OFF;
            else if (c.op == AOP_BO_SEARCH) {
                if (s.state == AOP_BS_OFF) s.state = AOP_BS_ON;
                aop_bt_device_t d{0, AOP_BK_KEYBOARD, 0, {2, 1, 1, 1, 1, 1}, -52, "Simulated keyboard"}, m{1, AOP_BK_MOUSE, 0, {2, 1, 1, 1, 1, 2}, -60, "Simulated mouse"};
                answer(AOP_BT_DEVICE, &d, sizeof d); answer(AOP_BT_DEVICE, &m, sizeof m);
                const aop_bt_done_t e{0, 2};
                answer(AOP_BT_DONE, &e, sizeof e);
            } else if (c.op == AOP_BO_PAIR) { s.state = AOP_BS_PAIRING; s.passkey = 48213; std::memcpy(s.name, c.name, sizeof s.name); std::memcpy(s.addr, c.addr, 6); s.err = 0; btAt_ = now() + 4000000; }
            else if (c.op == AOP_BO_FORGET) { s.paired = 0; std::memset(s.name, 0, sizeof s.name); if (s.state != AOP_BS_OFF) s.state = AOP_BS_ON; }
        }
        if (s.state == AOP_BS_PAIRING && now() >= btAt_) { s.passkey = 0; s.err = s.name[10] == 'k' ? 0 : AOP_BE_NO_KEYBOARD; s.paired = !s.err; s.state = s.paired ? AOP_BS_CONNECTED : AOP_BS_ON; if (!s.paired) std::memset(s.name, 0, sizeof s.name); }
        s.battery = s.state == AOP_BS_CONNECTED ? 85 : 0xFF;
        answer(AOP_BT_STATUS, &s, sizeof s);
        break;
    }
    case AOP_KBD_REPORT: {
        aop_kbd_report_t r;
        if (hdr->len < sizeof r) break;
        std::memcpy(&r, payload, sizeof r);
        aop_kbd_status_t s{};
        s.seq = r.seq;
        s.link = r.mode == AOP_KBD_TEST ? AOP_KL_TEST : r.mode == AOP_KBD_ADAPTER ? AOP_KL_DELIVERED : AOP_KL_OFF;
        if (r.mode == AOP_KBD_ADAPTER) {               // a simulated keyboard module: the card BIOS's menu takes its keys, the simulated DOS doesn't
            const uint8_t mac[6] = {0x02, 0x15, 0x15, 0x15, 0x15, 0x16};
            std::memcpy(s.adapter, mac, 6);
            s.rssi_dbm = -40;
            s.leds = state_ == AOP_PS_RUNNING ? 0x88 : 0xA8;
            uint8_t k[AOP_KBD_KEYS] = {};
            std::memcpy(k, r.keys, std::min<size_t>(r.nkeys, AOP_KBD_KEYS));
            static const QMap<uint8_t, uint8_t> to{{0x1B, CardBiosSim::X}, {0x52, CardBiosSim::Up}, {0x51, CardBiosSim::Down}, {0x50, CardBiosSim::Left}, {0x4F, CardBiosSim::Right}, {0x28, CardBiosSim::Enter}, {0x58, CardBiosSim::Enter}, {0x29, CardBiosSim::Esc}};
            for (uint8_t u : k) if (u && !std::count(std::begin(keysDown_), std::end(keysDown_), u) && to.contains(u)) cb_.key(to[u], now());
            std::memcpy(keysDown_, k, sizeof k);
        }
        if (r.mode == AOP_KBD_TEST)
            s.ncodes = uint8_t(aop_kbd_update(&simKbd_, r.set ? r.set : 2, r.mods, r.keys, std::min<size_t>(r.nkeys, AOP_KBD_KEYS), s.codes, sizeof s.codes));
        else simKbd_ = {};
        answer(AOP_KBD_STATUS, &s, sizeof s);
        break;
    }
    default: break;
    }
}

// The BIOS module with a made-up BIOS chip on the ROM cable.
void Simulator::romCmd(const aop_hdr_t *hdr, const uint8_t *payload)
{
    if (hdr->type == AOP_FLOPPY_REC || hdr->type == AOP_FLOPPY_REC_READ) { floppyRec(hdr, payload); return; }
    if (hdr->type == AOP_FLOPPY_CMD) { floppyCmd(hdr, payload); return; }
    aop_romemu_status_t &s = simRom_;
    const bool pcOn = state_ != AOP_PS_IDLE;
    s.err = AOP_RX_OK;
    if (hdr->type == AOP_ROMEMU_CMD) {
        aop_romemu_cmd_t c{};
        std::memcpy(&c, payload, hdr->len < sizeof c ? hdr->len : sizeof c);
        if (c.op == AOP_RE_DUMP) {
            if (pcOn) s.err = AOP_RX_PC_ON;
            else {
                QByteArray d(65536, char(0xFF));
                const QByteArray t = "SIMULATED PC  BIOS v1.00";
                for (int i = 0; i < 40000; i++) d[i] = char((i * 7 + (i >> 5)) & 0xFF);
                d.replace(0xE000, t.size(), t);
                const char end[] = "\xEA\x5B\xE0\x00\xF0" "12/29/26";
                d.replace(0xFFF0, 13, QByteArray(end, 13));
                simChip_.clear();
                while (simChip_.size() < int(c.size)) simChip_ += d;   // a smaller chip shows several times
                simChip_ = simChip_.right(int(c.size));
            }
        }
        if (c.op == AOP_RE_CONFIG) {
            if (s.state != AOP_RS_IDLE) s.err = AOP_RX_BUSY;
            else if (c.size < 8192 || c.size > AOP_ROMEMU_MAX || (c.size & (c.size - 1))) s.err = AOP_RX_SIZE;
            else { simChip_ = QByteArray(int(c.size), 0); s.kind = c.kind; s.flags = c.flags; s.sector_log2 = c.sector_log2; s.mfr = c.mfr; s.dev = c.dev; }
        }
        if (c.op == AOP_RE_ARM) {
            if (aop_crc32(reinterpret_cast<const uint8_t *>(simChip_.constData()), size_t(simChip_.size()), 0) != c.crc32) s.err = AOP_RX_CRC;
            else s.state = AOP_RS_WAIT;
        }
        if (c.op == AOP_RE_DISARM) s.state = AOP_RS_IDLE;
        if (c.op == AOP_RE_SAVE) s.saved = 1;
        if (c.op == AOP_RE_LOAD) s.err = AOP_RX_NO_IMAGE;
    } else if (hdr->type == AOP_ROMEMU_DATA && hdr->len > 4) {
        uint32_t o;
        std::memcpy(&o, payload, 4);
        if (o + hdr->len - 4u <= uint32_t(simChip_.size())) {
            simChip_.replace(int(o), hdr->len - 4, reinterpret_cast<const char *>(payload) + 4, hdr->len - 4);
            const uint8_t ok = 0;
            emitFrame(AOP_NODE_BIOS, AOP_ACK, &ok, 1, AOP_F_RESPONSE, hdr->seq);
            return;
        }
        s.err = AOP_RX_SIZE;
    } else if (hdr->type == AOP_ROMEMU_READ && hdr->len >= sizeof(aop_romemu_read_t)) {
        aop_romemu_read_t r;
        std::memcpy(&r, payload, sizeof r);
        if (r.len && r.len <= 1008 && r.offset + r.len <= uint32_t(simChip_.size())) {
            QByteArray p(4, 0);
            std::memcpy(p.data(), &r.offset, 4);
            p += simChip_.mid(int(r.offset), int(r.len));
            emitFrame(AOP_NODE_BIOS, AOP_ROMEMU_DATA, p.constData(), uint16_t(p.size()), AOP_F_RESPONSE, hdr->seq);
            return;
        }
        s.err = AOP_RX_NO_IMAGE;
    } else return;
    if (s.state == AOP_RS_WAIT && pcOn) s.state = AOP_RS_ON;
    if (s.state == AOP_RS_ON && !pcOn) s.state = AOP_RS_WAIT;
    s.socket_mv = pcOn ? 5010 : 0;
    s.size = uint32_t(simChip_.size());
    s.crc32 = aop_crc32(reinterpret_cast<const uint8_t *>(simChip_.constData()), size_t(simChip_.size()), 0);
    emitFrame(AOP_NODE_BIOS, AOP_ROMEMU_STATUS, &s, sizeof s, AOP_F_RESPONSE, hdr->seq);
}

void Simulator::floppyCmd(const aop_hdr_t *hdr, const uint8_t *payload)
{
    using namespace fl;
    aop_floppy_cmd_t c{};
    std::memcpy(&c, payload, hdr->len < sizeof c ? hdr->len : sizeof c);
    flCmd_ = now();
    const bool sel = flSel(simFl_.lines), motor = flMotor(simFl_.lines);
    const uint8_t job = simFl_.on ? simFl_.err : uint8_t(AOP_RX_OK);     // a refusal is only in the answer; the messages in between keep the result of the last movement
    if (c.op != AOP_FO_STATUS || !simFl_.on) simFl_.err = AOP_RX_OK;
    const uint16_t hand = 1u << DENS | 1u << MOTA | 1u << SELB | 1u << SELA | 1u << MOTB | 1u << DIR | 1u << SIDE;
    const uint64_t t = now();
    const auto move = [&](int n) {
        const uint64_t each = c.step_us ? c.step_us : 6000;
        flEach_ = uint32_t(each); flLeft_ = qAbs(n); flDir_ = n > 0 ? 1 : -1; flStep_ = t;
        simFl_.lines = uint16_t(n > 0 ? simFl_.lines | 1u << DIR : simFl_.lines & ~(1u << DIR));
        const int head = qBound(0, simHead_ + n, 82);
        flRec_.at(t, n > 0 ? AOP_FL_DIR : 0, n > 0 ? 0 : AOP_FL_DIR);
        for (int i = 0; i < qAbs(n); i++) { flRec_.at(t + 1 + uint64_t(i) * each, AOP_FL_STEP, 0); flRec_.at(t + 101 + uint64_t(i) * each, 0, AOP_FL_STEP); }
        if (sel && n) flRec_.at(t + 102 + uint64_t(qAbs(n) - 1) * each, head ? 0 : AOP_FL_TRACK0, uint16_t(AOP_FL_DSKCHG | (head ? AOP_FL_TRACK0 : 0)));
    };
    floppyMove();
    if (flLeft_ && (c.op == AOP_FO_STEP || c.op == AOP_FO_TRACK0 || c.op == AOP_FO_WRITE)) { simFl_.err = AOP_RX_BUSY; floppyLines(hdr->seq); simFl_.err = job; return; }
    switch (c.op) {
    case AOP_FO_ON: flLeft_ = 0; flHome_ = false; simFl_ = {}; simFl_.on = 1; simFl_.mode = c.mode; simFl_.cyl = -1; flNext_ = 0; flRec_.stop(t); flRec_.reset(); flTurn_ = flPc_ = t; break;
    case AOP_FO_OFF: flLeft_ = 0; flHome_ = false; flRec_.stop(t); flRec_.reset(); simFl_ = {}; break;
    case AOP_FO_SET:
        if (!simFl_.on || simFl_.mode != AOP_FM_CONTROLLER || c.mask & ~hand) { simFl_.err = AOP_RX_REFUSED; break; }
        simFl_.lines = uint16_t((simFl_.lines & ~c.mask) | (c.lines & c.mask));
        flRec_.at(t, c.lines & c.mask, c.mask & ~c.lines);
        if (c.mask & AOP_FL_SELECT_A) { const uint16_t in = uint16_t((simHead_ ? 0 : AOP_FL_TRACK0) | (simChange_ ? AOP_FL_DSKCHG : 0)); flRec_.at(t, c.lines & AOP_FL_SELECT_A ? in : 0, c.lines & AOP_FL_SELECT_A ? 0 : in | AOP_FL_INDEX); }
        break;
    case AOP_FO_STEP: if (simFl_.on && simFl_.mode == AOP_FM_CONTROLLER) move(c.flags & 1 ? c.steps : -int(c.steps)); else simFl_.err = AOP_RX_NOT_ON; break;
    case AOP_FO_TRACK0:
        if (!simFl_.on || simFl_.mode != AOP_FM_CONTROLLER) simFl_.err = AOP_RX_NOT_ON;
        else if (!sel || flSel0_) simFl_.err = AOP_RX_REFUSED;             // the card only knows the two select lines of a PC
        else { const bool blind = flFault_ == FloppyNoTrack0 || flFault_ == FloppyNone; move(blind ? -90 : flFault_ == FloppyJammed ? 0 : -simHead_); flHome_ = blind; if (!flLeft_) simFl_.cyl = 0; }
        break;
    case AOP_FO_WRITE:
        flWrites_++;
        if (!simFl_.on || c.key != AOP_FLOPPY_WRITE_KEY || simFl_.mode != AOP_FM_CONTROLLER) simFl_.err = AOP_RX_REFUSED;
        else if (!sel || !motor) simFl_.err = AOP_RX_REFUSED;
        else { simErased_[simFl_.lines >> SIDE & 1][simHead_] = true; flGate_ = now() + 200000; flRec_.at(t, AOP_FL_WGATE, 0); flRec_.at(t + 200000, 0, AOP_FL_WGATE); }
        break;
    default: break;
    }
    floppyLines(hdr->seq);
    if (simFl_.err && simFl_.on) simFl_.err = job;
}

QString Simulator::floppyFaultName(int f)
{
    const QString n[] = {tr("Good drive"), tr("No drive"), tr("Turns 4 % too slow"), tr("Turns 1.2 % too slow"), tr("Speed not steady"), tr("No disk in it"), tr("Index sensor broken"), tr("Track 0 sensor broken"),
                         tr("Heads don't move"), tr("Loses steps on the way in"), tr("Loses steps on the way out"), tr("Has only 40 tracks"), tr("Write protect sensor stuck")};
    return n[qBound(0, f, FloppyFaults - 1)];
}

// The steps that are due by now, one after the other as the card gives them
void Simulator::floppyMove()
{
    using namespace fl;
    for (; flLeft_ && now() >= flStep_ + flEach_; flStep_ += flEach_) {
        flLeft_--;
        simFl_.steps++;
        simFl_.changed |= 1u << STEP;
        const bool miss = flFault_ == FloppyJammed || (flFault_ == FloppyLosesIn && flDir_ > 0 && simFl_.steps % 13 == 0) || (flFault_ == FloppyLosesOut && flDir_ < 0 && simFl_.steps % 27 == 0);
        if (flSel(simFl_.lines) && flFault_ != FloppyNone) {
            if (!miss) simHead_ = qBound(0, simHead_ + flDir_, flFault_ == Floppy40 ? 41 : 82);
            if (flFault_ != FloppyEmpty) simChange_ = false;
        }
        if (flSel0_) simFl_.cyl = -1;
        if (simFl_.cyl >= 0) simFl_.cyl = int16_t(qMax(0, simFl_.cyl + flDir_));
        if (flSel(simFl_.lines) && !flSel0_ && !simHead_ && flFault_ != FloppyNoTrack0 && flFault_ != FloppyNone) { simFl_.cyl = 0; }
        if (!flLeft_ && flHome_) { simFl_.err = AOP_RX_NO_TRACK0; flHome_ = false; }
    }
}

void Simulator::floppyRecStatus(int seq, uint8_t err)
{
    aop_floppy_rec_status_t s = flRec_.status();
    s.err = err;
    emitFrame(AOP_NODE_BIOS, AOP_FLOPPY_REC_STATUS, &s, sizeof s, seq < 0 ? 0 : AOP_F_RESPONSE, uint8_t(seq));
}

void Simulator::floppyRec(const aop_hdr_t *hdr, const uint8_t *payload)
{
    if (hdr->type == AOP_FLOPPY_REC_READ) {
        aop_romemu_read_t r{};
        std::memcpy(&r, payload, hdr->len < sizeof r ? hdr->len : sizeof r);
        const auto &d = flRec_.data();
        if (flRec_.busy() || r.len > 1008 || r.offset > d.size() || r.len > d.size() - r.offset) { floppyRecStatus(hdr->seq, AOP_RX_SIZE); return; }
        QByteArray p(reinterpret_cast<const char *>(&r.offset), 4);
        p.append(reinterpret_cast<const char *>(d.data()) + r.offset, qsizetype(r.len));
        emitFrame(AOP_NODE_BIOS, AOP_FLOPPY_REC_DATA, p.constData(), uint16_t(p.size()), AOP_F_RESPONSE, hdr->seq);
        return;
    }
    aop_floppy_rec_t c{};
    std::memcpy(&c, payload, hdr->len < sizeof c ? hdr->len : sizeof c);
    flCmd_ = now();
    uint8_t err = AOP_RX_OK;
    if (c.op == AOP_FR_ARM) err = simFl_.on ? flRec_.arm(c, now()) : uint8_t(AOP_RX_NOT_ON);
    if (c.op == AOP_FR_STOP) flRec_.stop(now());
    if (c.op == AOP_FR_NOW) flRec_.now(now());
    floppyRecStatus(hdr->seq, err);
}

void Simulator::floppyLines(int seq)
{
    using namespace fl;
    simFl_.supported = 3;
    const uint16_t in = 1u << INDEX | 1u << TRK00 | 1u << WPT | 1u << RDATA | 1u << DSKCHG;
    aop_floppy_lines_t s = simFl_;
    s.lines &= uint16_t(~in);
    bool sel = flSel(s.lines), turn = flMotor(s.lines);
    int head = simHead_;
    if (s.on && s.mode == AOP_FM_TAP) {                                  // a PC that reads its drive for a second in every four
        const uint64_t ms = now() / 1000 % 4000;
        sel = turn = state_ == AOP_PS_RUNNING && ms < 1500;
        head = int(ms / 100);
        if (sel) { s.lines = 1u << SELA | 1u << MOTA | (ms / 50 % 2 ? 1u << SIDE : 0); s.changed |= 1u << STEP | 1u << SIDE; }
        s.cyl = int16_t(sel ? head : -1);
        if (sel) s.steps = uint32_t(head);
    }
    const int bad = s.mode == AOP_FM_CONTROLLER ? flFault_ : 0;
    if (s.on && sel && bad != FloppyNone) {
        if (bad == FloppyWpStuck || bad == FloppyEmpty) s.lines |= 1u << WPT;
        if (bad == FloppyEmpty) { turn = false; s.lines |= 1u << DSKCHG; }
        if (bad == FloppyJammed) s.lines |= 1u << TRK00;
        if (!head && bad != FloppyNoTrack0) s.lines |= 1u << TRK00;
        if (simChange_ && s.mode == AOP_FM_CONTROLLER) s.lines |= 1u << DSKCHG;
        if (turn) {
            const bool erased = simErased_[s.lines >> SIDE & 1][head];
            s.changed |= 1u << INDEX | (erased ? 0 : 1u << RDATA);
            s.rpm_x10 = uint16_t((bad == FloppySlow ? 2880 : bad == FloppyNearSlow ? 2964 : 3001) + (bad == FloppyShaky ? now() / 100000 % 8 * 12 : now() / 100000 % 3));
            s.rd_pulses = erased ? 40 : 71000 + uint32_t(now() / 100000 % 700);
            if (bad == FloppyNoIndex) { s.rpm_x10 = 0; s.rd_pulses = 0; s.changed &= uint16_t(~(1u << INDEX)); }
        }
    }
    if (now() < flGate_) s.lines |= 1u << WGATE;
    simFl_.changed = 0;
    emitFrame(AOP_NODE_BIOS, AOP_FLOPPY_LINES, &s, sizeof s, seq < 0 ? 0 : AOP_F_RESPONSE, seq);
}

void Simulator::handle(const aop_hdr_t *hdr, const uint8_t *payload)
{
    if (hdr->dst == AOP_NODE_RADIO) { radioCmd(hdr, payload); return; }
    if (hdr->dst == AOP_NODE_BIOS) { romCmd(hdr, payload); return; }
    switch (hdr->type) {
    case AOP_DEVICE_INFO: {
        aop_device_info_t isa{}, sense{};
        const uint8_t uidIsa[12] = {0xE6, 0x61, 0x38, 0x52, 0x83, 0x4F, 0x2A, 0x11};
        const uint8_t uidSense[12] = {0x20, 0x00, 0x3A, 0x00, 0x15, 0x51, 0x4B, 0x30, 0x31, 0x38, 0x36, 0x30};
        isa.node = AOP_NODE_ISA;  isa.hw_rev = 217; isa.fw_minor = 1;
        std::memcpy(isa.uid, uidIsa, 12);  std::memcpy(isa.partner_uid, uidSense, 12);
        isa.caps = AOP_CAP_PARTNER_LINK | AOP_CAP_USB_HOST; isa.capture_bytes = 400 * 1024;
        std::strncpy(isa.fw_build, "sim", sizeof isa.fw_build);
        sense = isa;
        sense.node = AOP_NODE_SENSE; sense.hw_rev = 15;
        std::memcpy(sense.uid, uidSense, 12); std::memcpy(sense.partner_uid, uidIsa, 12);
        sense.capture_bytes = 64 * 1024;
        emitFrame(AOP_NODE_ISA, AOP_DEVICE_INFO, &isa, sizeof isa, AOP_F_RESPONSE, hdr->seq);
        emitFrame(AOP_NODE_SENSE, AOP_DEVICE_INFO, &sense, sizeof sense, AOP_F_RESPONSE, hdr->seq);
        break;
    }
    case AOP_SCREEN_CFG: {
        if (hdr->dst != AOP_NODE_ISA || hdr->len < sizeof(aop_screen_cfg_t)) break;
        if (payload[0] & AOP_SCF_CLEAR) aop_scr_clear(&simScr_);
        if (payload[0] & AOP_SCF_RESEND) aop_scr_all(&simScr_);
        scrSend_ = (payload[0] & AOP_SCF_SEND) && !(payload[1] & 1);
        sendScreenRegs();
        break;
    }
    case AOP_PING:
        emitFrame(uint8_t(hdr->dst == AOP_NODE_ISA ? AOP_NODE_ISA : AOP_NODE_SENSE), AOP_PING, payload, hdr->len,
                  AOP_F_RESPONSE, hdr->seq);
        break;
    case AOP_POWER_CMD:
        if (hdr->len >= 1) {
            switch (payload[0]) {
            case AOP_PWR_ON: powerOn(false); break;
            case AOP_PWR_SAFE_FIRST: powerOn(true); break;
            case AOP_PWR_OFF: powerOff(); break;
            case AOP_PWR_CYCLE: powerOff(); tStateChange_ = now(); state_ = AOP_PS_OFF_WAIT; sendState(); break;
            }
        }
        break;
    case AOP_SEQUENCE: {   // sim (R2): validate like the firmware, apply the final rail state, report
        aop_sequence_t q{};
        std::memcpy(&q, payload, hdr->len < sizeof q ? hdr->len : sizeof q);
        aop_sequence_status_t st{};
        st.ts_us = now();
        if (q.cmd == 2) { st.result = 2; st.reason = AOP_SEQR_USER; emitFrame(AOP_NODE_SENSE, AOP_SEQUENCE_STATUS, &st, sizeof st); break; }
        if (q.cmd != 1) break;
        uint8_t m = 0;
        bool pg = false, needArm = false;
        for (int i = 0; i < q.nsteps && i < AOP_SEQ_MAX_STEPS; i++) {
            const auto &x = q.step[i];
            if (x.op == AOP_SEQ_RAILS_ON) m |= x.rail_mask & 0x0F;
            if (x.op == AOP_SEQ_RAILS_OFF) m &= uint8_t(~x.rail_mask);
            if (x.op == AOP_SEQ_RELEASE_PG) pg = true;
            if (x.op == AOP_SEQ_HOLD_PG) pg = false;
            if (m && !(m & (1 << AOP_RAIL_P5))) needArm = true;
        }
        if (needArm && !(q.flags & (AOP_RC_ARMED | AOP_RC_OVERRIDE))) {
            st.result = 3; st.reason = AOP_SEQR_NEEDS_ARM;
            emitFrame(AOP_NODE_SENSE, AOP_SEQUENCE_STATUS, &st, sizeof st);
            break;
        }
        aop_rail_cmd_t c{};
        c.on_mask = m;
        c.flags = uint8_t(AOP_RC_ARMED | (pg ? AOP_RC_RELEASE_PG : 0));
        railCmd(c, hdr->seq);
        st.result = 1; st.step = q.nsteps ? q.nsteps - 1 : 0;
        emitFrame(AOP_NODE_SENSE, AOP_SEQUENCE_STATUS, &st, sizeof st);
        break;
    }
    case AOP_RAIL_CMD:
        if (hdr->len >= sizeof(aop_rail_cmd_t)) {
            aop_rail_cmd_t c;
            std::memcpy(&c, payload, sizeof c);
            railCmd(c, hdr->seq);
        }
        break;
    case AOP_CAPTURE_ARM:
        if (hdr->len >= sizeof(aop_capture_cfg_t)) {
            std::memcpy(&cap_, payload, sizeof cap_);
            if (cap_.period_ns == 0) cap_.period_ns = 10;
            const bool running = state_ == AOP_PS_RUNNING || (state_ == AOP_PS_MANUAL && manualPg_);
            const bool inReset = !running && state_ != AOP_PS_IDLE && state_ != AOP_PS_TRIPPED;
            SimBus::idleLevels(lvl_, running || inReset, inReset);
            capturing_ = true;
            trigT_ = -1;
            lastGenNs_ = lastEdgeNs_ = qint64(now()) * 1000;
            if (cap_.mode != AOP_CAP_TRIGGERED) {
                QVector<QPair<qint64, QPair<int, int>>> snap;
                for (int p = 0; p < 128; p++) if (selected(p)) snap.push_back({lastEdgeNs_, {p, lvl_[p] < 0 ? 0 : lvl_[p]}});
                sendEdges(snap, 1);
            }
            uint8_t st[2] = {uint8_t(cap_.mode == AOP_CAP_TRIGGERED ? 2 : 1), 0};
            emitFrame(AOP_NODE_ISA, AOP_CAPTURE_STATUS, st, 2);
        }
        break;
    case AOP_CAPTURE_ABORT: {
        capturing_ = false;
        uint8_t st[2] = {0, 0};
        emitFrame(AOP_NODE_ISA, AOP_CAPTURE_STATUS, st, 2);
        break;
    }
    case AOP_ESTOP:
        trip(-1, 7, 0);
        break;
    case AOP_THRESHOLDS: {   // sim: echo / remember (pin mV)
        aop_thresholds2_t t{};
        std::memcpy(&t, payload, hdr->len < sizeof t ? hdr->len : sizeof t);
        bool any = false;
        for (uint16_t v : t.comp_mv) any |= v != 0;
        static const uint16_t max[6] = {2200, 2875, 2469, 1350, 2100, 2250};   // like the rev 15 firmware
        if (any) for (int i = 0; i < 6; i++) if (t.comp_mv[i]) simThr_[i] = std::min(t.comp_mv[i], max[i]);
        const bool busy = state_ != AOP_PS_IDLE && state_ != AOP_PS_TRIPPED && t.cmd != AOP_THC_NONE;   // like the firmware: only with the PC side off
        if (!busy && t.cmd == AOP_THC_KEEP) { std::memcpy(simThrKept_, simThr_, sizeof simThr_); simKeep_ = true; }
        if (!busy && t.cmd == AOP_THC_FORGET) simKeep_ = false;
        t.state = uint8_t(AOP_THS_VALID | (busy ? AOP_THS_FAILED : 0) | (simKeep_ ? AOP_THS_KEEP : 0) |
                          (simKeep_ && !std::memcmp(simThrKept_, simThr_, sizeof simThr_) ? AOP_THS_MATCH : 0));
        std::memcpy(t.comp_mv, simThr_, sizeof simThr_);
        emitFrame(AOP_NODE_SENSE, AOP_THRESHOLDS, &t, sizeof t, AOP_F_RESPONSE, hdr->seq);
        break;
    }
    case AOP_TEMP_LIMITS: {   // like the firmware: used at once, stored when the PC side is off
        aop_temp_limits_t l{};
        std::memcpy(&l, payload, hdr->len < sizeof l ? hdr->len : sizeof l);
        uint8_t refused = 0;
        if (l.cmd == 1) {
            const bool ok = l.board_c10 >= AOP_TL_BOARD_MIN && l.board_c10 <= AOP_TL_BOARD_MAX &&
                            (l.probe_c10 == AOP_TEMP_NONE || (l.probe_c10 >= AOP_TL_PROBE_MIN && l.probe_c10 <= AOP_TL_PROBE_MAX));
            if (ok && (l.options & AOP_TLO_SET)) simLim_.options = l.options & AOP_TLO_LOST_OFF;
            if (ok) { simLim_.board_c10 = l.board_c10; simLim_.probe_c10 = l.probe_c10; simLim_.state = AOP_TLS_VALID | AOP_TLS_PENDING; simHot_ = 0; }
            else refused = AOP_TLS_REFUSED;
        }
        if ((simLim_.state & AOP_TLS_PENDING) && (state_ == AOP_PS_IDLE || state_ == AOP_PS_TRIPPED)) simLim_.state = AOP_TLS_VALID | AOP_TLS_STORED;
        l = simLim_;
        l.state |= refused | AOP_TLS_OPTIONS;
        emitFrame(AOP_NODE_SENSE, AOP_TEMP_LIMITS, &l, sizeof l, AOP_F_RESPONSE, hdr->seq);
        break;
    }
    case AOP_CROWBAR_CFG: {
        aop_crowbar_cfg_t c{};
        std::memcpy(&c, payload, hdr->len < sizeof c ? hdr->len : sizeof c);
        if (c.flags & 1) simCb_ = c;
        aop_crowbar_cfg_t o = simCb_;
        o.flags = 0;
        emitFrame(AOP_NODE_SENSE, AOP_CROWBAR_CFG, &o, sizeof o, AOP_F_RESPONSE, hdr->seq);
        break;
    }
    case AOP_CALIBRATION: {
        aop_calibration_t c{};
        std::memcpy(&c, payload, hdr->len < sizeof c ? hdr->len : sizeof c);
        if (!simCalInit_) { for (auto &g : simCal_.gain_ppm) g = 1000000; simCalInit_ = true; }
        if (c.flags & 4) { for (auto &g : simCal_.gain_ppm) g = 1000000; std::memset(simCal_.offset, 0, sizeof simCal_.offset); }
        else if (c.flags & 1) { std::memcpy(simCal_.gain_ppm, c.gain_ppm, sizeof c.gain_ppm); std::memcpy(simCal_.offset, c.offset, sizeof c.offset); }
        simCal_.saved = (c.flags & 2) ? 1 : (c.flags & 1) ? 0 : simCal_.saved;
        emitFrame(AOP_NODE_SENSE, AOP_CALIBRATION, &simCal_, sizeof simCal_, AOP_F_RESPONSE, hdr->seq);
        break;
    }
    case AOP_RIPPLE_CMD: {   // sim: 100 Hz mains ripple + switching residue + noise
        aop_ripple_cmd_t c{};
        std::memcpy(&c, payload, hdr->len < sizeof c ? hdr->len : sizeof c);
        const int n = c.samples ? std::min<int>(c.samples, 8192) : 4000;
        const double dt = std::max<uint32_t>(c.period_ns, c.rail == AOP_RAIL_N5 ? 7000 : 600) / 1e9;
        const double amp[AOP_RAIL_COUNT] = {22, 9, 7, 30, 8, 12};
        const int r = c.rail < AOP_RAIL_COUNT ? c.rail : 0;
        QVector<int16_t> d(n);
        int mn = 32767, mx = -32768;
        double sq = 0;
        for (int i = 0; i < n; i++) {
            const double t = i * dt;
            const double v = amp[r] * std::sin(2 * M_PI * 100 * t) + amp[r] * 0.25 * std::sin(2 * M_PI * 66000 * t) + noise(2);
            d[i] = int16_t(std::lround(v));
            mn = std::min<int>(mn, d[i]); mx = std::max<int>(mx, d[i]); sq += v * v;
        }
        aop_ripple_result_t res{};
        res.ts_us = now(); res.rail = uint8_t(r); res.samples = uint16_t(n); res.period_ns = uint32_t(dt * 1e9);
        const int nom[AOP_RAIL_COUNT] = {12000, 5000, 3300, -12000, -5000, 5000};
        res.mean_mv = nom[r]; res.pp_mv = mx - mn; res.rms_ac_mv = int32_t(std::sqrt(sq / n)); res.freq_hz = 100;
        res.corner_hz = r == AOP_RAIL_N5 ? 240 : 900000;
        emitFrame(AOP_NODE_SENSE, AOP_RIPPLE_RESULT, &res, sizeof res, AOP_F_RESPONSE, hdr->seq);
        for (int off = 0; off < n; off += 400) {
            const int cnt = std::min(400, n - off);
            QByteArray b(int(sizeof(aop_ripple_data_t)), 0);
            aop_ripple_data_t h{uint16_t(off), uint16_t(cnt)};
            std::memcpy(b.data(), &h, sizeof h);
            b.append(reinterpret_cast<const char *>(d.constData() + off), cnt * 2);
            emitFrame(AOP_NODE_SENSE, AOP_RIPPLE_DATA, b.constData(), uint16_t(b.size()));
        }
        break;
    }
    case AOP_LOAD_TEST_CMD: {   // sim: 1 A steps with a small droop, all rails at once
        aop_load_test_cmd_t c{};
        std::memcpy(&c, payload, hdr->len < sizeof c ? hdr->len : sizeof c);
        auto reply = [&](const aop_load_test_result_t &r, const QVector<int16_t> &d) {
            QByteArray b(reinterpret_cast<const char *>(&r), int(sizeof r));
            b.append(reinterpret_cast<const char *>(d.constData()), d.size() * 2);
            emitFrame(AOP_NODE_SENSE, AOP_LOAD_TEST_RESULT, b.constData(), uint16_t(b.size()));
        };
        if (!(c.flags & AOP_RC_ARMED) || state_ != AOP_PS_IDLE) {
            aop_load_test_result_t r{};
            r.ts_us = now(); r.rail = 0xFF;
            r.status = c.flags & AOP_RC_ARMED ? AOP_LT_PC_ON : AOP_LT_NOT_ARMED;
            reply(r, {});
            break;
        }
        const double nom[3] = {12050, 5040, 3320}, res[3] = {0.060, 0.030, 0.030}, load[3] = {12, 5, 3.4};
        for (int k = 0; k < 3; k++) {
            if (!(c.rail_mask & (1 << k))) continue;
            aop_load_test_result_t r{};
            QVector<int16_t> d(AOP_LT_SAMPLES);
            const double amps = nom[k] / 1000 / load[k];
            for (int i = 0; i < int(AOP_LT_SAMPLES); i++)
                d[i] = int16_t(nom[k] - (i > int(AOP_LT_BASE) && i <= int(AOP_LT_BASE) + 22 ? amps * res[k] * 1000 : 0));
            r.ts_us = now(); r.rail = uint8_t(k); r.samples = AOP_LT_SAMPLES;
            r.base_mv = d[0]; r.min_mv = *std::min_element(d.begin(), d.end());
            r.load_ma = uint32_t(amps * 1000); r.source_mohm = uint32_t((r.base_mv - r.min_mv) * 1000.0 / r.load_ma + 0.5);
            reply(r, d);
        }
        break;
    }
    case AOP_TEST_CMD: {
        aop_test_cmd_t c{};
        std::memcpy(&c, payload, hdr->len < sizeof c ? hdr->len : sizeof c);
        testCmd(c, hdr->seq);
        break;
    }
    case AOP_FW_BEGIN: case AOP_FW_CHUNK: case AOP_FW_END: {
        aop_fw_status_t st{};
        if (hdr->type == AOP_FW_BEGIN && hdr->len >= sizeof(aop_fw_begin_t)) {
            aop_fw_begin_t b; std::memcpy(&b, payload, sizeof b);
            simUp_ = b;
            simImg_.clear();
            upSize_ = b.target == 1 ? b.size : 0;
            if (b.target == 2 ? b.size != AOP_GFX_BIOS_SIZE : !upSize_) st.status = AOP_FWS_BAD_SIZE;
        } else if (hdr->type == AOP_FW_CHUNK && hdr->len >= 4) {
            std::memcpy(&st.offset, payload, 4);
            if (simUp_.target == 2) {
                if (st.offset != uint32_t(simImg_.size())) st.status = AOP_FWS_BAD_OFFSET;
                else simImg_.append(reinterpret_cast<const char *>(payload) + 4, hdr->len - 4);
            }
        } else if (hdr->type == AOP_FW_END && simUp_.target == 2) {
            if (aop_crc32(reinterpret_cast<const uint8_t *>(simImg_.constData()), size_t(simImg_.size()), 0) != simUp_.crc32) st.status = AOP_FWS_CRC_ERR;
            else {
                auto &p = simVb_.slot[simUp_.reserved[0] % AOP_VBIOS_PLACES];
                p = {};
                p.crc32 = simUp_.crc32;
                vbSplash_[simUp_.reserved[0] % AOP_VBIOS_PLACES] = simImg_.contains("BUSRANGER");
                vbMenu_[simUp_.reserved[0] % AOP_VBIOS_PLACES] = simImg_.contains("BUSRANGER") && simImg_.contains("Press");
                std::snprintf(p.name, sizeof p.name, "Video BIOS %d", simUp_.reserved[0] % int(AOP_VBIOS_PLACES) + 1);
                if (!simUp_.reserved[0]) { simGfx_.size = simUp_.size; simGfx_.crc32 = simUp_.crc32; }
            }
        } else if (hdr->type == AOP_FW_END) {
            slotSize_[slotSeq_ % 2 ? 0 : 1] = upSize_;
            slotSeq_++;
        }
        emitFrame(AOP_NODE_ISA, AOP_FW_STATUS, &st, sizeof st, AOP_F_RESPONSE, hdr->seq);
        break;
    }
    case AOP_GFX_CMD: {
        aop_gfx_cmd_t c{};
        std::memcpy(&c, payload, hdr->len < sizeof c ? hdr->len : sizeof c);
        const bool pcOn = state_ == AOP_PS_RUNNING;
        simGfx_.err = AOP_GXE_OK;
        if (c.op == AOP_GX_ON) { if (simGfx_.size) simGfx_.flags |= AOP_GXF_ON; else simGfx_.err = AOP_GXE_NO_IMAGE; }
        if (c.op == AOP_GX_OFF) simGfx_.flags = 0;
        simGfx_.state = !pcOn ? AOP_GXS_NO_DESIGN : simGfx_.flags & AOP_GXF_ON ? AOP_GXS_RUNNING : AOP_GXS_OFF;
        if (simGfx_.state != AOP_GXS_RUNNING) simVb_.loaded = 0xFF;
        else if (c.op == AOP_GX_ON || simVb_.loaded == 0xFF) simVb_.loaded = simVb_.chosen;
        emitFrame(AOP_NODE_ISA, AOP_GFX_STATUS, &simGfx_, sizeof simGfx_, AOP_F_RESPONSE, hdr->seq);
        break;
    }
    case AOP_NET_CFG: {
        aop_net_status_t s{};
        const auto n32 = [](const uint8_t *a) { return uint32_t(a[0]) << 24 | uint32_t(a[1]) << 16 | uint32_t(a[2]) << 8 | a[3]; };
        if (hdr->len >= sizeof(aop_net_cfg_t)) {
            aop_net_cfg_t c;
            std::memcpy(&c, payload, sizeof c);
            const uint32_t m = n32(c.mask);
            if (c.mode == AOP_NM_FIXED) s.err = !c.ip[0] || c.ip[0] > 223 ? AOP_NE_IP : m < 0xFF000000u || (~m & (~m + 1)) ? AOP_NE_MASK : n32(c.gateway) && ((n32(c.gateway) ^ n32(c.ip)) & m) ? AOP_NE_GATEWAY : AOP_NE_OK;
            if (!s.err) simNet_ = c;
        }
        s.cfg = simNet_;
        const uint8_t mac[6] = {0x02, 0x15, 0x15, 0x15, 0x15, 0x15};
        std::memcpy(s.mac, mac, 6);
        s.lease_s = 0xFFFFFFFFu; s.wifi_state = 0xFF;
        if (state_ == AOP_PS_RUNNING) {
            s.speed = 3;
            if (simNet_.mode == AOP_NM_FIXED) { s.state = AOP_NS_FIXED; std::memcpy(s.ip, simNet_.ip, 16); }
            else { s.state = AOP_NS_DHCP; simIp(s.ip, 77); simIp(s.gateway, 1); simIp(s.dns, 1); simIp(s.server, 1); const uint8_t k[4] = {255, 255, 255, 0}; std::memcpy(s.mask, k, 4); s.lease_s = 86400 - uint32_t(now() / 1000000 % 43200); }
        }
        emitFrame(AOP_NODE_ISA, AOP_NET_STATUS, &s, sizeof s, AOP_F_RESPONSE, hdr->seq);
        break;
    }
    case AOP_STREAM_CFG: {   // the network and the second USB port, as if both were plugged in
        aop_stream_status_t s{};
        if (hdr->len >= sizeof(aop_stream_cfg_t)) {
            aop_stream_cfg_t c;
            std::memcpy(&c, payload, sizeof c);
            if (c.flags & AOP_STF_IP) { std::memcpy(simIp_, c.ip, 4); simPort_ = c.port; }
        }
        s.gateware = state_ == AOP_PS_RUNNING ? 6 : 0;
        s.usb = 3; s.net = 0x0F;
        const uint8_t mac[6] = {0x02, 0x15, 0x15, 0x15, 0x15, 0x15};
        std::memcpy(s.mac, mac, 6); std::memcpy(s.ip, simIp_, 4);
        s.port = simPort_;
        emitFrame(AOP_NODE_ISA, AOP_STREAM_STATUS, &s, sizeof s, AOP_F_RESPONSE, hdr->seq);
        break;
    }
    case AOP_SLOT_CFG: case AOP_DISK_MOUNT: {   // floppy drives: the simulated PC reads the boot sector and the folder when it starts DOS
        if (hdr->type == AOP_DISK_MOUNT && hdr->len >= sizeof(aop_disk_mount_t)) {
            aop_disk_mount_t m;
            std::memcpy(&m, payload, sizeof m);
            if (m.unit < 2) simDisk_[m.unit] = m;
        } else if (hdr->len >= sizeof(aop_slot_cfg_t)) std::memcpy(&simSlot_.cfg, payload, sizeof simSlot_.cfg);
        const bool pcOn = state_ == AOP_PS_RUNNING;
        simSlot_.err = hdr->len && !pcOn ? AOP_SE_NO_DESIGN : AOP_SE_OK;
        if (!hdr->len && !pcOn) simSlot_.err = AOP_SE_NO_DESIGN;
        simSlot_.running = pcOn && simSlot_.cfg.devices;
        simSlot_.com_lines = pcOn && (simSlot_.cfg.options & AOP_SO_MOUSE) && postIdx_ >= postSeq_.size() ? 3 : 0;   // its DOS loads a mouse driver
        emitFrame(AOP_NODE_ISA, AOP_SLOT_STATUS, &simSlot_, sizeof simSlot_, AOP_F_RESPONSE, hdr->seq);
        break;
    }
    case AOP_VBIOS_CMD: {
        aop_vbios_cmd_t c{};
        simVb_.err = 0;
        if (hdr->len >= sizeof c) {
            std::memcpy(&c, payload, sizeof c);
            auto &p = simVb_.slot[c.slot % AOP_VBIOS_PLACES];
            if (c.op != AOP_VB_LIST && (c.slot >= AOP_VBIOS_PLACES || !p.name[0])) simVb_.err = 1;
            else if (c.op == AOP_VB_NAME) std::memcpy(p.name, c.name, sizeof p.name);
            else if (c.op == AOP_VB_CHOOSE) simVb_.chosen = c.slot;
            else if (c.op == AOP_VB_DELETE) { if (!c.slot || c.slot == simVb_.chosen || c.slot == simVb_.loaded) simVb_.err = 2; else p = {}; }
        }
        emitFrame(AOP_NODE_ISA, AOP_VBIOS_LIST, &simVb_, sizeof simVb_, AOP_F_RESPONSE, hdr->seq);
        break;
    }
    case AOP_MENU_CFG: {
        aop_menu_cfg_t c{};
        aop_menu_status_t s{};
        if (hdr->len >= sizeof c) {
            std::memcpy(&c, payload, sizeof c);
            if (c.boot > 2 || c.place > 2 || c.screens > 3) s.err = 1; else simMenu_ = c;
        }
        s.flags = simSlot_.cfg.devices & AOP_SD_CARDBIOS ? 1 : 0;
        s.cfg = simMenu_;
        emitFrame(AOP_NODE_ISA, AOP_MENU_STATUS, &s, sizeof s, AOP_F_RESPONSE, hdr->seq);
        break;
    }
    case AOP_MENU_KEY: if (hdr->len) { menuKeys.append(char(payload[0])); cb_.key(payload[0], now()); } break;
    case AOP_MOUSE: {
        aop_mouse_t m;
        if (hdr->len < sizeof m || !(simSlot_.cfg.options & AOP_SO_MOUSE)) break;
        std::memcpy(&m, payload, sizeof m);
        mouseX += m.dx; mouseY += m.dy; mouseB |= m.buttons;
        break;
    }
    case AOP_SLOT_SAVE:
        if (hdr->len) saved = payload[0];
        emitFrame(AOP_NODE_ISA, AOP_SLOT_STATUS, &simSlot_, sizeof simSlot_, AOP_F_RESPONSE, hdr->seq);
        break;
    case AOP_SLOT_COM: {   // the simulated PC sends back what it gets
        const bool run = state_ == AOP_PS_RUNNING && (simSlot_.cfg.devices & AOP_SD_COM);
        const aop_slot_com_t c{uint16_t(run ? 200 : 0)};
        QByteArray p(reinterpret_cast<const char *>(&c), sizeof c);
        if (run && hdr->len > sizeof c) p += QByteArray(reinterpret_cast<const char *>(payload) + sizeof c, int(hdr->len - sizeof c)).replace("\r", "\r\n");
        emitFrame(AOP_NODE_ISA, AOP_SLOT_COM, p.constData(), uint16_t(p.size()), AOP_F_RESPONSE, hdr->seq);
        break;
    }
    case AOP_HDD_MOUNT: {
        simHdd_.err = AOP_HE_OK;
        if (hdr->len >= sizeof(aop_hdd_mount_t)) {
            aop_hdd_mount_t m;
            std::memcpy(&m, payload, sizeof m);
            if ((m.flags & AOP_HF_PRESENT) && (!m.cyls || m.cyls > 1024 || !m.heads || !m.spt || m.sectors < uint32_t(m.cyls) * m.heads * m.spt)) simHdd_.err = AOP_HE_BAD;
            else if (simHdd_.in_use && m.id != simHdd_.disk.id) simHdd_.err = AOP_HE_IN_USE;
            else simHdd_.disk = m;
        }
        simHdd_.running = state_ == AOP_PS_RUNNING && (simSlot_.cfg.devices & AOP_SD_HDD);
        emitFrame(AOP_NODE_ISA, AOP_HDD_STATUS, &simHdd_, sizeof simHdd_, AOP_F_RESPONSE, hdr->seq);
        break;
    }
    case AOP_HDD_DATA: case AOP_HDD_DONE: {
        aop_hdd_data_t d;
        if (hdr->len < sizeof d) break;
        std::memcpy(&d, payload, sizeof d);
        if (d.status) simHdd_.errors++; else hdr->type == AOP_HDD_DONE ? simHdd_.writes++ : simHdd_.reads++;
        simHdd_.last_lba = d.lba;
        if (hdr->type == AOP_HDD_DATA && d.lba == 63 && !d.status && hdr->len >= sizeof d + 512) simSec_ = QByteArray(reinterpret_cast<const char *>(payload) + sizeof d, 512);
        break;
    }
    case AOP_DISK_DATA: {
        aop_disk_data_t d;
        if (hdr->len < sizeof d) break;
        std::memcpy(&d, payload, sizeof d);
        if (d.status) simSlot_.errors++; else simSlot_.reads++;
        break;
    }
    case AOP_ISA_PWR_BTN: {
        aop_isa_pwr_btn_t c{};
        std::memcpy(&c, payload, hdr->len < sizeof c ? hdr->len : sizeof c);
        aop_isa_pwr_status_t s{0, uint8_t(c.flags & AOP_PBF_LEAD_MOVED ? AOP_PBE_OK : AOP_PBE_NO_OUTPUT), c.ms};
        s.pressed = !s.err && c.ms;
        emitFrame(AOP_NODE_ISA, AOP_ISA_PWR_STATUS, &s, sizeof s, AOP_F_RESPONSE, hdr->seq);
        break;
    }
    case AOP_TRIG_CFG: {
        aop_trig_status_t s{};
        std::memcpy(&s.cfg, payload, hdr->len < sizeof s.cfg ? hdr->len : sizeof s.cfg);
        s.supported = 1;
        s.levels = AOP_TRL_CLOCK | AOP_TRL_PROBE | AOP_TRL_PULSING;
        SimBus::outUs = s.cfg.len_us ? s.cfg.len_us : 1;
        SimBus::outLow = s.cfg.sources & AOP_TRS_INVERT;
        SimBus::outCode = !(s.cfg.flags & AOP_TRF_OUTPUT) ? -1 : s.cfg.sources & AOP_TRS_POST_ANY ? 256 : s.cfg.sources & AOP_TRS_POST_VALUE ? s.cfg.post_value : -1;
        if (SimBus::outLow) s.levels |= AOP_TRL_TRIG_OUT;
        s.clk_hz = 14318180;
        emitFrame(AOP_NODE_ISA, AOP_TRIG_STATUS, &s, sizeof s, AOP_F_RESPONSE, hdr->seq);
        break;
    }
    case AOP_ISA_RESET_REQ:
        if (state_ == AOP_PS_RUNNING) restartPc();
        break;
    default:
        break;
    }
}

void Simulator::powerOn(bool safe)
{
    if (state_ != AOP_PS_IDLE && state_ != AOP_PS_TRIPPED)
        return;
    safeMode_ = safe;
    tOn_ = tStateChange_ = now();
    state_ = AOP_PS_CARD_FEED;
    std::memset(&timing_, 0xFF, sizeof timing_);
    timing_.ts_us = tOn_;
    timing_.monotonic_mask = 0x3F;
    timing_.first_post = 0;
    const double base[AOP_RAIL_COUNT] = {9000, 6000, 7000, 12000, 15000, 0};
    for (int r = 0; r < AOP_RAIL_COUNT; r++) {
        level_[r] = 0;
        rise_us_[r] = base[r] * (safe ? 4.0 : 1.0) * (1.0 + noise(0.15));
    }
    flags_ &= ~(AOP_PSF_PSU_PG | AOP_PSF_PG_RELEASED);
    postIdx_ = 0;
    cb_.stop();
    hangBeeped_ = false;
    sendState();
}

void Simulator::logText(uint8_t src, const QString &t)
{
    QByteArray b = t.toUtf8();
    b.prepend(char(1));
    emitFrame(src, AOP_LOG_TEXT, b.constData(), uint16_t(b.size()));
}

// Mirrors the safety rules the sense firmware must enforce (REQUESTS.md R2).
void Simulator::railCmd(const aop_rail_cmd_t &c, uint8_t seq)
{
    const uint8_t mask = c.on_mask & 0x0F;   // +12, +5, +3.3, -12 switchable
    const bool has5 = mask & (1 << AOP_RAIL_P5);
    const bool nonStandard = mask && mask != 0x0F && (!has5 || (mask & (1 << AOP_RAIL_P33) && !has5));
    uint8_t ack[2] = {0, 0};
    if (state_ != AOP_PS_IDLE && state_ != AOP_PS_MANUAL && state_ != AOP_PS_TRIPPED) {
        logText(AOP_NODE_SENSE, "RAIL_CMD refused: automatic power sequence running - turn power OFF first");
        ack[0] = 2;
    } else if (nonStandard && !(c.flags & AOP_RC_ARMED)) {
        logText(AOP_NODE_SENSE, "RAIL_CMD refused: non-standard rail combination needs ARM");
        ack[0] = 1;
    } else {
        if (state_ != AOP_PS_MANUAL) { state_ = AOP_PS_MANUAL; tOn_ = now(); }
        manualMask_ = mask;
        manualPg_ = (c.flags & AOP_RC_RELEASE_PG) && (mask == 0x0F || (c.flags & AOP_RC_ARMED));
        partialDeadline_ = nonStandard ? now() + uint64_t(c.partial_timeout_s ? c.partial_timeout_s : 10) * 1000000u : 0;
        flags_ &= ~(AOP_PSF_FET_P12 | AOP_PSF_FET_P5 | AOP_PSF_FET_P33 | AOP_PSF_FET_N12 | AOP_PSF_PG_RELEASED);
        if (mask & 1) flags_ |= AOP_PSF_FET_P12;
        if (mask & 2) flags_ |= AOP_PSF_FET_P5;
        if (mask & 4) flags_ |= AOP_PSF_FET_P33;
        if (mask & 8) flags_ |= AOP_PSF_FET_N12;
        if (manualPg_) flags_ |= AOP_PSF_PG_RELEASED;
        if (!mask) state_ = AOP_PS_IDLE;
        sendState();
    }
    emitFrame(AOP_NODE_SENSE, AOP_ACK, ack, 2, uint8_t(AOP_F_RESPONSE | (ack[0] ? AOP_F_ERROR : 0)), seq);
}

void Simulator::powerOff()
{
    cb_.stop();
    simVb_.loaded = 0xFF;
    state_ = AOP_PS_IDLE;
    manualMask_ = 0;
    manualPg_ = false;
    partialDeadline_ = 0;
    flags_ &= ~(AOP_PSF_PSU_PG | AOP_PSF_PG_RELEASED | AOP_PSF_FET_P12 | AOP_PSF_FET_P5 | AOP_PSF_FET_P33 |
                AOP_PSF_FET_N12);
    sendState();
}

void Simulator::trip(int rail, int cause, int value)
{
    aop_trip_event_t t{now(), uint8_t(rail < 0 ? 0xFF : rail), uint8_t(cause), value, 0};
    powerOff();
    state_ = AOP_PS_TRIPPED;
    emitFrame(AOP_NODE_SENSE, AOP_TRIP_EVENT, &t, sizeof t);
    sendState();
}

void Simulator::injectOvercurrent(int rail)
{
    if (state_ == AOP_PS_IDLE || state_ == AOP_PS_TRIPPED)
        return;
    if (state_ == AOP_PS_MANUAL && !(manualMask_ & (1 << rail)))
        return;
    trip(rail, 2, kLoad[rail] * 4);
}

void Simulator::sendState()
{
    aop_power_state_t s{now(), uint8_t(state_), 0, flags_};
    emitFrame(AOP_NODE_SENSE, AOP_POWER_STATE, &s, sizeof s);
}

// Simulated Rev 2.17 test firmware: plausible bench values (card on USB-B, out of a PC).
void Simulator::testCmd(const aop_test_cmd_t &c, uint8_t seq)
{
    aop_test_result_t r{};
    r.test = c.test;
    r.pass = 1;
    auto jit = [](int v, int spread) { return v + int(QRandomGenerator::global()->bounded(2 * spread + 1)) - spread; };
    switch (c.test) {
    case AOP_T_ADC: {
        const int v[8] = {0, 0, jit(-20, 10), jit(-30, 10), jit(4930, 15), jit(3301, 6), 0, jit(5020, 15)};
        std::memcpy(r.v, v, sizeof v);
        break;
    }
    case AOP_T_UART0_LOOP: case AOP_T_UART1_LOOP: r.v[0] = c.arg16 ? c.arg16 : 1000; break;
    case AOP_T_SYNC_LOOP: r.v[0] = c.arg16 ? c.arg16 : 3; r.v[1] = jit(1000000, 3); break;
    case AOP_T_FPGA_CONFIG:
        if (!slotSize_[0] && !slotSize_[1]) { r.v[0] = 1; r.pass = 0; break; }
        fpgaDone_ = true; r.v[1] = jit(48, 3); r.v[2] = int(slotSize_[0] ? slotSize_[0] : slotSize_[1]); break;
    case AOP_T_FPGA_SLOT:
        r.v[0] = slotSeq_ == 0 ? -1 : (slotSeq_ % 2 ? 1 : 0);   // even = A active, odd = B
        r.v[1] = int(slotSize_[0]); r.v[2] = int(slotSize_[1]);
        r.v[3] = slotSize_[0] ? 1 : 0; r.v[4] = slotSize_[1] ? 2 : 0;
        r.pass = r.v[0] >= 0;
        break;
    case AOP_T_LINK_WALK: r.v[0] = r.v[1] = 0x3FF; r.pass = fpgaDone_; break;
    case AOP_T_LINK_ECHO: r.v[0] = 0xF; r.pass = fpgaDone_; break;
    case AOP_T_LINK_PRBS: {
        const int secs = c.arg16 ? c.arg16 : 5;
        r.v[0] = 2400 * 1024 * secs; r.v[2] = 2400; r.pass = fpgaDone_;
        break;
    }
    case AOP_T_SNAPSHOT_STREAM: snapStream_ = c.arg8 != 0; break;
    default: break;
    }
    emitFrame(AOP_NODE_ISA, AOP_TEST_RESULT, &r, sizeof r, AOP_F_RESPONSE, seq);
}

void Simulator::snapshotTick(uint64_t t)
{
    if (!snapStream_ || t < nextSnap_) return;
    nextSnap_ = t + 50000;
    aop_slot_snapshot_t s{};
    s.ts_us = t;
    s.fpga_done = fpgaDone_;
    s.frame_ok = fpgaDone_;
    // a "finger" walks over the lines: each line pulses high for ~0.3 s, one after another
    const int line = int((t / 600000) % 90), on = (t / 300000) % 2;
    if (on && line < 80) s.fpga_bits[line / 32] |= 1u << (line % 32);
    if (on && line >= 80) s.rp_bits = uint16_t(1u << (line - 80));
    s.fpga_bits[1] |= 1u << (34 - 32);   // RESET idles high in this sim
    s.window_clocks = 1u << 20;
    s.osc_count = uint32_t(14318180.0 * s.window_clocks / 10e6);
    s.clk_count = uint32_t(8e6 * s.window_clocks / 10e6);
    emitFrame(AOP_NODE_ISA, AOP_SLOT_SNAPSHOT, &s, sizeof s);
}

void Simulator::sendScreenRegs()
{
    aop_screen_regs_t r{};
    const uint8_t v[25] = {0x5F, 0x4F, 0x50, 0x82, 0x55, 0x81, 0xBF, 0x1F, 0, 0x4F, 13, 14, 0, 0, 6, 0xE4, 0x9C, 0x8E, 0x8F, 0x28, 0x1F, 0x96, 0xB9, 0xA3, 0xFF};
    std::memcpy(r.crtc, v, sizeof v);   // VGA mode 3, cursor after the last prompt
    if (!scrCursor_) r.crtc[0x0A] |= 0x20;
    r.gc6 = 0x0E; r.known = 0x3FFFFFF; r.flags = AOP_SCS_ON;
    emitFrame(AOP_NODE_ISA, AOP_SCREEN_REGS, &r, sizeof r);
}

// ---------------------------------------------------------------- the card's own BIOS
void Simulator::newCard(bool on)
{
    simVb_ = {0, 0, 0xFF, AOP_VBIOS_PLACES, {}};
    simMenu_ = {};
    simGfx_ = {};
    simSlot_.cfg.devices = 0;
    std::fill(std::begin(vbSplash_), std::end(vbSplash_), false);
    std::fill(std::begin(vbMenu_), std::end(vbMenu_), false);
    if (!on) return;
    simVb_.slot[0].crc32 = 0x02F1278F; std::strcpy(simVb_.slot[0].name, "BUSRANGER start-up");    // busranger_video_bios_v4_menu, et4000_video_bios_8086
    simVb_.slot[1].crc32 = 0xE81AA311; std::strcpy(simVb_.slot[1].name, "Plain ET4000");
    vbSplash_[0] = vbMenu_[0] = true;
    simGfx_.size = AOP_GFX_BIOS_SIZE; simGfx_.crc32 = simVb_.slot[0].crc32; simGfx_.flags = AOP_GXF_ON;
    simSlot_.cfg.devices = AOP_SD_CARDBIOS; simSlot_.cfg.fdc_irq = 6;
}

int Simulator::slotAt(int nth) const { for (int i = 0; i < int(AOP_VBIOS_PLACES); i++) if (simVb_.slot[i].name[0] && !nth--) return i; return 0; }

CardBiosSim::Set Simulator::menuSet() const
{
    const aop_slot_cfg_t &c = simSlot_.cfg;
    CardBiosSim::Set s;
    for (int i = 0; i < simVb_.chosen; i++) s.video += simVb_.slot[i].name[0] != 0;
    s.boot = simMenu_.boot;
    s.hdd = !(c.devices & AOP_SD_HDD) ? 0 : simMenu_.place == 2 || (!simMenu_.place && (simHdd_.disk.flags & AOP_HF_BEHIND)) ? 2 : 1;
    if (c.devices & AOP_SD_COM) { const bool m = c.options & AOP_SO_MOUSE; s.serial = c.com_port ? (m ? 4 : 3) : m ? 1 : 2; }
    s.floppy = (c.devices & AOP_SD_FLOPPY) != 0;
    s.screens = simMenu_.screens;
    return s;
}

void Simulator::menuSave(const CardBiosSim::Set &s)    // as cbios15.c does: a line not touched keeps what the host set
{
    const CardBiosSim::Set was = menuSet();
    aop_slot_cfg_t &c = simSlot_.cfg;
    const auto dev = [&c](uint8_t b, bool on) { c.devices = uint8_t(on ? c.devices | b : c.devices & ~b); };
    if (s.hdd != was.hdd) { dev(AOP_SD_HDD, s.hdd); simMenu_.place = uint8_t(s.hdd); }
    if (s.serial != was.serial) {
        const bool m = s.serial == 1 || s.serial == 4;
        dev(AOP_SD_COM, s.serial);
        c.options = uint8_t(m ? c.options | AOP_SO_MOUSE : c.options & ~AOP_SO_MOUSE);
        if (s.serial) { c.com_port = s.serial >= 3; c.com_irq = s.serial >= 3 ? 3 : 4; }
    }
    if (s.floppy != was.floppy) dev(AOP_SD_FLOPPY, s.floppy);
    simMenu_.boot = uint8_t(s.boot); simMenu_.screens = uint8_t(s.screens);
    if (s.video != was.video) simVb_.chosen = uint8_t(slotAt(s.video));
    saved = 1;
    logText(AOP_NODE_ISA, "Card BIOS menu: settings saved, the PC restarts");
    emitFrame(AOP_NODE_ISA, AOP_SLOT_STATUS, &simSlot_, sizeof simSlot_);
    emitFrame(AOP_NODE_ISA, AOP_VBIOS_LIST, &simVb_, sizeof simVb_);
}

void Simulator::cardBiosAt(uint8_t post, uint64_t t)
{
    if (post != 0x28 && post != 0x55) return;
    const bool menu = simSlot_.cfg.devices & AOP_SD_CARDBIOS, gfx = simGfx_.flags & AOP_GXF_ON;
    if (post == 0x28) {
        if (gfx) simVb_.loaded = simVb_.chosen;
        const int v = simVb_.chosen % int(AOP_VBIOS_PLACES);
        cb_.names.clear();
        for (const auto &x : simVb_.slot) if (x.name[0]) cb_.names << QString::fromLatin1(x.name, int(qstrnlen(x.name, sizeof x.name)));
        cb_.foot = QString("Card firmware 0.1.32, FPGA design 8, network address %1").arg(simNet_.mode == AOP_NM_FIXED ? QString("%1.%2.%3.%4").arg(simNet_.ip[0]).arg(simNet_.ip[1]).arg(simNet_.ip[2]).arg(simNet_.ip[3]) : QString("192.168.1.77"));
        cb_.ether = cb_.foot.section(' ', -1) + (simNet_.mode == AOP_NM_FIXED ? " (fixed)" : " (DHCP)");
        cb_.bluetooth = simBt_.state == AOP_BS_CONNECTED ? QString::fromUtf8(simBt_.name) : QString();
        cb_.network = true;
        cb_.diskMb = simHdd_.disk.flags & AOP_HF_PRESENT ? int(simHdd_.disk.sectors / 2048) : 0;
        const int scr = menu ? simMenu_.screens : 1;
        cb_.start(t, menuSet(), gfx && menu && vbMenu_[v] && (scr == 0 || scr == 2), gfx && vbSplash_[v] && scr < 2);
    } else if (menu) cb_.late(t, menuSet());
}

void Simulator::restartPc()
{
    cb_.stop();
    postIdx_ = 0;
    nextPost_ = now() + 300000;
    uint8_t rs[9] = {};
    const uint64_t t = now();
    std::memcpy(rs, &t, 8);
    rs[8] = 1;
    emitFrame(AOP_NODE_ISA, AOP_RESET_EDGE, rs, sizeof rs);
}

// The simulated PC's screen follows its POST codes: BIOS page, memory count, then DOS. A hang stops it, power off blanks it.
void Simulator::screenTick(uint64_t t)
{
    static const char *const page[25] = {   // code page 437
        "\x01 SIMULATED PC  BIOS v1.00", "", "  \xC9\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xCB\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xBB",
        "  \xBA Memory   \xBA 65536K \xBA", "  \xCC\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xCE\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xB9",
        "  \xBA Drive A: \xBA 1.44M  \xBA", "  \xC8\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xCA\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xCD\xBC",
        "", "  \xDB\xDB\xDB\xDB\xB2\xB2\xB1\xB1\xB0\xB0 \xDC\xDF\xDC\xDF \xF6 \xF1 \xE3", "", "Starting MS-DOS...", "", "A:\\>dir", "",
        " Volume in drive A is SIMULATED", " Directory of A:\\", "", "COMMAND  COM        54,645 05-31-94   6:22a",
        "DEMO     TXT           512 12-27-26  12:00p", "        2 file(s)         55,157 bytes", "                       1,402,368 bytes free", "",
        "A:\\>", "", ""};
    if (t < nextScr_) return;
    nextScr_ = t + 50000;
    const bool on = state_ == AOP_PS_RUNNING && postIdx_ > 0;
    if (on) scrUsed_ = true;
    if (!on || postIdx_ < postSeq_.size()) scrDos_ = 0;
    else if (!scrDos_) scrDos_ = t;
    const int pct = on ? int(postIdx_ * 100 / postSeq_.size()) : 0;
    const auto dos = [&](int ms) { return scrDos_ && t - scrDos_ >= uint64_t(ms) * 1000; };
    for (int row = 0; row < 25 && scrUsed_; row++) {   // before the first power-on nothing has been written
        std::string l = page[row];
        bool show;
        if (row < 2) show = on && pct >= 5;
        else if (row < 7) show = pct >= 10;
        else if (row < 10) show = pct >= 70;
        else if (row < 12) show = dos(700);
        else if (row == 12) {
            show = dos(1700);
            for (int k = 0; k < 3; k++) if (!dos(2100 + 200 * k)) { l.resize(size_t(4 + k)); break; }   // "dir" is typed
        } else show = dos(2900 + 80 * (row - 13));
        if (show && row == 3 && pct < 60) {
            char m[16];
            std::snprintf(m, sizeof m, "%5dK", std::max(0, pct - 15) * 65536 / 45 / 64 * 64);
            l.replace(15, 6, m);
        }
        if (show && row == 5 && pct < 65) l.replace(15, 6, "      ");
        if (row == 9 && cb_.stage() == CardBiosSim::Late) { l = "Press X for the BUSRANGER menu"; show = true; }
        if (!show) l.clear();
        const uint8_t at = !show ? 0x07 : row == 0 ? 0x1F : row < 7 ? 0x0B : row < 9 ? 0x0E : 0x07;
        for (int c = 0; c < 80; c++) {
            aop_scr_put(&simScr_, uint32_t(row * 80 + c) * 2, uint8_t(c < int(l.size()) ? l[size_t(c)] : ' '));
            aop_scr_put(&simScr_, uint32_t(row * 80 + c) * 2 + 1, at);
        }
    }
    const bool cur = dos(2900 + 80 * 9);
    if (cur != scrCursor_) { scrCursor_ = cur; if (scrSend_) sendScreenRegs(); }
    uint8_t b[AOP_MAX_PAYLOAD];
    size_t n;
    while (scrSend_ && (n = aop_scr_take(&simScr_, 0, b, sizeof b)) != 0) emitFrame(AOP_NODE_ISA, AOP_SCREEN_DATA, b, uint16_t(n));
}

// The simulated PC uses drive A like DOS would: start-up sectors, then a look at files now and then. It never writes.
void Simulator::diskTick(uint64_t t)
{
    if (state_ != AOP_PS_RUNNING || !(simSlot_.cfg.devices & AOP_SD_FLOPPY) || postIdx_ < postSeq_.size()) { simLba_ = 0; return; }
    if (t < nextDisk_) return;
    const aop_disk_mount_t &m = simDisk_[0];
    if (!(m.flags & AOP_DF_PRESENT)) { simSlot_.motors = 0; nextDisk_ = t + 300000; return; }
    const int all = m.cyls * m.heads * m.spt;
    int lba = simLba_ < 60 ? simLba_ : 33 + int(QRandomGenerator::global()->bounded(uint32_t(all - 33)));
    simLba_++;
    simSlot_.motors = 1;
    simSlot_.cyl[0] = uint8_t(lba / (m.heads * m.spt));
    const aop_disk_read_t r{0, uint8_t(std::min({3, all - lba, m.spt - lba % m.spt})), uint16_t(lba)};
    emitFrame(AOP_NODE_ISA, AOP_DISK_READ, &r, sizeof r);
    nextDisk_ = t + (simLba_ < 60 ? 60000 : simLba_ % 12 ? 90000 : 4000000);
}

// The simulated PC starts from the hard disk: partition table, boot sector, folder, some files; then a read now and then. It writes the boot sector
// back once, unchanged, so that writing is tried too.
void Simulator::hddTick(uint64_t t)
{
    if (state_ != AOP_PS_RUNNING || !(simSlot_.cfg.devices & AOP_SD_HDD) || postIdx_ < postSeq_.size()) { simHddLba_ = 0; simHdd_.in_use = 0; simSec_.clear(); return; }
    const aop_hdd_mount_t &m = simHdd_.disk;
    if (t < nextHdd_ || !(m.flags & AOP_HF_PRESENT)) return;
    simHdd_.in_use = 1;
    const uint32_t all = uint32_t(m.cyls) * m.heads * m.spt;
    if (simHddLba_ == 30 && simSec_.size() == 512 && !(m.flags & AOP_HF_READONLY)) {
        aop_hdd_data_t d{};
        d.lba = 63;
        const QByteArray p = QByteArray(reinterpret_cast<const char *>(&d), sizeof d) + simSec_;
        emitFrame(AOP_NODE_ISA, AOP_HDD_WRITE, p.constData(), uint16_t(p.size()));
    } else {
        aop_hdd_read_t r{};
        r.lba = simHddLba_ == 0 ? 0 : simHddLba_ < 30 ? 63 + (simHddLba_ - 1) * 8 : 63 + QRandomGenerator::global()->bounded(all - 63 - 8);
        r.count = simHddLba_ == 0 ? 1 : 8;
        emitFrame(AOP_NODE_ISA, AOP_HDD_READ, &r, sizeof r);
    }
    simHddLba_++;
    nextHdd_ = t + (simHddLba_ < 40 ? 50000 : simHddLba_ % 10 ? 70000 : 3000000);
}

void Simulator::tick()
{
    const uint64_t t = now();
    snapshotTick(t);
    screenTick(t);
    diskTick(t);
    hddTick(t);
    const uint64_t inState = t - tStateChange_;
    auto enter = [&](int st) { state_ = st; tStateChange_ = t; sendState(); };

    switch (state_) {
    case AOP_PS_CARD_FEED:
        if (inState > 50000) {
            flags_ |= AOP_PSF_FET_P12 | AOP_PSF_FET_P5 | AOP_PSF_FET_P33 | AOP_PSF_FET_N12;
            enter(AOP_PS_RAMP);
        }
        break;
    case AOP_PS_RAMP: {
        bool all = true;
        for (int r = 0; r < AOP_RAIL_COUNT - 1; r++) {
            double before = level_[r];
            level_[r] = std::min(1.0, double(inState) / rise_us_[r]);
            int32_t rel = int32_t(t - tOn_);
            if (before < 0.1 && level_[r] >= 0.1) timing_.t10[r] = rel;
            if (before < 0.9 && level_[r] >= 0.9) timing_.t90[r] = rel;
            all = all && level_[r] >= 1.0;
        }
        if (all) enter(AOP_PS_PG_HOLD);
        break;
    }
    case AOP_PS_PG_HOLD:
        if (!(flags_ & AOP_PSF_PSU_PG) && inState > 240000) {
            flags_ |= AOP_PSF_PSU_PG;
            timing_.psu_pg = int32_t(t - tOn_);
            sendState();
        }
        if ((flags_ & AOP_PSF_PSU_PG) && t - tOn_ > uint64_t(timing_.psu_pg) + 100000) {
            flags_ |= AOP_PSF_PG_RELEASED;
            timing_.pg_release = int32_t(t - tOn_);
            enter(AOP_PS_RUNNING);
            emitFrame(AOP_NODE_SENSE, AOP_POWERUP_TIMING, &timing_, sizeof timing_);
            uint8_t rs[9] = {};
            std::memcpy(rs, &t, 8);
            emitFrame(AOP_NODE_ISA, AOP_RESET_EDGE, rs, sizeof rs);   // reset released
            nextPost_ = t + 2000;
        }
        break;
    case AOP_PS_RUNNING:
        switch (cb_.tick(t)) {
        case CardBiosSim::Saved: menuSave(cb_.set()); restartPc(); break;
        case CardBiosSim::Shown: nextPost_ = t + 200000; break;             // the PC waits
        default: break;
        }
        if (!cb_.active() && postIdx_ < postSeq_.size() && t >= nextPost_) {
            const uint8_t code = postSeq_[postIdx_];
            const bool hung = hangCode_ >= 0 && postIdx_ > 0 && postSeq_[postIdx_ - 1] == hangCode_;
            if (hung && !hangBeeped_) {        // simulated memory-error style pattern: 1 long, 3 short
                hangBeeped_ = true;
                scheduleBeeps(t + 400000, {600, 150, 150, 150});
            }
            if (!hung) {
                aop_post_code_t pc{t, 0x80, code, 0};
                postWrites_.push_back({qint64(t) * 1000, code});
                while (!postWrites_.isEmpty() && postWrites_.front().first < qint64(t) * 1000 - 5000000000LL)
                    postWrites_.pop_front();
                emitFrame(AOP_NODE_ISA, AOP_POST_CODE, &pc, sizeof pc);
                postIdx_++;
                cardBiosAt(code, t);
                nextPost_ = t + 20000 + QRandomGenerator::global()->bounded(350000);
                if (postIdx_ == postSeq_.size()) scheduleBeeps(t + 150000, {120});   // POST done: one short beep
                // serial snoop (R57): a little console output during and after POST
                if (postIdx_ == 3) serialOut(t, AOP_SER_COM1, "\r\nATX OVP SIM BIOS v1.0  (c) 2026\r\n");
                if (postIdx_ == postSeq_.size() / 2) serialOut(t, AOP_SER_COM1, "Memory test: 640K OK\r\n");
                if (postIdx_ == postSeq_.size()) {
                    serialOut(t, AOP_SER_COM1, "Starting MS-DOS...\r\n\r\nC:\\>TESTBUS /COM1\r\nBus test 1/3 PASS\r\n");
                    serialOut(t, AOP_SER_E9, "debugcon: int13 ok\n");
                }
            }
        }
        break;
    case AOP_PS_MANUAL: {
        const double dt = double(t - lastTick_);
        for (int r = 0; r < AOP_RAIL_COUNT - 1; r++) {
            const int bit = (r == AOP_RAIL_N5) ? AOP_RAIL_N12 : r;      // -5 V follows -12 V
            if (manualMask_ & (1 << bit)) level_[r] = std::min(1.0, level_[r] + dt / 8000.0);
            else level_[r] *= 0.97;
        }
        if (partialDeadline_ && t >= partialDeadline_) {
            logText(AOP_NODE_SENSE, "Partial-rail time limit reached - all rails off");
            trip(-1, 9, 0);
        }
        break;
    }
    case AOP_PS_OFF_WAIT:
        if (inState > 2000000) {
            state_ = AOP_PS_IDLE;
            powerOn(false);
        }
        break;
    default:
        break;
    }

    if (state_ == AOP_PS_IDLE || state_ == AOP_PS_TRIPPED || state_ == AOP_PS_OFF_WAIT)
        for (int r = 0; r < AOP_RAIL_COUNT - 1; r++)
            level_[r] *= 0.97;   // decay through the motherboard's load

    lastTick_ = t;
    if (capturing_) captureTick(t);
    if (simFl_.on) {
        floppyMove();
        const bool tap = simFl_.mode == AOP_FM_TAP;
        if (tap && t >= flPc_) {                                    // the PC reads tracks 0 to 14, both sides, then rests until the next 4 seconds
            const uint64_t p = t / 4000000 * 4000000 + 4000000;
            flPc_ = p;
            if (state_ == AOP_PS_RUNNING) {
                flRec_.at(p, AOP_FL_SELECT_A | AOP_FL_MOTOR_A | AOP_FL_DIR | AOP_FL_TRACK0, 0);
                for (uint64_t k = 0; k < 15; k++) {
                    if (k) { flRec_.at(p + k * 100000, AOP_FL_STEP, AOP_FL_SIDE1); flRec_.at(p + k * 100000 + 12, 0, AOP_FL_STEP | AOP_FL_TRACK0); }
                    flRec_.at(p + k * 100000 + 50000, AOP_FL_SIDE1, 0);
                }
                flRec_.at(p + 1500000, 0, 0x7FFF);
            }
        }
        for (; flTurn_ <= t; flTurn_ += 200000)
            if ((flRec_.lines() & (AOP_FL_SELECT_A | AOP_FL_MOTOR_A)) == (AOP_FL_SELECT_A | AOP_FL_MOTOR_A)) { flRec_.at(flTurn_, AOP_FL_INDEX, 0); flRec_.at(flTurn_ + 2000, 0, AOP_FL_INDEX); }
        flRec_.run(t, tap ? int(t / 1000 % 4000 / 100) : simHead_);
        if (flRec_.news()) {
            const auto &r = flRec_.status();
            if (r.flags & AOP_FRF_BUS && r.state == AOP_FRS_TRIGGERED) {
                SimBus::outAt = qint64(t) * 1000 + 1000000;
                const aop_floppy_sync_t y{0, {}, 21400};
                emitFrame(AOP_NODE_ISA, AOP_FLOPPY_SYNC, &y, sizeof y);
            }
            floppyRecStatus(-1);
        }
    }
    if (simFl_.on && t >= flNext_) {
        flNext_ = t + 100000;
        if (t - flCmd_ > 3000000) { simFl_ = {}; simFl_.err = AOP_RX_SILENT; }                      // nobody is there any more: let go of the drive
        floppyLines(-1);
    }
    while (!beeps_.isEmpty() && t >= beeps_.front().first + beeps_.front().second) {
        aop_beep_t b{beeps_.front().first, beeps_.front().second, 896, 0, 0};
        emitFrame(AOP_NODE_ISA, AOP_BEEP_EVENT, &b, sizeof b);
        beeps_.pop_front();
    }

    if (t >= nextLink_) {
        nextLink_ = t + 1000000;
        aop_sense_status_t st{};
        st.ts_us = t; st.hw_rev = 15; st.rev_bits = 0xFF; st.arm_switch = 1;
        st.parts = AOP_SPART_EXP | AOP_SPART_FLASH | AOP_SPART_EXP2 | AOP_SPART_INA;
        st.flags = AOP_SSF_VALID | AOP_SSF_5VSB_ON | AOP_SSF_CARD_PWR;
        st.temp_c10[0] = int16_t(312 + noise(4) + (state_ == AOP_PS_RUNNING ? 60 : 0));
        st.temp_c10[1] = int16_t(298 + noise(4) + (state_ == AOP_PS_RUNNING ? 35 : 0));
        st.card_feed_mv = uint16_t(4960 + noise(10)); st.vdda_mv = 3301; st.flash_id = 0xEF4018;
        if (state_ == AOP_PS_RUNNING) { st.pg_hold_ms = 412; st.pg_release_cause = 1; }
        emitFrame(AOP_NODE_SENSE, AOP_SENSE_STATUS, &st, sizeof st);
        const bool pcOn = state_ != AOP_PS_IDLE && state_ != AOP_PS_TRIPPED && state_ != AOP_PS_OFF_WAIT;
        simWarm_ += ((pcOn ? 1.0 : 0.0) - simWarm_) * 0.1;
        if (!pcOn && (simLim_.state & AOP_TLS_PENDING)) simLim_.state = AOP_TLS_VALID | AOP_TLS_STORED;
        struct { aop_temp_sensors_t h; aop_temp_sensor_t s[2]; } ts{};   // two sensors: one on the processor, one in the air
        static const uint8_t rom[2][8] = {{0x28, 0xFF, 0x4B, 0x79, 0xA2, 0x16, 0x03, 0x7E}, {0x28, 0x1C, 0x90, 0x5D, 0x0C, 0x00, 0x00, 0x7B}};
        ts.h.ts_us = t; ts.h.count = 2; ts.h.lim = simLim_; ts.h.lim.state |= AOP_TLS_OPTIONS;
        ts.s[1].c10 = int16_t(265 + 215 * simWarm_ + noise(2));
        ts.s[0].c10 = int16_t(238 + 40 * simWarm_ + noise(1));
        std::memcpy(ts.s[1].rom, rom[0], 8); std::memcpy(ts.s[0].rom, rom[1], 8);
        if (simLost_) { ts.s[1].c10 = AOP_TEMP_NONE; ts.s[1].flags = AOP_TSF_LOST; }
        bool hot = false;
        for (auto &p : ts.s) if (p.c10 != AOP_TEMP_NONE && simLim_.probe_c10 != AOP_TEMP_NONE && p.c10 >= simLim_.probe_c10) { p.flags = AOP_TSF_OVER; hot = true; }
        simHot_ = hot ? uint8_t(simHot_ < 9 ? simHot_ + 1 : 9) : 0;
        emitFrame(AOP_NODE_SENSE, AOP_TEMP_SENSORS, &ts, sizeof ts);
        const int bd = std::max(st.temp_c10[0], st.temp_c10[1]);
        if (pcOn && (simHot_ >= 2 || bd >= simLim_.board_c10)) {
            logText(AOP_NODE_SENSE, simHot_ >= 2 ? "OVER-TEMPERATURE: a DS18B20 is at its limit - all rails off" : "OVER-TEMPERATURE: a board sensor is at its limit - all rails off");
            trip(-1, 10, simHot_ >= 2 ? std::max(ts.s[0].c10, ts.s[1].c10) : bd);
        } else if (pcOn && simLost_ && (simLim_.options & AOP_TLO_LOST_OFF) && simLim_.probe_c10 != AOP_TEMP_NONE) {
            logText(AOP_NODE_SENSE, "TEMPERATURE SENSOR 28-0316a2794bff STOPPED ANSWERING (set to switch the PC off)");
            trip(-1, 10, AOP_TEMP_NONE);
        }
        aop_link_stats_t ls{};
        ls.ts_us = t; ls.usb_speed = 1; ls.cat6_up = 1; ls.cat6_baud = 2000000;
        ls.cat6_frames_ok = framesTx_ / 3; ls.cat6_rtt_us = uint16_t(380 + noise(40));
        ls.usb_frames_tx = framesTx_;
        emitFrame(AOP_NODE_SENSE, AOP_LINK_STATS, &ls, sizeof ls);
        ls.sync_offset_us = 37; ls.sync_drift_ppb = 1200;
        emitFrame(AOP_NODE_ISA, AOP_LINK_STATS, &ls, sizeof ls);
    }

    if (t >= nextSamples_) {
        nextSamples_ = t + 20000;
        aop_rail_samples_t s{};
        s.ts_us = t;
        const bool running = state_ == AOP_PS_RUNNING;
        for (int r = 0; r < AOP_RAIL_COUNT; r++) {
            double lvl = (r == AOP_RAIL_5VSB) ? 1.0 : level_[r];
            double ripple = std::abs(kNominal[r]) * 0.004;
            s.mv_psu[r] = int32_t(kNominal[r] + noise(ripple));
            s.mv[r] = int32_t(kNominal[r] * lvl + noise(ripple) * lvl);
            double load = kLoad[r] * lvl * (running ? 1.0 + 0.15 * std::sin(double(t) / 3e5 + r) : 0.6);
            s.ma[r] = int32_t(load + noise(kLoad[r] * 0.03));
            if (kNominal[r] < 0) s.ma[r] = -std::abs(s.ma[r]);
        }
        emitFrame(AOP_NODE_SENSE, AOP_RAIL_SAMPLES, &s, sizeof s);
    }

    if (t >= nextVitals_) {
        nextVitals_ = t + 100000;
        aop_bus_vitals_t v{};
        v.ts_us = t;
        v.window_us = 100000;
        v.osc_hz = 14318180;
        if (state_ == AOP_PS_RUNNING) {
            v.clk_hz = 8000000 + uint32_t(noise(200));
            v.state = 0x18;
            v.io_rd = 1200 + QRandomGenerator::global()->bounded(800);
            v.io_wr = 900 + QRandomGenerator::global()->bounded(600);
            v.mem_rd = 40000 + QRandomGenerator::global()->bounded(20000);
            v.mem_wr = 15000 + QRandomGenerator::global()->bounded(5000);
            v.refresh = 6600;    // ~15 us refresh
            v.irq_seen = uint16_t(QRandomGenerator::global()->bounded(2) ? 0x0040 : 0x0010);
        } else if (state_ == AOP_PS_PG_HOLD || state_ == AOP_PS_RAMP) {
            v.state = 0x01 | 0x08;  // in reset, OSC present
        }
        if (state_ != AOP_PS_IDLE && state_ != AOP_PS_TRIPPED)
            emitFrame(AOP_NODE_ISA, AOP_BUS_VITALS, &v, sizeof v);
    }

    if (t >= nextSync_) {
        nextSync_ += 1000000;
        aop_sync_t m{pulse_, t}, e{pulse_, t + 37};   // ISA clock 37 us off for the demo
        emitFrame(AOP_NODE_SENSE, AOP_SYNC_MARK, &m, sizeof m);
        emitFrame(AOP_NODE_ISA, AOP_SYNC_EDGE, &e, sizeof e);
        pulse_++;
    }
}

// ---------------------------------------------------------------- logic analyser simulation
void Simulator::sendEdges(const QVector<QPair<qint64, QPair<int, int>>> &edges, uint8_t flags)
{
    const uint32_t per = cap_.period_ns ? cap_.period_ns : 10;
    int i = 0;
    do {
        uint8_t buf[AOP_MAX_PAYLOAD];
        aop_edge_hdr_t h{};
        h.t0_ns = uint64_t(lastEdgeNs_);
        h.period_ns = per;
        h.flags = flags;
        const int maxRec = int((AOP_MAX_PAYLOAD - sizeof h) / sizeof(aop_edge_t));
        int n = 0;
        qint64 cur = lastEdgeNs_;
        while (i < edges.size() && n < maxRec - 1) {
            qint64 ticks = (edges[i].first - cur) / per;
            if (ticks < 0) ticks = 0;
            if (ticks > 65535) {   // overflow record
                aop_edge_t ov{65535, 0xFF, 0};
                std::memcpy(buf + sizeof h + n * sizeof ov, &ov, sizeof ov);
                n++;
                cur += qint64(65535) * per;
                continue;
            }
            aop_edge_t e{uint16_t(ticks), uint8_t(edges[i].second.first), uint8_t(edges[i].second.second)};
            std::memcpy(buf + sizeof h + n * sizeof e, &e, sizeof e);
            n++;
            cur += ticks * per;
            i++;
        }
        h.count = uint16_t(n);
        if (i < edges.size()) h.flags &= ~4u;   // end flag only on the last frame
        std::memcpy(buf, &h, sizeof h);
        emitFrame(AOP_NODE_ISA, AOP_EDGE_STREAM, buf, uint16_t(sizeof h + n * sizeof(aop_edge_t)));
        lastEdgeNs_ = cur;
        flags &= ~1u;
    } while (i < edges.size());
}

void Simulator::captureTick(uint64_t t_us)
{
    const qint64 tns = qint64(t_us) * 1000;
    if (tns <= lastGenNs_) return;
    const bool running = state_ == AOP_PS_RUNNING || (state_ == AOP_PS_MANUAL && manualPg_);
    const bool inReset = !running && state_ != AOP_PS_IDLE && state_ != AOP_PS_TRIPPED;
    QVector<QPair<qint64, QPair<int, int>>> out;
    if (cap_.mode != AOP_CAP_TRIGGERED) {
        // Same budget as a USB Full Speed link: ~1 MB/s / 4-byte records = 250k edges/s
        const qint64 budget = std::max<qint64>(1, 250000 * (tns - lastGenNs_) / 1000000000LL);
        bool lost = false;
        SimBus::gen(lastGenNs_, tns, running, inReset, postWrites_, lvl_, [&](int pin, qint64 t, int l) {
            if (!selected(pin)) return true;
            if (out.size() >= budget) { lost = true; return false; }
            out.push_back({t, {pin, l}});
            return true;
        });
        if (out.isEmpty()) {   // nothing changed: still advance the time base so the view scrolls
            const qint64 per = cap_.period_ns ? cap_.period_ns : 10;
            lastEdgeNs_ += ((tns - lastEdgeNs_) / per) * per;
        }
        sendEdges(out, lost ? 2 : 0);
    } else {
        const qint64 pre = qint64(cap_.window_ns) * cap_.pre_trigger_pct / 100, post = qint64(cap_.window_ns) - pre;
        if (trigT_ < 0) {
            SimBus::gen(lastGenNs_, tns, running, inReset, postWrites_, lvl_, [&](int pin, qint64 t, int l) {
                if (trigT_ < 0 && pin == cap_.trig_pin &&
                    (cap_.trig_edge == AOP_TRIG_ANY || (cap_.trig_edge == AOP_TRIG_RISING && l == 1) ||
                     (cap_.trig_edge == AOP_TRIG_FALLING && l == 0)))
                    trigT_ = t;
                return true;
            });
            if (trigT_ >= 0) {
                uint8_t st[2] = {3, 0};
                emitFrame(AOP_NODE_ISA, AOP_CAPTURE_STATUS, st, 2);
            }
        } else if (tns >= trigT_ + post) {
            int l2[128];
            SimBus::idleLevels(l2, running || inReset, inReset);
            QVector<QPair<qint64, QPair<int, int>>> snap;
            const qint64 a = trigT_ - pre;
            // warm-up 20 us before the window so bus lines have real values, then snapshot at the window start
            SimBus::gen(a - 20000, a, running, inReset, postWrites_, l2, [](int, qint64, int) { return true; });
            for (int p = 0; p < 128; p++) if (selected(p)) snap.push_back({a, {p, l2[p] < 0 ? 0 : l2[p]}});
            lastEdgeNs_ = a;
            sendEdges(snap, 1);
            SimBus::gen(a, trigT_ + post, running, inReset, postWrites_, l2, [&](int pin, qint64 t, int l) {
                if (!selected(pin)) return true;
                if (out.size() >= 400000) return false;
                out.push_back({t, {pin, l}});
                return true;
            });
            sendEdges(out, 4);
            capturing_ = false;
            uint8_t st[2] = {4, 0};
            emitFrame(AOP_NODE_ISA, AOP_CAPTURE_STATUS, st, 2);
        }
    }
    lastGenNs_ = tns;
}

void Simulator::serialOut(uint64_t t, uint8_t port, const char *text)
{
    const int n = int(std::strlen(text));
    QByteArray b(int(sizeof(aop_serial_hdr_t)), 0);
    aop_serial_hdr_t h{t, port, uint8_t(n), 0};
    std::memcpy(b.data(), &h, sizeof h);
    b.append(text, n);
    emitFrame(AOP_NODE_ISA, AOP_SERIAL_DATA, b.constData(), uint16_t(b.size()));
}

void Simulator::scheduleBeeps(uint64_t t, const QVector<int> &pattern)
{
    for (int ms : pattern) {
        beeps_.push_back({t, uint32_t(ms) * 1000u});
        t += uint64_t(ms + 250) * 1000u;
    }
}
