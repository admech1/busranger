// Finds motherboard bus faults in what the card records: lines held low or high, two lines shorted together, missing clocks, a PC that stops
// or restarts, and bytes that read back wrong. Listens only: the card drives nothing for it. No Qt here, so tests/test_busscan.cpp can use it.
// A line is only called faulty with a proof: something the PC must have put on that line. "It never moved" alone is not one.
#pragma once
#include <cstdint>
#include <vector>
#include "capture.h"

namespace bl {                                                // line numbers of the capture stream, PROTOCOL.md 6.2
enum { SA = 0, LA = 20, SD = 27, BALE = 43, AEN, IOR, IOW, SMEMR, SMEMW, MEMR, MEMW, SBHE, MEMCS16, IOCS16, IOCHRDY, OWS, IOCHCK, REFRESH, MASTER, TC, RESET,
       CLK, OSC, DRQ = 63, DACK = 70, IRQ = 77, COUNT = 88 };
}

class BusScan {
public:
    enum Slot { AutoSlot, Slot8, Slot16 };
    enum Severity { Fault, Suspect, Note };
    enum Code {
        StuckLow, StuckHigh,                                 // lines; proof
        Shorted,                                             // two lines
        DataSame,                                            // the low data byte never changes: a = its value, b = cycles
        NoClk, OddClk, NoOsc, OddOsc,                        // a = Hz
        ResetOn, NoRestart,
        NoCycles,                                            // nothing on the bus although it is not in reset
        Stopped,                                             // a = cycles after the restart, b = last address, c = CapKind of it
        RestartLoop,                                         // a = how often it started again
        LongWait,                                            // a = longest, us; b = address
        CheckSeen,                                           // IOCHCK# went low, a = how often
        NoRefresh,
        BadMemory,                                           // lines = data lines that differ, a = how often, b = first address, c = bytes checked
        BadRom,                                              // the same for a BIOS address read twice
        DroppedALot
    };
    enum Proof { NoProof, StartAddress, StartByte, RefreshCount, AllData, RestLevel, Partner, OtherLines };
    struct Finding { Code code; Severity sev; std::vector<int> lines; uint64_t a = 0, b = 0, c = 0; Proof proof = NoProof; };
    enum LineState : uint8_t { NotThere, Moves, OnlyLow, OnlyHigh, Bad, Doubt };   // OnlyLow, OnlyHigh: never moved, and that can be normal

    void clear();
    void full(bool on) { full_ = on; }                       // every line is recorded now, not only the slow ones
    void add(const CapStore &s, uint64_t &cyc, uint64_t &st);   // takes what is new since these numbers; hold s.m
    void cycle(const CapCycle &c);
    void state(const CapState &s);
    void setEnd(uint64_t t) { end_ = std::max(end_, t); }
    void setClocks(uint32_t clk, uint32_t osc) { clk_ = clk; osc_ = osc; clocks_ = true; }   // Hz, from BUS_VITALS
    void setRestart(bool asked) { asked_ = asked; }
    void setShort(uint64_t ticks) { rest_ = ticks; }         // lines at rest are judged after this long; 0.25 s if not set
    std::vector<Finding> evaluate(Slot slot);                // worst first; fills lines() and slot16()
    const LineState *lines() const { return ls_; }
    bool slot16() const { return s16_; }
    uint64_t cycles() const { return n_; }                   // without refresh and DMA
    uint64_t states() const { return ns_; }
    uint64_t lost() const { return lost_; }
    uint64_t refreshes() const { return nref_; }
    bool restarted() const { return fell_; }
    bool startSeen() const { return startSeen_; }            // the first read after reset was the one every PC does
    uint64_t checked() const { return ok_ + badMem_; }
private:
    bool never(int line, bool v) const;                      // not seen at this level, neither in cycles nor in line changes
    uint64_t seen(int line, bool v) const;
    bool full_ = false, asked_ = false, clocks_ = false, s16_ = false;
    uint32_t clk_ = 0, osc_ = 0;
    // levels
    uint64_t sHi_[96] = {}, ns_ = 0, laHi_[3] = {}, nd_ = 0, nw_ = 0, nr16_ = 0, nref_ = 0;
    struct Seen { uint32_t hi = 0, lo = 0; void add(uint32_t v) { hi |= v; lo |= ~v; } } a_, m_, d_, w_, r16_, r_;   // addresses, memory addresses, data, written high bytes, read high bytes, refresh
    // cycles
    uint64_t n_ = 0, io_ = 0, mem_ = 0, lost_ = 0, kinds_[8] = {};
    uint32_t vals_[8] = {}, refs_[8] = {}, hv_[8] = {}, hr_[8] = {}, low_[8] = {}, up_[128] = {};
    uint32_t aApart_[24] = {}, dApart_[8] = {}, wApart_[8] = {}, rApart_[16] = {};   // bit j of [i]: lines i and j were once different
    // neighbouring contacts, only while every line is recorded
    CapState last_{};
    bool have_ = false;
    uint64_t pairOff_[96] = {}, moved_[96] = {}, nf_ = 0;
    // the restart
    bool rose_ = false, fell_ = false, haveFirst_ = false, startSeen_ = false, wasReset_ = false, haveReset_ = false;
    uint64_t fellAt_ = 0, after_ = 0, afterReads_ = 0, lastAt_ = 0, end_ = 0, begin_ = UINT64_MAX, starts_ = 0, lastRise_ = 0;
    CapCycle first_{}, lastC_{};
    // the rest
    uint64_t rest_ = 25000000, waitMax_ = 0, checks_ = 0;
    uint32_t waitAt_ = 0;
    bool chk1_ = true;
    std::vector<int16_t> ram_, rom_;                         // what was last written or read there, -1 = not known
    uint64_t ok_ = 0, badMem_ = 0, badRom_ = 0, firstBadMem_ = 0, firstBadRom_ = 0, romOk_ = 0;
    uint8_t memBits_ = 0, romBits_ = 0;
    LineState ls_[96] = {};
};
