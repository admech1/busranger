#include "bussim.h"
#include "busscan.h"
#include <algorithm>

static void wr32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = uint8_t(v >> (8 * i)); }

bool BusSim::slow(int l)
{
    return l < bl::COUNT && l != bl::CLK && l != bl::OSC && ((l >= bl::SA + 17 && l < bl::SD) || l == bl::AEN || (l >= bl::MEMCS16));
}

uint8_t BusSim::rom(uint32_t a)
{
    static const uint8_t start[16] = {0xEA, 0x5B, 0xE0, 0x00, 0xF0, '0', '1', '/', '1', '5', '/', '8', '8', 0xFF, 0xFC, 0x5A};
    a &= 0xFFFF;
    if (a >= 0xFFF0) return start[a & 15];
    uint32_t h = a * 2654435761u;
    return uint8_t(h >> 24 ^ h >> 13);
}

void BusSim::rec(uint32_t tag, uint64_t t, uint32_t a, uint32_t b, uint32_t c)
{
    const size_t n = out_->size();
    out_->resize(n + 16);
    uint8_t *p = out_->data() + n;
    wr32(p, tag << 28 | uint32_t(t & 0xFFFFFFF)); wr32(p + 4, a); wr32(p + 8, b); wr32(p + 12, c);
}

void BusSim::rest()
{
    for (int l : {bl::IOR, bl::IOW, bl::SMEMR, bl::SMEMW, bl::MEMR, bl::MEMW, bl::SBHE, bl::MEMCS16, bl::IOCS16, bl::IOCHRDY, bl::OWS, bl::IOCHCK, bl::REFRESH, bl::MASTER}) put(l, true);
    for (int i = 0; i < 7; i++) put(bl::DACK + i, true);
    put(bl::AEN, false); put(bl::BALE, false);
    for (int i = 0; i < 16; i++) put(bl::SD + i, true);      // pull-ups
    put(88, true);
}

void BusSim::address(uint32_t a)
{
    for (int i = 0; i < 20; i++) put(bl::SA + i, a >> i & 1);
    for (int i = 0; i < 7; i++) put(bl::LA + i, wide_ && (a >> (17 + i) & 1));
}

void BusSim::edge(uint64_t t)
{
    uint32_t v[3] = {w_[0], w_[1], w_[2]};
    const auto get = [&](int l) { return v[l / 32] >> (l % 32) & 1; };
    const auto set = [&](int l, bool x) { x ? v[l / 32] |= 1u << (l % 32) : v[l / 32] &= ~(1u << (l % 32)); };
    if (f_.kind == BusFault::Low) set(f_.a, false);
    if (f_.kind == BusFault::High) set(f_.a, true);
    if (f_.kind == BusFault::Short) { const bool x = get(f_.a) && get(f_.b); set(f_.a, x); set(f_.b, x); }   // the low one wins
    if (f_.kind == BusFault::LowByteOff) for (int i = 0; i < 8; i++) set(bl::SD + i, true);
    bool ch = snap_;
    static const std::vector<uint32_t> mask = [] { std::vector<uint32_t> m(6); for (int l = 0; l < bl::COUNT; l++) { m[l / 32] |= 1u << (l % 32); if (slow(l)) m[3 + l / 32] |= 1u << (l % 32); } return m; }();
    for (int i = 0; i < 3; i++) ch |= ((v[i] ^ o_[i]) & mask[(all_ ? 0 : 3) + i]) != 0;
    for (int i = 0; i < 3; i++) o_[i] = v[i];
    if (ch) { rec(1, t, v[0], v[1], v[2]); snap_ = false; }
    // the decoder: a cycle lasts while any strobe is low
    const bool any = !wire(bl::IOR) || !wire(bl::IOW) || !wire(bl::SMEMR) || !wire(bl::SMEMW) || !wire(bl::MEMR) || !wire(bl::MEMW);
    if (any && !act_) {
        act_ = true; t0_ = t; dW_ = false;
        uint32_t a = 0;
        for (int i = 0; i < 20; i++) a |= uint32_t(wire(bl::SA + i)) << i;
        const bool m = !wire(bl::MEMR) || !wire(bl::MEMW);
        if (m) { a &= 0x1FFFF; for (int i = 0; i < 7; i++) a |= uint32_t(wire(bl::LA + i)) << (17 + i); }
        dS_ = wire(bl::SBHE); dE_ = wire(bl::AEN);
        if (!wire(bl::REFRESH)) dK_ = 6, a &= 0xFFFF;
        else if (!wire(bl::IOR) || !wire(bl::IOW)) dK_ = !wire(bl::IOW) ? 1 : 0, a &= 0xFFFF;
        else dK_ = !wire(bl::MEMW) || !wire(bl::SMEMW) ? 3 : 2;
        dA_ = a;
    }
    if (any) {
        lastD_ = 0;
        for (int i = 0; i < 16; i++) lastD_ |= uint32_t(wire(bl::SD + i)) << i;
        dW_ |= !wire(bl::IOCHRDY);
    }
    if (!any && act_) {
        act_ = false;
        const uint32_t fl = (dS_ ? 8u : 0) | (dE_ ? 4u : 0) | (wire(bl::OWS) ? 2u : 0) | (dW_ ? 1u : 0);
        rec(4, t0_, uint32_t(dK_) << 28 | fl << 24 | dA_, uint32_t(std::min<uint64_t>(t - t0_, 65535)) << 16 | lastD_, seq_++);
    }
}

void BusSim::cycle(int kind, uint32_t addr, uint16_t data, bool word)
{
    const int len = kind == 6 ? 25 : word ? 25 : 53;
    address(addr);
    put(bl::BALE, kind != 6); put(bl::SBHE, !word);
    if (kind == 6) { put(bl::REFRESH, false); put(bl::AEN, true); }
    if (kind == 1 || kind == 3) for (int i = 0; i < 16; i++) put(bl::SD + i, data >> i & 1);
    edge(t_);
    put(bl::BALE, false);
    edge(t_ + 6);
    const bool low = addr < 0x100000;
    const auto strobe = [&](bool v) {
        switch (kind) {
        case 0: put(bl::IOR, v); break;
        case 1: put(bl::IOW, v); break;
        case 3: if (wide_) put(bl::MEMW, v); if (low) put(bl::SMEMW, v); break;
        default: if (wide_) put(bl::MEMR, v); if (low) put(bl::SMEMR, v);
        }
    };
    strobe(false);
    edge(t_ + 9);
    if (kind == 0 || kind == 2) for (int i = 0; i < 16; i++) put(bl::SD + i, data >> i & 1);
    edge(t_ + 20);
    strobe(true);
    edge(t_ + 9 + uint64_t(len));
    if (!floats_) for (int i = 0; i < 16; i++) put(bl::SD + i, true);
    if (kind == 6) { put(bl::REFRESH, true); put(bl::AEN, false); }
    edge(t_ + 14 + uint64_t(len));
    t_ += uint64_t(len) + 30;
}

// The PC. Faults on address or data lines reach it too: it fetches wrong bytes, runs wild for a while and halts.
void BusSim::step()
{
    if (t_ >= nextRef_) { nextRef_ = std::max(nextRef_ + 1510, t_); if (!stopped_ || wide_) { cycle(6, ref_++ & 0xFFFF, 0xFFFF, false); return; } }
    if (stopped_ || f_.kind == BusFault::Dead) { t_ += 100; return; }
    const uint32_t top = wide_ ? 0xFF0000 : 0x0F0000;
    const auto readRom = [&](uint32_t a) {
        const bool w = wide_ && !(a & 1);
        uint16_t d = uint16_t(rom(a) | (w ? rom(a + 1) : 0xFF) << 8);
        if (f_.kind == BusFault::BadBit && next() % 50 == 0) d ^= uint16_t(1u << (f_.a - bl::SD));
        cycle(2, a, d, w);
        return w ? 2u : 1u;
    };
    if (f_.kind == BusFault::Local || f_.kind == BusFault::PortsOnly) {   // as on many later boards: BIOS and memory have a bus of their own
        const uint32_t r = next();
        n_++;
        if (n_ % 5) { t_ += 200; return; }
        static const uint16_t port[] = {0x60, 0x64, 0x61, 0x20, 0x21, 0x3DA, 0x3F4, 0x80, 0x40};
        if (f_.kind == BusFault::PortsOnly || n_ % 3) cycle((n_ / 5) & 1, port[r % 9], uint16_t(0xFF00 | (r >> 16 & 0x1D)), false);
        else if (n_ / 5 % 4) cycle(3, 0xB8000 + n_ / 5 * 2 % 4000, uint16_t(0x0720 + (r >> 20 & 63)), wide_);
        else cycle(2, 0xC0000 + ((n_ / 5) & 0x7FFF), wide_ && !((n_ / 5) & 1) ? uint16_t(rom(n_ / 5) | rom(n_ / 5 + 1) << 8) : uint16_t(0xFF00 | rom(n_ / 5)), wide_ && !((n_ / 5) & 1));
        return;
    }
    if (fetches_ < 6) {                                      // the jump at the start
        const uint32_t a = top + 0xFFF0 + fetches_;
        const uint8_t good = rom(a);
        fetches_ += readRom(a);
        if (dA_ != a || uint8_t(lastD_) != good) broken_ = true;   // the PC got the wrong byte or asked for the wrong one
        pc_ = 0xE05B; n_ = 0;
        if (!wire(bl::IOCHRDY) || !wire(bl::RESET) == false) stopped_ = true;
        return;
    }
    n_++;
    if (broken_) {                                           // wild: jumps about, then HLT
        if (n_ > 40 + rnd_ % 7) { stopped_ = true; return; }
        readRom(top + (next() & 0xFFFF));
        return;
    }
    if (f_.kind == BusFault::Halts && n_ > 9000) { stopped_ = true; return; }
    if (f_.kind == BusFault::Restarts && n_ > 30000) { again_ = true; return; }
    const uint32_t r = next();
    if (r % 97 == 0) { pc_ = r >> 8 & 0xFFFF; }
    switch (n_ % 16) {
    case 3: { static const uint16_t port[] = {0x80, 0x20, 0x21, 0x40, 0x43, 0x61, 0x3D4, 0x3D5, 0x70, 0xA0, 0x3F2}; cycle(1, port[(r >> 4) % 11], uint16_t(0xFF00 | (r >> 16 & 0xFF)), false); return; }
    case 7: { static const uint16_t port[] = {0x61, 0x64, 0x71, 0x3DA, 0x21, 0x3F4}; cycle(0, port[(r >> 4) % 6], uint16_t(0xFF00 | (r >> 16 & 0x7F)), false); return; }
    case 11: cycle(3, 0xB8000 + (n_ / 16 * 2 % 4000), uint16_t(0x0720 + (r >> 20 & 63)), wide_); return;
    case 13: case 14: case 15: {                             // memory test: write, then read it back
        if (ram_.empty()) ram_.resize(0xA0000);
        const uint32_t a = ((n_ / 16 * 514) % 0xA0000) & ~1u;
        if (n_ % 16 == 13) { ram_[a] = uint8_t(r >> 9); ram_[a + 1] = uint8_t(r >> 17); cycle(3, a, uint16_t(ram_[a] | ram_[a + 1] << 8), wide_); return; }
        if (n_ % 16 == 14 && wide_) return;
        uint16_t d = uint16_t(ram_[a] | (wide_ ? ram_[a + 1] : 0xFF) << 8);
        if (f_.kind == BusFault::BadBit && r % 40 == 0) d ^= uint16_t(1u << (f_.a - bl::SD));
        cycle(2, a, d, wide_);
        return;
    }
    default: pc_ += readRom((n_ < 2000 && wide_ ? 0xFF0000 : 0x0F0000) + (pc_ & 0xFFFF)); pc_ &= 0xFFFF;
    }
}

void BusSim::block(std::vector<uint8_t> &out, uint32_t ticks)
{
    out_ = &out;
    if (!nextTime_) { rest(); fetches_ = 6; n_ = 5000; if (f_.kind == BusFault::Low || f_.kind == BusFault::High || f_.kind == BusFault::Short) { broken_ = f_.a < bl::BALE; } }
    for (const uint64_t end = t_ + ticks; t_ < end;) {
        if (t_ >= nextTime_) { rec(2, t_, uint32_t(t_ >> 28), 0, 0x52455635u); nextTime_ = t_ + 1048576; }
        if (again_) {
            again_ = false; inReset_ = true; resetEnd_ = t_ + 20000000;
            put(bl::RESET, true); edge(t_);
        }
        if (inReset_) {
            t_ = std::min({resetEnd_, end, nextTime_});
            if (t_ < resetEnd_) continue;
            inReset_ = broken_ = stopped_ = false; fetches_ = 0;
            put(bl::RESET, false); edge(t_);
            if (wire(bl::RESET) || !wire(bl::IOCHRDY) || !clk()) stopped_ = true;
            t_ += 500;
        }
        step();
    }
}
