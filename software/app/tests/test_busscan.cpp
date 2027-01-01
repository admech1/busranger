// BusScan against made-up PCs with every fault it knows, in an 8-bit and a 16-bit slot, and healthy ones that must stay without a fault.
// test_busscan FILE [8|16 [FILE2 [FILE3]]]: the verdict on a recording (raw records, e.g. from the gateware simulation). FILE and FILE3 with every line,
// FILE2 with the slow lines only, as the panel does it.
#include "../src/busscan.h"
#include "../src/bussim.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

static int bad = 0, at = 0, part = 0, parts = 1;             // BUSSCAN_PART=0 BUSSCAN_PARTS=4: every fourth case, to run several at the same time
static bool mine() { return at++ % parts == part; }
static const char *const kCode[] = {"StuckLow", "StuckHigh", "Shorted", "DataSame", "NoClk", "OddClk", "NoOsc", "OddOsc", "ResetOn", "NoRestart", "NoCycles", "Stopped", "RestartLoop", "LongWait", "CheckSeen",
                                    "NoRefresh", "BadMemory", "BadRom", "DroppedALot"};
static const char *const kSev[] = {"FAULT", "suspect", "note"};
using F = std::vector<BusScan::Finding>;

static std::string show(const F &f)
{
    std::string s;
    for (const auto &x : f) {
        s += std::string(" [") + kSev[x.sev] + " " + kCode[x.code];
        for (int l : x.lines) s += std::string(" ") + kCapLine[l];
        s += " p" + std::to_string(x.proof) + " a" + std::to_string(x.a) + "]";
    }
    return s.empty() ? " nothing" : s;
}

static F run(BusFault f, bool wide, bool restart, BusScan &sc, uint32_t seed = 1, BusScan::Slot slot = BusScan::AutoSlot)
{
    BusSim sim(f, wide, seed);
    if (seed % 2 == 0) sim.noPullUps();
    CapStore st(1 << 20, 1 << 20);
    uint64_t c = 0, s = 0;
    const auto go = [&](bool all, int ms) {
        sim.records(all); sc.full(all);
        for (; ms > 0; ms -= 20) { std::vector<uint8_t> b; sim.block(b, 2000000); st.feed(b.data(), b.size()); sc.add(st, c, s); }
    };
    go(true, 100);
    sc.setRestart(restart);
    if (restart) sim.restart();
    go(false, restart ? 2600 : 1200);
    go(true, 200);
    sc.setClocks(sim.clk(), sim.osc());
    return sc.evaluate(slot);
}

static void expect(const char *what, BusFault f, bool wide, bool restart, BusScan::Code code, std::vector<int> lines, bool only = true, BusScan::Slot slot = BusScan::AutoSlot)
{
    if (!mine()) return;
    BusScan sc;
    const F r = run(f, wide, restart, sc, 1, slot);
    bool hit = false, wrong = false;
    for (const auto &x : r) {
        if (x.code == code && x.lines == lines) hit = true;
        else if (x.sev == BusScan::Fault) wrong = true;
    }
    const bool ok = hit && !(only && wrong);
    if (!ok) bad++;
    std::printf("%s %s %s%s:%s\n", ok ? "ok  " : "FAIL", what, wide ? "16-bit" : "8-bit", restart ? "" : ", no restart", show(r).c_str());
}

int main(int argc, char **argv)
{
    using B = BusFault;
    if (const char *e = std::getenv("BUSSCAN_PART")) part = std::atoi(e);
    if (const char *e = std::getenv("BUSSCAN_PARTS")) parts = std::max(1, std::atoi(e));
    if (argc > 1) {
        CapStore st(1 << 21, 1 << 21);
        BusScan sc;
        sc.setShort(10000);                                  // a simulated moment, not seconds
        uint64_t c = 0, s = 0;
        for (int k = 1; k < argc; k += k == 1 ? 2 : 1) {
            std::ifstream i(argv[k], std::ios::binary);
            const std::vector<char> d((std::istreambuf_iterator<char>(i)), {});
            sc.full(k != 3);
            st.feed(reinterpret_cast<const uint8_t *>(d.data()), d.size());
            sc.add(st, c, s);
        }
        std::printf("%llu cycles, %llu states, %llu lost, start seen %d:%s\n", (unsigned long long)sc.cycles(), (unsigned long long)sc.states(), (unsigned long long)sc.lost(), sc.startSeen(),
                    show(sc.evaluate(argc > 2 ? atoi(argv[2]) == 8 ? BusScan::Slot8 : BusScan::Slot16 : BusScan::AutoSlot)).c_str());
        return 0;
    }
    for (int w = 0; w < 2; w++) for (int r = 0; r < 2; r++) for (uint32_t seed = 1; seed < 7; seed++) {
        if (!mine()) continue;
        BusScan sc;
        const F f = run({}, w, r, sc, seed);
        const bool ok = f.empty() && sc.slot16() == bool(w) && sc.startSeen() == bool(r);
        bad += !ok;
        std::printf("%s healthy %s, restart %d:%s\n", ok ? "ok  " : "FAIL", w ? "16-bit" : "8-bit", r, show(f).c_str());
    }
    for (int k : {int(B::Local), int(B::PortsOnly)}) for (int w = 0; w < 2; w++) for (int r = 0; r < 2; r++) for (uint32_t seed = 1; seed < 5; seed++) {
        if (!mine()) continue;
        BusScan sc;
        const F f = run({B::Kind(k)}, w, r, sc, seed);
        bool ok = !sc.startSeen();
        for (const auto &x : f) ok &= x.sev == BusScan::Note;
        bad += !ok;
        std::printf("%s healthy, %s, %s, restart %d:%s\n", ok ? "ok  " : "FAIL", k == B::Local ? "own BIOS bus" : "ports only", w ? "16-bit" : "8-bit", r, show(f).c_str());
    }
    for (int w = 0; w < 2; w++) {
        for (int l = 0; l < (w ? 27 : 20); l++) {
            // SA0-3 are low at the first address, the others high
            expect("stuck low", {B::Low, l}, w, true, BusScan::StuckLow, {l});
            expect("stuck high", {B::High, l}, w, true, BusScan::StuckHigh, {l});
        }
        for (int l = bl::SD; l < bl::SD + 8; l++) { expect("stuck low", {B::Low, l}, w, true, BusScan::StuckLow, {l}); expect("stuck high", {B::High, l}, w, true, BusScan::StuckHigh, {l}); }
        for (int l = 0; l < 7; l++) expect("short", {B::Short, bl::SD + l, bl::SD + l + 1}, w, true, BusScan::Shorted, {bl::SD + l, bl::SD + l + 1});
        for (int l = 0; l < 7; l++) expect("short", {B::Short, l, l + 1}, w, true, BusScan::Shorted, {l, l + 1});
        for (int l : {int(bl::IOCHRDY), int(bl::IOCHCK), int(bl::REFRESH), int(bl::OWS), int(bl::DACK + 2), int(bl::IOR), int(bl::SMEMR)}) expect("held low", {B::Low, l}, w, true, BusScan::StuckLow, {l});
        expect("reset", {B::High, bl::RESET}, w, true, BusScan::ResetOn, {});
        expect("no clock", {B::NoClock}, w, true, BusScan::NoClk, {});
        expect("no 14 MHz", {B::NoOscillator}, w, true, BusScan::NoOsc, {});
        expect("halts", {B::Halts}, w, true, BusScan::Stopped, {});
        expect("restarts", {B::Restarts}, w, true, BusScan::RestartLoop, {});
        expect("dead", {B::Dead}, w, true, BusScan::NoCycles, {});
        expect("bad bit", {B::BadBit, bl::SD + 5}, w, true, BusScan::BadMemory, {bl::SD + 5});
        expect("bad bit", {B::BadBit, bl::SD + 5}, w, true, BusScan::BadRom, {bl::SD + 5});
        { std::vector<int> l; for (int i = 0; i < 8; i++) l.push_back(bl::SD + i); expect("low byte off", {B::LowByteOff}, w, false, BusScan::DataSame, l, true); }
    }
    for (int l = bl::SD + 8; l < bl::SD + 16; l++) expect("stuck low", {B::Low, l}, true, true, BusScan::StuckLow, {l});
    for (int l : {int(bl::MEMCS16), int(bl::IOCS16), int(bl::MASTER), int(bl::MEMR)}) expect("held low", {B::Low, l}, true, true, BusScan::StuckLow, {l});
    expect("MEMR dead", {B::High, bl::MEMR}, true, true, BusScan::StuckHigh, {bl::MEMR}, true, BusScan::Slot16);
    std::printf("busscan test: %s (%d bad)\n", bad ? "FAIL" : "ok", bad);
    return bad != 0;
}
