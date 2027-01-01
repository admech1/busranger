// A made-up PC on the slot for BusScan: it starts, runs its BIOS, tests memory, writes to the screen, refreshes. Any slot line can be held low or
// high, or joined with another one, and the PC then goes wrong as a real one would. What comes out are the card's own records, taken from the
// line levels by the rules of fpga/rev15/isa_cycles.v and fpga/rev5/rev5_cap.v.
#pragma once
#include <cstdint>
#include <vector>

struct BusFault {
    enum Kind { Fine, Low, High, Short, NoClock, NoOscillator, Halts, Restarts, BadBit, Dead, LowByteOff,
                Local, PortsOnly, Kinds };                    // the last two are healthy: a BIOS that isn't on the slot, a PC that only uses ports
    Kind kind = Fine;
    int a = 0, b = 0;                                        // lines (bl::); BadBit: a = data line
};

class BusSim {
public:
    explicit BusSim(BusFault f = {}, bool wide = true, uint32_t seed = 1) : f_(f), wide_(wide), rnd_(seed ? seed : 1) {}
    void noPullUps() { floats_ = true; }                     // the data bus keeps its last level between cycles
    void restart() { again_ = true; }                        // the reset line for 200 ms, then the start
    void records(bool all) { if (all != all_ || !snap_) { all_ = all; snap_ = true; } }   // all lines, or only the slow ones
    void block(std::vector<uint8_t> &out, uint32_t ticks);   // 10 ns each
    uint32_t clk() const { return f_.kind == BusFault::NoClock ? 0 : wide_ ? 8000000 : 4772727; }
    uint32_t osc() const { return f_.kind == BusFault::NoOscillator ? 0 : 14318180; }
    static bool slow(int line);                              // in the mask of the slow lines

private:
    void put(int l, bool v) { v ? w_[l / 32] |= 1u << (l % 32) : w_[l / 32] &= ~(1u << (l % 32)); }
    void address(uint32_t a);
    void edge(uint64_t t);                                   // the wires now, through the fault: a record if one of the recorded lines changed
    void cycle(int kind, uint32_t addr, uint16_t data, bool word);
    void rec(uint32_t tag, uint64_t t, uint32_t a, uint32_t b, uint32_t c);
    bool wire(int l) const { return o_[l / 32] >> (l % 32) & 1; }
    void step();                                             // the PC's next cycle
    uint32_t next() { rnd_ ^= rnd_ << 13; rnd_ ^= rnd_ >> 17; rnd_ ^= rnd_ << 5; return rnd_; }
    static uint8_t rom(uint32_t a);
    void rest();
    BusFault f_;
    bool wide_, all_ = true, again_ = false, snap_ = true, broken_ = false, stopped_ = false, inReset_ = false, floats_ = false;
    uint32_t rnd_, w_[3] = {}, o_[3] = {}, seq_ = 0;
    uint64_t t_ = 1000, nextTime_ = 0, nextRef_ = 0, resetEnd_ = 0;
    uint32_t pc_ = 0, n_ = 0, ref_ = 0, lastD_ = 0, fetches_ = 0, was_ = 0;
    std::vector<uint8_t> *out_ = nullptr;
    // the card's cycle decoder
    bool act_ = false;
    uint64_t t0_ = 0;
    uint32_t dA_ = 0; int dK_ = 0; bool dS_ = false, dW_ = false, dE_ = false;
    std::vector<uint8_t> ram_;
};
