#include "capture.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <setupapi.h>
#include <winusb.h>
using Sock = SOCKET;
using SockLen = int;
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
using Sock = int;
using SockLen = socklen_t;
static int closesocket(int s) { return close(s); }
static const int INVALID_SOCKET = -1;
#endif

const char *const kCapKind[8] = {"I/O read", "I/O write", "Mem read", "Mem write", "DMA to mem", "Mem to DMA", "Refresh", "LOST"};
const char *const kCapLine[96] = {
    "SA0", "SA1", "SA2", "SA3", "SA4", "SA5", "SA6", "SA7", "SA8", "SA9", "SA10", "SA11", "SA12", "SA13", "SA14", "SA15", "SA16", "SA17", "SA18", "SA19",
    "LA17", "LA18", "LA19", "LA20", "LA21", "LA22", "LA23", "SD0", "SD1", "SD2", "SD3", "SD4", "SD5", "SD6", "SD7", "SD8", "SD9", "SD10", "SD11", "SD12",
    "SD13", "SD14", "SD15", "BALE", "AEN", "IOR", "IOW", "SMEMR", "SMEMW", "MEMR", "MEMW", "SBHE", "MEMCS16", "IOCS16", "IOCHRDY", "OWS", "IOCHCK",
    "REFRESH", "MASTER", "TC", "RESET", "CLK", "OSC", "DRQ0", "DRQ1", "DRQ2", "DRQ3", "DRQ5", "DRQ6", "DRQ7", "DACK0", "DACK1", "DACK2", "DACK3",
    "DACK5", "DACK6", "DACK7", "IRQ3", "IRQ4", "IRQ5", "IRQ6", "IRQ7", "IRQ9", "IRQ10", "IRQ11", "IRQ12", "IRQ14", "IRQ15", "", "", "SPK_A", "SPK_B",
    "TRIG_IN", "PROBE", "TRIG_OUT", ""};   // names as in isasignals.cpp

static uint32_t rd32(const uint8_t *p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
static void wr32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = uint8_t(v >> (8 * i)); }

// ------------------------------------------------------------------ store
void CapStore::clear()
{
    cyc.clear(); st.clear(); shown.clear();
    std::fill(std::begin(kinds), std::end(kinds), 0);
    audio = sense = bad = lost = 0;
    haveDrops_ = haveCyc_ = haveAud_ = haveTin_ = frozen = false;
    hit = UINT64_MAX;
    t_ = 0; left_ = 0;
}

uint64_t CapStore::time(uint32_t lo)
{
    // records can be a few ms out of order (a cycle carries its start time): take the nearest wrap of the 28-bit time
    const uint32_t d = (lo - uint32_t(t_)) & 0xFFFFFFF;
    if (d >= 1u << 27) { const uint64_t back = (1u << 28) - d; return t_ > back ? t_ - back : 0; }
    t_ += d;
    return t_;
}

void CapStore::add(const CapCycle &c)
{
    kinds[c.kind]++;
    const uint64_t i = cyc.end();
    cyc.push(c);
    while (!shown.empty() && shown.front() < cyc.begin()) { shown.pop_front(); gone++; }
    if (f_.match(c)) shown.push_back(i);
    if (hit != UINT64_MAX) { if (left_ == 0 || --left_ == 0) frozen = true; }
    else if (stopOn_ && c.kind != CK_LOST && stop_.match(c)) { hit = i; left_ = after_; if (!left_) frozen = true; }
}

void CapStore::lostAt(uint64_t t, CapLost what, uint32_t n)
{
    lost += n;
    CapCycle c{};
    c.t = t; c.kind = CK_LOST; c.addr = n; c.data = what;
    add(c);
}

void CapStore::netLost(uint32_t n) { if (!frozen) lostAt(t_, CL_NET, n); }

void CapStore::setFilter(const CapFilter &f)
{
    f_ = f;
    shown.clear();
    for (uint64_t i = cyc.begin(); i < cyc.end(); i++) if (f_.match(cyc.at(i))) shown.push_back(i);
}

void CapStore::feed(const uint8_t *p, size_t n)
{
    for (; n >= 16 && !frozen; p += 16, n -= 16) {
        const uint32_t w0 = rd32(p), w1 = rd32(p + 4), w2 = rd32(p + 8), w3 = rd32(p + 12), tag = w0 >> 28, lo = w0 & 0xFFFFFFF;
        if (tag == 2 && w3 == 0x52455635u) {
            t_ = uint64_t(w1) << 28 | lo;
            if (haveDrops_ && w2 != drops_) lostAt(t_, CL_CARD, w2 - drops_);
            haveDrops_ = true; drops_ = w2;
            continue;
        }
        const uint32_t kind = w1 >> 28;
        if (tag == 1) {
            const uint64_t t = time(lo);
            const bool tin = w3 >> (CAP_TRIG_IN - 64) & 1;
            st.push({t, {w1, w2, w3}});
            if (stopTrig_ && tin && haveTin_ && !tin_ && hit == UINT64_MAX) { hit = cyc.end(); left_ = after_; if (!left_ || !cyc.end()) frozen = true; }   // lines only: stop at once
            tin_ = tin; haveTin_ = true;
        }
        else if (tag == 3 && w1 >= 1 && w1 <= 8) { time(lo); sense += w1; }
        else if (tag == 4 && kind <= 6) {
            const uint64_t t = time(lo);
            if (haveCyc_ && w3 != nextCyc_) lostAt(t, CL_CYCLES, w3 - nextCyc_);
            haveCyc_ = true; nextCyc_ = w3 + 1;
            const bool dma = kind == CK_DMA_TO_MEM || kind == CK_MEM_TO_DMA;
            const uint32_t f = w1 >> 24 & 15;
            CapCycle c;
            c.t = t; c.addr = w1 & 0xFFFFFF; c.seq = w3; c.data = uint16_t(w2); c.ticks = uint16_t(w2 >> 16); c.kind = uint8_t(kind);
            c.flags = uint8_t((f & 8 ? CF_SBHE_N : 0) | (dma ? 0 : (f & 4 ? CF_AEN : 0) | (f & 2 ? 0 : CF_ZWS) | (f & 1 ? CF_WAIT : 0)));
            c.dack = uint8_t(dma ? f & 7 : 0xFF);
            add(c);
        } else if (tag == 5) {
            const uint64_t t = time(lo);
            if (haveAud_ && w3 != nextAud_) lostAt(t, CL_AUDIO, w3 - nextAud_);
            haveAud_ = true; nextAud_ = w3 + 1; audio++;
        } else bad++;
    }
}

uint64_t CapStore::firstState(uint64_t t) const
{
    uint64_t a = st.begin(), b = st.end();                   // first state after t
    while (a < b) { const uint64_t m = a + (b - a) / 2; if (st.at(m).t <= t) a = m + 1; else b = m; }
    return a > st.begin() ? a - 1 : a;
}

bool CapStore::writeVcd(std::ostream &o) const
{
    o << "$version ISA Debug Card $end\n$timescale 10 ns $end\n$scope module isa $end\n";
    auto id = [](int i) { return std::string(1, char(33 + i % 90)) + (i >= 90 ? "x" : ""); };
    for (int i = 0; i < 96; i++) if (*kCapLine[i]) o << "$var wire 1 " << id(i) << ' ' << kCapLine[i] << " $end\n";
    o << "$upscope $end\n$enddefinitions $end\n";
    const uint64_t a = st.begin(), t0 = st.end() > a ? st.at(a).t : 0;
    for (uint64_t k = a; k < st.end(); k++) {
        const CapState &s = st.at(k);
        o << '#' << s.t - t0 << '\n';
        for (int i = 0; i < 96; i++) if (*kCapLine[i] && (k == a || s.bit(i) != st.at(k - 1).bit(i))) o << char('0' + s.bit(i)) << id(i) << '\n';
    }
    return o.good();
}

bool CapStore::writeCsv(std::ostream &o) const
{
    o << "time_us,cycle,address,data,length_ns,width,dack,wait,zero_wait,number\n";
    char b[160];
    for (uint64_t i : shown) {
        const CapCycle &c = cyc.at(i);
        if (c.kind == CK_LOST) std::snprintf(b, sizeof b, "%.2f,LOST,%u,,,,,,,\n", double(c.t) / 100, c.addr);
        else std::snprintf(b, sizeof b, "%.2f,%s,%06X,%04X,%u,%d,%s,%d,%d,%u\n", double(c.t) / 100, kCapKind[c.kind], c.addr, c.data, c.ticks * 10u,
                           c.flags & CF_SBHE_N ? 8 : 16, c.dack < 8 ? std::to_string(c.dack).c_str() : "", c.flags & CF_WAIT ? 1 : 0, c.flags & CF_ZWS ? 1 : 0, c.seq);
        o << b;
    }
    return o.good();
}

// ------------------------------------------------------------------ datagrams
size_t CapDatagrams::payload(const uint8_t *&d, size_t n, uint32_t &lost)
{
    lost = 0;
    if (n < 32 || std::memcmp(d, "ISA5", 4) || d[8] != 15 || (d[10] & 0x80) || n != 16u + 16u * d[9]) { bad++; return 0; }   // 80h = graphics card design
    const uint32_t seq = rd32(d + 4);
    if (have_ && seq != next_) {
        const uint32_t miss = seq - next_;
        if (miss >= 1u << 31) { bad++; return 0; }           // late or repeated
        lost = miss; missing += miss;
    }
    have_ = true; next_ = seq + 1; count++;
    d += 16;
    return n - 16;
}

// ------------------------------------------------------------------ simulated card
void CapSim::rec(std::vector<uint8_t> &o, uint32_t tag, uint64_t t, uint32_t a, uint32_t b, uint32_t c)
{
    const size_t n = o.size();
    o.resize(n + 16);
    wr32(&o[n], tag << 28 | uint32_t(t & 0xFFFFFFF)); wr32(&o[n + 4], a); wr32(&o[n + 8], b); wr32(&o[n + 12], c);
}

void CapSim::cycle(std::vector<uint8_t> &o, uint64_t t, int kind, uint32_t addr, uint16_t data, uint16_t len, uint32_t flags, bool cycles, bool lines)
{
    if (lines) {
        uint32_t w[3] = {0, 0, 0};
        auto set = [&](int i, bool v) { if (v) w[i / 32] |= 1u << (i % 32); else w[i / 32] &= ~(1u << (i % 32)); };
        for (int i = 45; i <= 58; i++) set(i, true);         // strobes and status lines at rest
        for (int i = 70; i <= 76; i++) set(i, true);         // DACK#
        set(88, true);
        for (int i = 0; i < 20; i++) set(i, addr >> i & 1);
        for (int i = 0; i < 7; i++) set(20 + i, addr >> (17 + i) & 1);
        for (int i = 0; i < 16; i++) set(27 + i, data >> i & 1);
        const int strobe = kind == CK_IOR ? 45 : kind == CK_IOW ? 46 : kind == CK_MEMR || kind == CK_REFRESH ? 47 : 48;
        set(93, t / 50000 & 1);                              // 1 kHz on the probe
        set(92, t % 20000000 < 5000);                        // trigger in: 50 us every 200 ms
        set(94, kind == CK_IOW && addr == 0x80);             // trigger out with a POST code
        set(57, kind != CK_REFRESH);
        rec(o, 1, t - 5, w[0], w[1], w[2]);
        set(strobe, false); rec(o, 1, t, w[0], w[1], w[2]);
        set(strobe, true); rec(o, 1, t + len, w[0], w[1], w[2]);
    }
    if (cycles) rec(o, 4, t, uint32_t(kind) << 28 | flags << 24 | addr, uint32_t(len) << 16 | data, seq_++);
}

void CapSim::block(std::vector<uint8_t> &o, uint32_t ticks, bool cycles, bool lines)
{
    static const uint8_t post[] = {0x01, 0x03, 0x05, 0x0D, 0x1A, 0x20, 0x2A, 0x31, 0x41, 0x52, 0x60, 0x75, 0x82, 0xAA};
    for (const uint64_t end = t_ + ticks; t_ < end; t_ += 125, n_++) {         // one bus cycle every 1.25 us
        if (t_ >= nextTime_) { rec(o, 2, t_, uint32_t(t_ >> 28), 0, 0x52455635u); nextTime_ = t_ + 100000; }
        const uint32_t f = 0xA;                                                // SBHE# high, 0WS# high
        if (n_ % 12 == 0) cycle(o, t_, CK_REFRESH, n_ / 12 & 0xFF, 0xFFFF, 45, f, cycles, lines);
        else if (n_ % 4000 == 101) cycle(o, t_, CK_IOW, 0x80, uint16_t(0xFF00 | post[n_ / 4000 % sizeof post]), 48, f, cycles, lines);
        else if (n_ % 40 == 7) cycle(o, t_, CK_IOR, 0x3DA, uint16_t(0xFF00 | (n_ & 9)), 48, f, cycles, lines);
        else if (n_ % 40 == 23) cycle(o, t_, CK_MEMW, 0xB8000 + (n_ / 20 % 4000 & ~1u), uint16_t(0x0720 + n_ / 40 % 64), 30, 2 | 1, cycles, lines);
        else cycle(o, t_, CK_MEMR, 0xC0000 + (n_ & 0x7FFF), uint16_t(0xFF00 | ((n_ * 37 + 0x55) & 0xFF)), 50, f, cycles, lines);
    }
}

// ------------------------------------------------------------------ engine
void CapEngine::start(const Setup &s)
{
    stop();
    s_ = s;
    bytes = datagrams = netMissing = recorded = 0;
    say("");
    if (!s_.record.empty()) {
        rec_.open(s_.record, std::ios::binary | std::ios::trunc);
        if (!rec_) { say("Cannot write the recording file"); return; }
    }
    run_ = true;
    th_ = std::thread([this] {
        switch (s_.source) {
        case Net: loopNet(); break;
        case Usb: loopUsb(); break;
        case File: loopFile(); break;
        case Sim: loopSim(); break;
        }
        run_ = false;
    });
}

void CapEngine::stop()
{
    quit_ = true;
    if (th_.joinable()) th_.join();
    quit_ = false;
    if (rec_.is_open()) rec_.close();
    rec_.clear();
}

std::string CapEngine::message() { std::lock_guard<std::mutex> g(mm_); return msg_; }

void CapEngine::take(const uint8_t *p, size_t n)
{
    bytes += n;
    if (rec_.is_open()) {
        rec_.write(reinterpret_cast<const char *>(p), std::streamsize(n));
        if (!rec_) { rec_.close(); say("The recording stopped: cannot write to the file (disk full?)"); }
        else recorded += n;
    }
    std::lock_guard<std::mutex> g(store.m);
    store.feed(p, n);
}

void CapEngine::loopFile()
{
    std::ifstream f(s_.file, std::ios::binary);
    if (!f) { say("Cannot open the file"); return; }
    std::vector<uint8_t> b(1 << 16);
    while (!quit_) {
        f.read(reinterpret_cast<char *>(b.data()), std::streamsize(b.size()));
        const size_t n = size_t(f.gcount()) & ~size_t(15);
        if (!n) break;
        take(b.data(), n);
    }
}

void CapEngine::loopSim()
{
    CapSim sim;
    std::vector<uint8_t> b;
    while (!quit_) {
        b.clear();
        if (s_.sim) s_.sim(b, 2000000); else sim.block(b, 2000000, s_.cycles, s_.lines);
        take(b.data(), b.size());
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
}

// One socket per address of this PC: a broadcast from a socket without an address leaves only through one network port. The card remembers a
// PC for 5 s, so the request is repeated every second, also straight to the card's own address (that also opens the way back in a firewall).
void CapEngine::loopNet()
{
#ifdef _WIN32
    WSADATA wd;
    if (WSAStartup(MAKEWORD(2, 2), &wd)) { say("No network"); return; }
#endif
    struct S { Sock s; uint32_t ip; };
    std::vector<S> socks;
    std::vector<uint32_t> ips{htonl(INADDR_LOOPBACK)};
    char host[256] = "";
    gethostname(host, sizeof host - 1);
    addrinfo hint{}, *ai = nullptr;
    hint.ai_family = AF_INET;
    if (!getaddrinfo(host, nullptr, &hint, &ai)) {
        for (addrinfo *a = ai; a; a = a->ai_next) ips.push_back(reinterpret_cast<sockaddr_in *>(a->ai_addr)->sin_addr.s_addr);
        freeaddrinfo(ai);
    }
    std::sort(ips.begin(), ips.end());
    ips.erase(std::unique(ips.begin(), ips.end()), ips.end());
    uint32_t card;
    std::memcpy(&card, s_.card, 4);
    for (uint32_t ip : ips) {
        Sock s = socket(AF_INET, SOCK_DGRAM, 0);
        if (s == INVALID_SOCKET) continue;
        int on = 1, buf = 32 << 20;
        setsockopt(s, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<char *>(&on), sizeof on);
        setsockopt(s, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<char *>(&buf), sizeof buf);
        sockaddr_in a{};
        a.sin_family = AF_INET; a.sin_addr.s_addr = ip;
        if (bind(s, reinterpret_cast<sockaddr *>(&a), sizeof a)) { closesocket(s); continue; }
        socks.push_back({s, ip});
    }
    say(socks.empty() ? "No network port on this PC" : "Asking the card for its stream...");
    CapDatagrams dg;
    const uint8_t sub[17] = "ISA15SUB\0\0\0\0\0\0\0";
    auto next = std::chrono::steady_clock::now(), last = next;
    bool heard = false;
    std::vector<uint8_t> b(65536);
    while (!quit_ && !socks.empty()) {
        const auto now = std::chrono::steady_clock::now();
        if (now >= next) {
            next = now + std::chrono::seconds(1);
            for (const S &s : socks) {
                auto to = [&](uint32_t ip) {
                    sockaddr_in a{};
                    a.sin_family = AF_INET; a.sin_port = htons(s_.port); a.sin_addr.s_addr = ip;
                    sendto(s.s, reinterpret_cast<const char *>(sub), 16, 0, reinterpret_cast<sockaddr *>(&a), sizeof a);
                };
                const bool loop = s.ip == htonl(INADDR_LOOPBACK), cardLoop = s_.card[0] == 127;
                if (!loop) to(htonl(INADDR_BROADCAST));
                // straight to the card only from the port on its own network: 169.254.x.y or the same first three numbers
                const uint32_t mask = s_.card[0] == 169 && s_.card[1] == 254 ? htonl(0xFFFF0000u) : htonl(0xFFFFFF00u);
                if (card && loop == cardLoop && (loop || (card & mask) == (s.ip & mask))) to(card);
            }
            if (heard && now - last > std::chrono::seconds(3)) { heard = false; say("The card stopped sending"); }
        }
        fd_set fs;
        FD_ZERO(&fs);
        Sock top = 0;
        for (const S &s : socks) { FD_SET(s.s, &fs); top = std::max(top, s.s); }
        timeval tv{0, 100000};
        if (select(int(top) + 1, &fs, nullptr, nullptr, &tv) <= 0) continue;
        for (const S &s : socks) {
            if (!FD_ISSET(s.s, &fs)) continue;
            const int n = int(recv(s.s, reinterpret_cast<char *>(b.data()), int(b.size()), 0));
            if (n <= 0) continue;                            // e.g. "port unreachable" from another device
            const uint8_t *p = b.data();
            uint32_t miss;
            const size_t len = dg.payload(p, size_t(n), miss);
            if (!len) { if (n > 10 && !std::memcmp(b.data(), "ISA5", 4) && (b[10] & 0x80)) say("Ethernet carries the graphics card's picture now: capture over USB 2.0 instead"); continue; }
            if (!heard) { heard = true; say(""); }
            last = std::chrono::steady_clock::now();
            datagrams = dg.count; netMissing = dg.missing;
            if (miss) { std::lock_guard<std::mutex> g(store.m); store.netLost(miss); }
            take(p, len);
        }
    }
    for (const S &s : socks) closesocket(s.s);
#ifdef _WIN32
    WSACleanup();
#endif
}

#ifdef _WIN32
static HANDLE openUsb()
{
    static const GUID g = {0x6E0A5B1C, 0x15A5, 0x4D31, {0x9C, 0x15, 0x0A, 0x5B, 0x1C, 0x15, 0x00, 0x15}};   // fpga/tools/usbdesc15.py
    HDEVINFO di = SetupDiGetClassDevsW(&g, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (di == INVALID_HANDLE_VALUE) return INVALID_HANDLE_VALUE;
    HANDLE h = INVALID_HANDLE_VALUE;
    SP_DEVICE_INTERFACE_DATA id{};
    id.cbSize = sizeof id;
    if (SetupDiEnumDeviceInterfaces(di, nullptr, &g, 0, &id)) {
        DWORD n = 0;
        SetupDiGetDeviceInterfaceDetailW(di, &id, nullptr, 0, &n, nullptr);
        std::vector<uint8_t> b(std::max<size_t>(n, sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W)));
        auto *d = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W *>(b.data());
        d->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if (SetupDiGetDeviceInterfaceDetailW(di, &id, d, n, nullptr, nullptr))
            h = CreateFileW(d->DevicePath, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    }
    SetupDiDestroyDeviceInfoList(di);
    return h;
}

void CapEngine::loopUsb()
{
    HANDLE h = openUsb();
    WINUSB_INTERFACE_HANDLE w = nullptr;
    if (h == INVALID_HANDLE_VALUE) { say("No rev 15 capture device on USB. Is the second USB cable plugged in and the FPGA loaded?"); return; }
    if (!WinUsb_Initialize(h, &w)) { CloseHandle(h); say("Cannot open the capture device (used by another program?)"); return; }
    const UCHAR ep = 0x81;
    UCHAR on = 1;
    WinUsb_SetPipePolicy(w, ep, RAW_IO, sizeof on, &on);
    constexpr int N = 16;
    constexpr DWORD LEN = 1 << 16;                           // whole packets, as RAW_IO asks
    std::vector<std::vector<uint8_t>> buf(N, std::vector<uint8_t>(LEN));
    OVERLAPPED ov[N] = {};
    bool ok = true;
    int queued = 0;
    auto submit = [&](int i) {
        ResetEvent(ov[i].hEvent);
        return WinUsb_ReadPipe(w, ep, buf[i].data(), LEN, nullptr, &ov[i]) || GetLastError() == ERROR_IO_PENDING;
    };
    for (int i = 0; i < N; i++) ov[i].hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    for (int i = 0; i < N && ok; i++) if ((ok = submit(i))) queued++;
    for (int i = 0; ok && !quit_;) {
        if (WaitForSingleObject(ov[i].hEvent, 100) == WAIT_TIMEOUT) continue;
        DWORD n = 0;
        ok = WinUsb_GetOverlappedResult(w, &ov[i], &n, FALSE);
        if (ok && n >= 16) take(buf[i].data(), n & ~DWORD(15));
        if (ok) ok = submit(i);
        i = (i + 1) % N;
    }
    if (!ok) say("The USB connection to the card was lost");
    WinUsb_AbortPipe(w, ep);
    for (int i = 0; i < queued; i++) { DWORD n; WinUsb_GetOverlappedResult(w, &ov[i], &n, TRUE); }
    for (auto &o : ov) CloseHandle(o.hEvent);
    WinUsb_Free(w);
    CloseHandle(h);
}
#else
void CapEngine::loopUsb() { say("USB capture works on Windows only"); }
#endif
