#include "busscan.h"
#include <algorithm>
#include <cstring>

// Limits: Claude's picks, TO CHECK on real motherboards.
static const uint64_t kFewData = 40, kManyData = 256, kRefresh = 512, kStop = 100000000;   // kStop: 1 s in 10 ns ticks
static void apart(uint32_t *w, uint32_t v, int n) { for (int i = 0; i < n; i++) w[i] |= v >> i & 1 ? ~v : v; }
static int bits(const uint32_t *w, int n) { int c = 0; for (int i = 0; i < n; i++) for (uint32_t v = w[i]; v; v &= v - 1) c++; return c; }

// Contacts beside each other that are not both address or both data lines (those have rules of their own)
static const int kBeside[][2] = {
    {bl::IOCHRDY, bl::SD}, {bl::IOCHRDY, bl::AEN}, {bl::AEN, bl::SA + 19}, {bl::SMEMW, bl::SMEMR}, {bl::SMEMR, bl::IOW}, {bl::IOW, bl::IOR}, {bl::IOR, bl::DACK + 3},
    {bl::DACK + 3, bl::DRQ + 3}, {bl::DRQ + 3, bl::DACK + 1}, {bl::DACK + 1, bl::DRQ + 1}, {bl::DRQ + 1, bl::REFRESH}, {bl::DACK + 2, bl::TC}, {bl::TC, bl::BALE},
    {bl::SBHE, bl::LA + 6}, {bl::LA, bl::MEMR}, {bl::MEMR, bl::MEMW}, {bl::MEMW, bl::SD + 8}, {bl::MEMCS16, bl::IOCS16}};

void BusScan::clear() { *this = BusScan(); }

void BusScan::add(const CapStore &s, uint64_t &cyc, uint64_t &st)
{
    if (cyc < s.cyc.begin()) { lost_ += s.cyc.begin() - cyc; cyc = s.cyc.begin(); std::fill(ram_.begin(), ram_.end(), int16_t(-1)); }
    if (st < s.st.begin()) { lost_ += s.st.begin() - st; st = s.st.begin(); have_ = false; }
    while (cyc < s.cyc.end() || st < s.st.end()) {           // in the order of time
        const bool c = st >= s.st.end() || (cyc < s.cyc.end() && s.cyc.at(cyc).t < s.st.at(st).t);
        if (c) cycle(s.cyc.at(cyc++)); else state(s.st.at(st++));
    }
    setEnd(s.now());
}

void BusScan::state(const CapState &s)
{
    ns_++;
    begin_ = std::min(begin_, s.t);
    end_ = std::max(end_, s.t);
    for (int w = 0; w < 3; w++) for (uint32_t v = s.l[w], i = 0; i < 32; i++) sHi_[w * 32 + int(i)] += v >> i & 1;
    const bool r = s.bit(bl::RESET);
    if (haveReset_ && r && !wasReset_) { rose_ = true; if (s.t - lastRise_ > 1000000 || !lastRise_) starts_++; lastRise_ = s.t; }   // bounces within 10 ms are one
    if (haveReset_ && !r && wasReset_) { fell_ = true; fellAt_ = s.t; haveFirst_ = false; after_ = afterReads_ = 0; }
    wasReset_ = r; haveReset_ = true;
    const bool k = s.bit(bl::IOCHCK);
    if (!k && chk1_ && ns_ > 1) checks_++;
    chk1_ = k;
    if (have_ && full_) {
        nf_++;
        const bool lasted = s.t - last_.t >= 5;              // 50 ns: two shorted lines may switch a little apart
        for (size_t p = 0; p < std::size(kBeside); p++) if (lasted && last_.bit(kBeside[p][0]) != last_.bit(kBeside[p][1])) pairOff_[p]++;
        for (int w = 0; w < 3; w++) for (uint32_t v = s.l[w] ^ last_.l[w], i = 0; v; v >>= 1, i++) moved_[w * 32 + int(i)] += v & 1;
    }
    last_ = s;
    have_ = full_;
}

void BusScan::cycle(const CapCycle &c)
{
    if (c.kind == CK_LOST) { lost_ += c.addr; have_ = false; std::fill(ram_.begin(), ram_.end(), int16_t(-1)); return; }
    begin_ = std::min(begin_, c.t);
    end_ = std::max(end_, c.t);
    kinds_[c.kind]++;
    if (c.kind == CK_REFRESH) {
        nref_++;
        refs_[(c.addr & 0xFF) / 32] |= 1u << (c.addr % 32);
        r_.add(c.addr); apart(rApart_, c.addr, 16);
        return;
    }
    const bool rd = c.kind == CK_IOR || c.kind == CK_MEMR, mem = c.kind == CK_MEMR || c.kind == CK_MEMW;
    if (c.kind == CK_DMA_TO_MEM || c.kind == CK_MEM_TO_DMA) {
        if (c.kind == CK_DMA_TO_MEM && !ram_.empty() && (c.addr & 0xFFFFFE) < ram_.size()) ram_[c.addr] = ram_[c.addr ^ 1] = -1;
        return;
    }
    n_++;
    lastC_ = c; lastAt_ = c.t;
    (mem ? mem_ : io_)++;
    if (c.flags & CF_WAIT && c.ticks > waitMax_) { waitMax_ = c.ticks; waitAt_ = c.addr; }
    a_.add(c.addr);
    low_[(c.addr & 0xFF) / 32] |= 1u << (c.addr % 32);
    if (mem) {
        m_.add(c.addr); apart(aApart_, c.addr, 24);
        for (int k = 0; k < 3; k++) laHi_[k] += c.addr >> (17 + k) & 1;
        up_[(c.addr >> 8 & 0xFFF) / 32] |= 1u << (c.addr >> 8 & 31);
    } else apart(aApart_, c.addr, 8);
    // the low byte is sure when the PC moves 8 bits, or 16 from an even address
    const uint8_t lo = uint8_t(c.data), hi = uint8_t(c.data >> 8);
    const bool narrow = c.flags & CF_SBHE_N, sure = narrow || !(c.addr & 1);
    if (sure) {
        nd_++;                                               // ports often have bits that never change, so only bytes from memory count as proof
        if (c.kind == CK_MEMR) vals_[lo / 32] |= 1u << (lo % 32);
        d_.add(lo); apart(dApart_, lo, 8);
    }
    if (!rd && !narrow) {                                    // only when writing 16 bits is it sure who drives SD8-15
        nw_++;
        hv_[hi / 32] |= 1u << (hi % 32);
        w_.add(hi); apart(wApart_, hi, 8);
    }
    if (c.kind == CK_MEMR && !narrow && !(c.addr & 1)) { nr16_++; hr_[hi / 32] |= 1u << (hi % 32); r16_.add(hi); }
    if (fell_ && c.t >= fellAt_) {
        after_++;
        if (c.kind == CK_MEMR) {
            afterReads_++;
            if (!haveFirst_) { first_ = c; haveFirst_ = true; }
        }
    }
    // read back: main memory below 640 KB, and the BIOS, whose bytes never change
    if (mem) {
        if (ram_.empty()) { ram_.assign(0xA0000, -1); rom_.assign(0x10000, -1); }
        const uint32_t a = c.addr & 0xFFFFF;
        const bool low1M = c.addr < 0x100000 || c.addr >= 0xFF0000;
        if (!rd) {
            if (c.addr < ram_.size()) { ram_[a] = sure ? lo : -1; if (!narrow) ram_[a | 1] = -1; }
            if (low1M && a >= 0xF0000) { rom_[a & 0xFFFF] = -2; rom_[(a & 0xFFFF) ^ 1] = -2; }   // shadow memory: leave it alone
        } else if (sure) {
            if (c.addr < ram_.size()) {
                const int16_t w = ram_[a];
                if (w >= 0) { if (w == lo) ok_++; else { if (!badMem_++) firstBadMem_ = c.addr; memBits_ |= uint8_t(w ^ lo); } }
                ram_[a] = w >= 0 && w != lo ? w : lo;
            } else if (low1M && a >= 0xF0000) {
                int16_t &w = rom_[a & 0xFFFF];
                if (w >= 0) { if (w == lo) romOk_++; else { if (!badRom_++) firstBadRom_ = a; romBits_ |= uint8_t(w ^ lo); } }
                else if (w == -1) w = lo;
            }
        }
    }
}

uint64_t BusScan::seen(int l, bool v) const
{
    uint64_t n = v ? sHi_[l] : ns_ - sHi_[l];
    if (n * 20000 <= ns_) n = 0;                             // a few spikes among many samples
    const auto cyc = [&](const Seen &x, int bit) { n += (v ? x.hi : x.lo) >> bit & 1; };
    if (l < bl::LA) {
        if (l < 16) { cyc(a_, l); cyc(r_, l); }
        else if (l == 16 || !s16_) cyc(m_, l);
    } else if (l < bl::SD) { if (s16_) cyc(m_, l - bl::LA + 17); }
    else if (l < bl::SD + 8) cyc(d_, l - bl::SD);
    else if (l < bl::SD + 16) { cyc(w_, l - bl::SD - 8); cyc(r16_, l - bl::SD - 8); }
    return n;
}
bool BusScan::never(int l, bool v) const { return !seen(l, v); }

std::vector<BusScan::Finding> BusScan::evaluate(Slot slot)
{
    std::vector<Finding> f;
    s16_ = slot == Slot16 || (slot == AutoSlot && (sHi_[bl::MEMR] < ns_ || sHi_[bl::MEMW] < ns_));
    int known[96];                                           // per line: 0 nothing found, 1 bad, 2 doubt
    std::memset(known, 0, sizeof known);
    const auto stuck = [&](int l, bool high, Severity sv, Proof p) {
        if (known[l]) return;
        known[l] = sv == Fault ? 1 : 2;                      // 1 bad, 2 doubt
        for (auto &x : f) if (x.code == (high ? StuckHigh : StuckLow) && x.sev == sv && x.proof == p) { x.lines.push_back(l); return; }
        f.push_back({high ? StuckHigh : StuckLow, sv, {l}, 0, 0, 0, p});
    };
    const auto put = [&](Code c, Severity sv, uint64_t a = 0, uint64_t b = 0, uint64_t c2 = 0, std::vector<int> l = {}, Proof p = NoProof) { f.push_back({c, sv, std::move(l), a, b, c2, p}); };
    const uint64_t span = end_ > begin_ ? end_ - begin_ : 0;
    const bool resetOn = ns_ && never(bl::RESET, false);
    const bool sees = ns_ > 0;

    // ---- clocks and reset
    if (clocks_) {
        if (!clk_) put(NoClk, Fault); else if (clk_ < 4000000 || clk_ > 13000000) put(OddClk, Suspect, clk_);
        if (!osc_) put(NoOsc, Fault); else if (osc_ < 14175000 || osc_ > 14460000) put(OddOsc, Suspect, osc_);
    }
    if (resetOn) { put(ResetOn, Fault); known[bl::RESET] = 1; }
    else if (asked_ && !rose_ && sees) put(NoRestart, Note);

    // ---- lines that rest high: they can't be low all the time
    if (sees && span > rest_) {
        static const int rest[] = {bl::IOCHRDY, bl::IOCHCK, bl::OWS, bl::REFRESH, bl::IOR, bl::IOW, bl::SMEMR, bl::SMEMW, bl::DACK + 1, bl::DACK + 2, bl::DACK + 3};
        static const int rest16[] = {bl::MEMCS16, bl::IOCS16, bl::MASTER, bl::MEMR, bl::MEMW, bl::DACK, bl::DACK + 4, bl::DACK + 5, bl::DACK + 6};
        for (int l : rest) if (never(l, true)) stuck(l, false, Fault, RestLevel);
        if (s16_) for (int l : rest16) if (never(l, true)) stuck(l, false, Fault, RestLevel);
        if (never(bl::TC, false)) stuck(bl::TC, true, Fault, RestLevel);
        if (n_ > 1000 && never(bl::AEN, false)) stuck(bl::AEN, true, Fault, RestLevel);
        for (int k = 0; k < 7; k++) {                        // a request nobody answers
            if (!s16_ && (k == 0 || k > 3)) continue;
            if (never(bl::DRQ + k, false) && never(bl::DACK + k, false)) stuck(bl::DRQ + k, true, k == 0 || k > 3 ? Suspect : Note, RestLevel);   // DRQ0 and 5-7 have pull-downs on the card, 1-3 may just float
        }
    }
    if (nf_ > 1000 && n_ > 1000) {
        if (never(bl::BALE, true)) stuck(bl::BALE, false, Fault, OtherLines);
        else if (never(bl::BALE, false)) stuck(bl::BALE, true, Fault, OtherLines);
    }

    // ---- the first read after reset: every PC starts at the last 16 bytes of its address room, and nearly every BIOS begins there with the byte EAh
    startSeen_ = false;
    int startBits = 0;                                       // address lines that were wrong there
    if (haveFirst_) {
        const auto wrong = [&](uint32_t want, uint32_t mask) { int n = 0; for (uint32_t v = (first_.addr ^ want) & mask; v; v &= v - 1) n++; return n; };
        const uint32_t mask = s16_ ? 0xFFFFFF : 0xFFFFF;
        const int full = wrong(0xFFFFF0, mask), low = wrong(0x0FFFF0, mask);
        const uint32_t want = full <= low ? 0xFFFFF0 : 0x0FFFF0;
        startBits = std::min(full, low);
        if (startBits <= 3) {
            startSeen_ = true;
            for (int b = 0; b < (s16_ ? 24 : 20); b++) {
                if (!((first_.addr ^ want) >> b & 1)) continue;
                const int l = s16_ && b >= 17 ? bl::LA + b - 17 : bl::SA + b;
                const bool wantHigh = want >> b & 1;
                if (never(l, wantHigh)) stuck(l, !wantHigh, Fault, StartAddress);
            }
        }
    }

    // It then reads on from there: five bytes for the jump. The byte at the start must have been right, or it may do anything.
    const bool byte0 = startSeen_ && startBits == 0;
    const uint8_t b0 = uint8_t(first_.data);
    if (byte0 && b0 == 0xEA && afterReads_ >= 8)
        for (int b = s16_ ? 1 : 0; b < 3; b++) if (never(b, true)) stuck(b, false, Fault, StartAddress);

    // ---- refresh counts SA0-SA7 up through all values
    const int rows = bits(refs_, 8);
    if (nref_ >= kRefresh) for (int b = 0; b < 8; b++) {
        if (b == 7 && io_ < 100) break;                      // some boards only count to 127
        if (rows >= 32) { if (never(b, true)) stuck(b, false, Fault, RefreshCount); else if (never(b, false)) stuck(b, true, Fault, RefreshCount); }
    }
    const int lows = bits(low_, 8);                          // no refresh: only a suspicion, from the PC's own addresses
    if (n_ >= kFewData && lows >= 16) for (int b = 0; b < 8; b++) {
        if (never(b, true)) stuck(b, false, Suspect, OtherLines); else if (never(b, false)) stuck(b, true, Suspect, OtherLines);
    }
    // SA17-19 carry the same address as LA17-19
    if (s16_ && ns_ > 1000) for (int k = 0; k < 3; k++) {
        const uint64_t hi = laHi_[k], lo = mem_ - hi;
        if (hi > 100 && never(bl::SA + 17 + k, true)) stuck(bl::SA + 17 + k, false, Fault, Partner);
        else if (lo > 100 && never(bl::SA + 17 + k, false)) stuck(bl::SA + 17 + k, true, Fault, Partner);
    }
    if (s16_ && mem_ > 1000) for (int k = 0; k < 7; k++) {
        if (!never(bl::LA + k, false)) continue;
        // LA17-19: the same address on SA17-19 went low. LA20-23: SMEMR# and SMEMW# only come below 1 MB, where these four are low
        const bool sure = k < 3 ? seen(bl::SA + 17 + k, false) > 100 : seen(bl::SMEMR, false) + seen(bl::SMEMW, false) > 100;
        if (sure) stuck(bl::LA + k, true, Fault, Partner);
    }
    // the other address lines: only a suspicion, from what the lines around them did
    const int pages = bits(up_, 128);
    if (mem_ > 2000 && pages >= 256) for (int b = 8; b < 20; b++) {
        if (s16_ && b >= 17) break;
        const auto both = [&](int x) { return seen(x, true) && seen(x, false); };
        if (!both(b - 1) || (b < 19 && !both(b + 1))) continue;
        if (never(b, true)) stuck(b, false, Suspect, OtherLines); else if (never(b, false)) stuck(b, true, Suspect, OtherLines);
    }

    // ---- data
    const int vals = bits(vals_, 8), hvals = bits(hv_, 8);
    if (nd_ >= kManyData && kinds_[CK_MEMR] >= kFewData && vals == 1) {
        int v = 0;
        while (!(vals_[v / 32] >> (v % 32) & 1)) v++;
        bool same = true;
        for (int b = 0; b < 8; b++) same &= never(bl::SD + b, !(v >> b & 1));
        if (same) { std::vector<int> l; for (int b = 0; b < 8; b++) { l.push_back(bl::SD + b); known[bl::SD + b] = 1; } put(DataSame, Fault, uint64_t(v), nd_, 0, l); }
    }
    uint8_t wrongByte = byte0 ? uint8_t(b0 ^ 0xEA) : uint8_t(0);
    for (int b = 0; b < 8; b++) {
        const int l = bl::SD + b;
        const bool nh = nd_ && never(l, true), nl = nd_ && never(l, false);
        if (known[l] || (!nh && !nl)) continue;
        const bool alone = wrongByte && [&] { for (int k = 0; k < 8; k++) if (wrongByte >> k & 1 && !(never(bl::SD + k, true) || never(bl::SD + k, false))) return false; return true; }();
        if (vals >= 32 && nd_ >= kManyData) stuck(l, nl, Fault, AllData);
        else if (alone && wrongByte >> b & 1 && nd_ >= 16) stuck(l, nl, Fault, StartByte);
        else if (vals >= 8 && nd_ >= kFewData) stuck(l, nl, Suspect, AllData);
    }
    if (s16_ && nw_ >= kManyData && hvals >= 32) for (int b = 0; b < 8; b++) {
        const int l = bl::SD + 8 + b;
        if (never(l, true)) stuck(l, false, Fault, AllData); else if (never(l, false)) stuck(l, true, Fault, AllData);
    }
    if (s16_ && nr16_ + nw_ >= 16 && std::max(bits(hr_, 8), hvals) >= 12) for (int b = 0; b < 8; b++) {
        const int l = bl::SD + 8 + b;
        if (never(l, true)) stuck(l, false, Suspect, AllData); else if (never(l, false)) stuck(l, true, Suspect, AllData);
    }

    // ---- strobes that never come
    if (n_ > 1000 && nf_ > 1000) {
        if (kinds_[CK_IOW] == 0 && mem_ > 1000 && never(bl::IOW, false)) stuck(bl::IOW, true, Suspect, OtherLines);
        if (kinds_[CK_IOR] == 0 && mem_ > 1000 && never(bl::IOR, false)) stuck(bl::IOR, true, Suspect, OtherLines);
        if (kinds_[CK_MEMR] == 0 && kinds_[CK_IOW] + kinds_[CK_MEMW] > 1000) { if (never(bl::SMEMR, false)) stuck(bl::SMEMR, true, Suspect, OtherLines); if (s16_ && never(bl::MEMR, false)) stuck(bl::MEMR, true, Suspect, OtherLines); }
        // a read or write below 1 MB comes on both strobes of a 16-bit slot
        if (s16_ && kinds_[CK_MEMR] > 1000 && !(seen(bl::LA + 3, true) || seen(bl::LA + 4, true) || seen(bl::LA + 5, true) || seen(bl::LA + 6, true))) {
            if (never(bl::SMEMR, false) && seen(bl::MEMR, false) > 50) stuck(bl::SMEMR, true, Fault, Partner);
        }
        if (slot == Slot16 && never(bl::MEMR, false) && kinds_[CK_MEMR] > 1000 && seen(bl::SMEMR, false) > 50) stuck(bl::MEMR, true, Fault, Partner);
        if (slot == Slot16 && never(bl::MEMW, false) && kinds_[CK_MEMW] > 1000 && seen(bl::SMEMW, false) > 50) stuck(bl::MEMW, true, Fault, Partner);
    }

    // ---- two lines that are always the same
    const auto alive = [&](int l) { return !known[l] && seen(l, true) && seen(l, false); };
    const auto pair = [&](int x, int y, Severity sv, Proof p) { put(Shorted, sv, 0, 0, 0, {x, y}, p); known[x] = known[y] = sv == Fault ? 1 : 2; };
    if (nref_ >= kRefresh && rows >= 32) for (int i = 0; i < 8; i++) for (int j = i + 1; j < 8; j++)
        if (!(rApart_[i] >> j & 1) && !(aApart_[i] >> j & 1) && alive(i) && alive(j)) pair(i, j, Fault, RefreshCount);
    if (n_ >= kFewData && lows >= 16) for (int i = 0; i < 8; i++) for (int j = i + 1; j < 8; j++)
        if (!(aApart_[i] >> j & 1) && !(rApart_[i] >> j & 1) && alive(i) && alive(j)) pair(i, j, Suspect, OtherLines);
    if (mem_ > 5000 && pages >= 256) for (int i = 8; i < 16; i++) for (int j = i + 1; j < 16; j++)
        if (!(aApart_[i] >> j & 1) && alive(i) && alive(j)) pair(i, j, Suspect, OtherLines);
    if (nd_ >= kFewData) for (int i = 0; i < 8; i++) for (int j = i + 1; j < 8; j++) {
        const auto both = [&](int k) { return d_.hi & d_.lo & 1u << k; };
        if (!both(i) || !both(j) || dApart_[i] >> j & 1 || !alive(bl::SD + i) || !alive(bl::SD + j)) continue;
        const bool start = wrongByte && !(wrongByte & ~(1 << i | 1 << j));
        if ((vals >= 48 && nd_ >= kManyData) || start) pair(bl::SD + i, bl::SD + j, Fault, start ? StartByte : AllData);
        else if (vals >= 16) pair(bl::SD + i, bl::SD + j, Suspect, AllData);
    }
    if (s16_ && nw_ >= kManyData && hvals >= 48) for (int i = 0; i < 8; i++) for (int j = i + 1; j < 8; j++)
        if (!(wApart_[i] >> j & 1) && w_.hi & w_.lo & 1u << i && w_.hi & w_.lo & 1u << j && alive(bl::SD + 8 + i) && alive(bl::SD + 8 + j)) pair(bl::SD + 8 + i, bl::SD + 8 + j, Fault, AllData);
    if (nf_ > 1000) for (size_t p = 0; p < std::size(kBeside); p++) {
        const int x = kBeside[p][0], y = kBeside[p][1];
        const auto far = [](int l) { return (l >= bl::LA && l < bl::SD) || (l >= bl::SD + 8 && l < bl::SD + 16) || (l >= bl::MEMR && l <= bl::IOCS16); };
        if (!s16_ && (far(x) || far(y))) continue;
        if (!pairOff_[p] && moved_[x] >= 50 && moved_[y] >= 50 && alive(x) && alive(y)) pair(x, y, Fault, OtherLines);
    }

    // ---- does the PC run
    if (sees && !resetOn && span > kStop) {
        if (!n_) put(NoCycles, Suspect, nref_);
        else if (fell_ && end_ > lastAt_ + kStop && end_ > fellAt_ + 2 * kStop) put(Stopped, Suspect, after_, lastC_.addr, lastC_.kind);
        else if (!fell_ && end_ > lastAt_ + kStop) put(Stopped, Note, 0, lastC_.addr, lastC_.kind);
        if (starts_ >= 3) put(RestartLoop, Suspect, starts_ - 1);
        if (n_ > 20000 && !nref_ && never(bl::REFRESH, false)) put(NoRefresh, s16_ ? Note : Suspect);   // many later boards refresh without telling the slot
    }
    if (waitMax_ > 1500) put(LongWait, Suspect, waitMax_ / 100, waitAt_);
    if (checks_ && seen(bl::IOCHCK, true)) put(CheckSeen, Suspect, checks_);

    // ---- bytes that came back wrong
    const auto dlines = [](uint8_t v) { std::vector<int> l; for (int b = 0; b < 8; b++) if (v >> b & 1) l.push_back(bl::SD + b); return l; };
    for (int l = 0; l < bl::SD + 8; l++) if (known[l]) badMem_ = badRom_ = 0;   // only what follows from the line that was found
    if (badMem_ && ok_ + badMem_ >= 256) put(BadMemory, badMem_ * 1000 > ok_ + badMem_ ? Suspect : Note, badMem_, firstBadMem_, ok_ + badMem_, dlines(memBits_));
    if (badRom_ && romOk_ + badRom_ >= 256) put(BadRom, Suspect, badRom_, firstBadRom_, romOk_ + badRom_, dlines(romBits_));
    if (lost_ > n_ + ns_) put(DroppedALot, Note, lost_);

    // ---- every line for the picture of the slot
    for (int l = 0; l < 96; l++) {
        const bool wide = (l >= bl::LA && l < bl::SD) || (l >= bl::SD + 8 && l < bl::SD + 16) || (l >= bl::MEMR && l <= bl::IOCS16) || l == bl::MASTER || l == bl::DRQ || (l > bl::DRQ + 3 && l < bl::DACK) ||
                          l == bl::DACK || (l > bl::DACK + 3 && l < bl::IRQ) || (l >= bl::IRQ + 6 && l < bl::COUNT);
        if (l >= bl::COUNT || (wide && !s16_) || (!ns_ && !n_)) ls_[l] = NotThere;
        else if (l == bl::CLK || l == bl::OSC) ls_[l] = !clocks_ ? NotThere : (l == bl::CLK ? clk_ : osc_) ? Moves : Bad;
        else if (known[l]) ls_[l] = known[l] == 1 ? Bad : Doubt;
        else ls_[l] = seen(l, true) && seen(l, false) ? Moves : seen(l, true) ? OnlyHigh : seen(l, false) ? OnlyLow : NotThere;
    }
    std::stable_sort(f.begin(), f.end(), [](const Finding &x, const Finding &y) { return x.sev < y.sev; });
    return f;
}
