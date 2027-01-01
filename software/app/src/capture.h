// Fast capture of the rev 15 card (USB 2.0 high speed or gigabit Ethernet, PROTOCOL.md section 7): receivers, record decoder and memory.
// Plain C++ without Qt, so tests/test_capture.cpp can check it on its own. The same decoder in Python: tools/rev15/isa15.py.
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

enum CapKind : uint8_t { CK_IOR, CK_IOW, CK_MEMR, CK_MEMW, CK_DMA_TO_MEM, CK_MEM_TO_DMA, CK_REFRESH, CK_LOST };
enum CapFlag : uint8_t { CF_WAIT = 1, CF_ZWS = 2, CF_AEN = 4, CF_SBHE_N = 8 };
enum CapLost : uint8_t { CL_CARD, CL_CYCLES, CL_AUDIO, CL_NET };
extern const char *const kCapKind[8];
extern const char *const kCapLine[96];                       // "" = not a line

struct CapCycle {                                            // CK_LOST: addr = how many, data = CapLost
    uint64_t t;                                              // 10 ns ticks
    uint32_t addr, seq;
    uint16_t data, ticks;
    uint8_t kind, flags, dack;
};
struct CapState { uint64_t t; uint32_t l[3]; bool bit(int i) const { return l[i / 32] >> (i % 32) & 1; } };

enum { CAP_TRIG_IN = 92 };                                  // line number of trigger in (kCapLine)

struct CapFilter {                                           // what the list shows; also used as the stop condition
    uint8_t kinds = 0xFF;                                    // bit = CapKind
    uint32_t lo = 0, hi = 0xFFFFFF;
    int data = -1;                                           // -1 = any; compared in 8 bits when below 100h
    bool match(const CapCycle &c) const
    {
        if (!(kinds >> c.kind & 1)) return false;
        if (c.kind == CK_LOST) return true;
        return c.addr >= lo && c.addr <= hi && (data < 0 || (data < 0x100 ? (c.data & 0xFF) == data : c.data == data));
    }
};

template <class T> class CapRing {
public:
    explicit CapRing(size_t cap) : cap_(cap) {}
    void push(const T &v) { if (v_.size() < cap_) v_.push_back(v); else v_[size_t(n_ % cap_)] = v; n_++; }
    void clear() { std::vector<T>().swap(v_); n_ = 0; }
    uint64_t end() const { return n_; }                      // numbers never repeat; valid are begin() .. end() - 1
    uint64_t begin() const { return n_ - v_.size(); }
    const T &at(uint64_t i) const { return v_[size_t(i % cap_)]; }
private:
    size_t cap_;
    std::vector<T> v_;
    uint64_t n_ = 0;
};

class CapStore {                                             // hold m while using anything here
public:
    explicit CapStore(size_t cycles = size_t(1) << 21, size_t states = size_t(1) << 20) : cyc(cycles), st(states) {}
    std::mutex m;
    CapRing<CapCycle> cyc;
    CapRing<CapState> st;
    std::deque<uint64_t> shown;                              // numbers of the cycles that pass the filter
    uint64_t gone = 0;                                       // entries that have left the front of shown (never goes back)
    uint64_t kinds[8] = {}, audio = 0, sense = 0, bad = 0, lost = 0;
    void clear();
    void feed(const uint8_t *p, size_t n);                   // whole 16-byte records; frozen after the stop condition
    void netLost(uint32_t n);
    void setFilter(const CapFilter &f);
    const CapFilter &filter() const { return f_; }
    void setStop(bool on, const CapFilter &f, uint32_t after) { stopOn_ = on; stop_ = f; after_ = after; hit = UINT64_MAX; frozen = false; }
    void setStopTrig(bool on, uint32_t after) { stopTrig_ = on; if (on) after_ = after; }   // after setStop: also stop when trigger in rises (needs line changes)
    uint64_t hit = UINT64_MAX;                               // number of the cycle that met the stop condition, or the next one after trigger in
    bool frozen = false;
    uint64_t now() const { return t_; }
    uint64_t firstState(uint64_t t) const;                   // number of the last line state at or before t (or the oldest)
    bool writeVcd(std::ostream &o) const;
    bool writeCsv(std::ostream &o) const;                    // the shown cycles
private:
    void add(const CapCycle &c);
    void lostAt(uint64_t t, CapLost what, uint32_t n);
    uint64_t time(uint32_t lo);
    CapFilter f_, stop_;
    bool stopOn_ = false, stopTrig_ = false, tin_ = false, haveTin_ = false, haveDrops_ = false, haveCyc_ = false, haveAud_ = false;
    uint32_t after_ = 0, left_ = 0, drops_ = 0, nextCyc_ = 0, nextAud_ = 0;
    uint64_t t_ = 0;
};

// Takes the datagrams apart: header check and loss count
class CapDatagrams {
public:
    // Returns the record bytes in d (pointer moved past the header), 0 = not usable. lost = datagrams missing before this one.
    size_t payload(const uint8_t *&d, size_t n, uint32_t &lost);
    uint64_t count = 0, bad = 0, missing = 0;
private:
    bool have_ = false;
    uint32_t next_ = 0;
};

// Records like the card's, for the simulator source and the tests
class CapSim {
public:
    void block(std::vector<uint8_t> &out, uint32_t ticks, bool cycles, bool lines);
private:
    void rec(std::vector<uint8_t> &o, uint32_t tag, uint64_t t, uint32_t a, uint32_t b, uint32_t c);
    void cycle(std::vector<uint8_t> &o, uint64_t t, int kind, uint32_t addr, uint16_t data, uint16_t len, uint32_t flags, bool cycles, bool lines);
    uint64_t t_ = 1000, nextTime_ = 0;
    uint32_t n_ = 0, seq_ = 0;
};

class CapEngine {
public:
    enum Source { Net, Usb, File, Sim };
    struct Setup {
        Source source = Net;
        uint8_t card[4] = {};                                // address of the card if known (0.0.0.0 = broadcast only)
        uint16_t port = 5015;
        std::filesystem::path file, record;                  // source file; raw recording (empty = none)
        bool cycles = true, lines = false;                   // simulator source only
        std::function<void(std::vector<uint8_t> &, uint32_t)> sim;   // simulator source: makes the records for this many ticks; empty = CapSim
    };
    explicit CapEngine(CapStore &s) : store(s) {}
    ~CapEngine() { stop(); }
    void start(const Setup &s);
    void stop();
    bool running() const { return run_; }
    std::string message();                                   // last error or state, "" = nothing to say
    CapStore &store;
    std::atomic<uint64_t> bytes{0}, datagrams{0}, netMissing{0}, recorded{0};
private:
    void say(const std::string &s) { std::lock_guard<std::mutex> g(mm_); msg_ = s; }
    void take(const uint8_t *p, size_t n);
    void loopNet();
    void loopUsb();
    void loopFile();
    void loopSim();
    Setup s_;
    std::thread th_;
    std::atomic<bool> run_{false}, quit_{false};
    std::ofstream rec_;
    std::mutex mm_;
    std::string msg_;
};
