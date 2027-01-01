#include "simbus.h"
#include "isasignals.h"
#include <algorithm>
#include <vector>

namespace {
struct Ev { qint64 t; int pin; int level; };
struct Pins {
    int sa[20], sd[8], ior, iow, smemr, smemw, bale, aen, reset, refresh, clk, osc, irq4, spka, tin, probe, tout;
    Pins()
    {
        for (int i = 0; i < 20; i++) sa[i] = isaSignalIndex(QString("SA%1").arg(i));
        for (int i = 0; i < 8; i++) sd[i] = isaSignalIndex(QString("SD%1").arg(i));
        ior = isaSignalIndex("IOR"); iow = isaSignalIndex("IOW"); smemr = isaSignalIndex("SMEMR");
        smemw = isaSignalIndex("SMEMW"); bale = isaSignalIndex("BALE"); aen = isaSignalIndex("AEN");
        reset = isaSignalIndex("RESET"); refresh = isaSignalIndex("REFRESH"); clk = isaSignalIndex("CLK");
        osc = isaSignalIndex("OSC"); irq4 = isaSignalIndex("IRQ4"); spka = isaSignalIndex("SPK_A");
        tin = isaSignalIndex("TRIG_IN"); probe = isaSignalIndex("PROBE"); tout = isaSignalIndex("TRIG_OUT");
    }
};
const Pins &P() { static Pins p; return p; }

void addr(std::vector<Ev> &ev, qint64 t, int a)
{
    for (int i = 0; i < 20; i++) ev.push_back({t, P().sa[i], (a >> i) & 1});
}
void data(std::vector<Ev> &ev, qint64 t, int d)
{
    for (int i = 0; i < 8; i++) ev.push_back({t, P().sd[i], (d >> i) & 1});
}
}

void SimBus::idleLevels(int *lvl, bool powered, bool inReset)
{
    for (int i = 0; i < 128; i++) lvl[i] = -1;
    const auto &t = isaSignals();
    for (int i = 0; i < t.size(); i++) {
        const QString n = t[i].name;
        // active-low strobes idle high when powered
        const bool idleHigh = n == "IOR" || n == "IOW" || n.startsWith("SMEM") || n == "REFRESH" || n == "IOCHCK" ||
                              n == "IOCHRDY" || n == "OWS" || n.startsWith("DACK") || n == "MASTER" || n == "SBHE" ||
                              n.endsWith("CS16") || n == "MEMR" || n == "MEMW";
        lvl[i] = powered ? (idleHigh ? 1 : 0) : 0;
    }
    lvl[P().reset] = powered && inReset ? 1 : 0;
}

void SimBus::gen(qint64 a, qint64 b, bool running, bool inReset, const QVector<QPair<qint64, int>> &postWrites,
                 int *lvl, const Sink &sink)
{
    std::vector<Ev> ev;
    ev.reserve(4096);
    const bool powered = running || inReset;
    if (lvl[P().reset] != (powered && inReset ? 1 : 0)) ev.push_back({a, P().reset, powered && inReset ? 1 : 0});
    if (powered) {
        // clocks: CLK 8 MHz (period 125 ns), OSC 14.318 MHz (69.84 ns) - only generated in short windows
        if (b - a <= 2000000) {
            for (qint64 t = (a / 62) * 62; t < b; t += 62) if (t >= a) ev.push_back({t, P().clk, int((t / 62) & 1)});
            for (double t = double(a / 35) * 34.92; t < b; t += 34.92)
                if (t >= a) ev.push_back({qint64(t), P().osc, int(qint64(t / 34.92) & 1)});
        }
    }
    if (running) {
        // DRAM refresh every 15 us: REFRESH low, SMEMR low, row address on SA0-7
        for (qint64 t = ((a + 14999) / 15000) * 15000; t < b; t += 15000) {
            const int row = int((t / 15000) & 0xFF);
            ev.push_back({t, P().refresh, 0});
            addr(ev, t + 20, row);
            ev.push_back({t + 60, P().smemr, 0});
            ev.push_back({t + 340, P().smemr, 1});
            ev.push_back({t + 380, P().refresh, 1});
        }
        // option ROM / BIOS reads every 5 us: BALE, address, SMEMR, data
        for (qint64 t = ((a + 4999) / 5000) * 5000 + 1500; t < b; t += 5000) {
            const int n = int(t / 5000);
            ev.push_back({t, P().bale, 1});
            addr(ev, t + 10, 0xC0000 + (n & 0x7FFF));
            ev.push_back({t + 120, P().bale, 0});
            ev.push_back({t + 160, P().smemr, 0});
            data(ev, t + 320, (n * 37 + 0x55) & 0xFF);
            ev.push_back({t + 560, P().smemr, 1});
        }
        // IRQ4 activity (serial port) every ~4 ms
        for (qint64 t = ((a + 3999999) / 4000000) * 4000000; t < b; t += 4000000) {
            ev.push_back({t, P().irq4, 1});
            ev.push_back({t + 12000, P().irq4, 0});
        }
    }
    // the trigger headers: 1 kHz on the probe and a 50 us pulse on trigger in every 200 ms, as if a signal generator was connected
    for (qint64 t = (a + 499999) / 500000 * 500000; t < b; t += 500000) ev.push_back({t, P().probe, int(t / 500000 & 1)});
    for (qint64 t = a / 200000000 * 200000000; t < b; t += 200000000) {
        if (t >= a) ev.push_back({t, P().tin, 1});
        if (t + 50000 >= a && t + 50000 < b) ev.push_back({t + 50000, P().tin, 0});
    }
    if (outAt >= 0) {
        if (outAt >= a && outAt < b) ev.push_back({outAt, P().tout, int(!outLow)});
        if (outAt + 5000 >= a && outAt + 5000 < b) ev.push_back({outAt + 5000, P().tout, int(outLow)});
    }
    if (outCode < 0 && outAt < 0 && lvl[P().tout] != int(outLow)) ev.push_back({a, P().tout, int(outLow)});
    // port 80 writes
    for (const auto &pw : postWrites) {
        const qint64 t = pw.first, off = t + 700 + qint64(outUs) * 1000;
        if (outCode == 256 || outCode == pw.second) {
            if (t + 700 >= a && t + 700 < b) ev.push_back({t + 700, P().tout, int(!outLow)});
            if (off >= a && off < b) ev.push_back({off, P().tout, int(outLow)});
        }
        if (t < a || t >= b) continue;
        ev.push_back({t, P().bale, 1});
        addr(ev, t + 10, 0x80);
        ev.push_back({t + 120, P().bale, 0});
        data(ev, t + 140, pw.second);
        ev.push_back({t + 160, P().iow, 0});
        ev.push_back({t + 660, P().iow, 1});
    }
    std::stable_sort(ev.begin(), ev.end(), [](const Ev &x, const Ev &y) { return x.t < y.t; });
    for (const auto &e : ev) {
        if (e.pin < 0 || lvl[e.pin] == e.level) continue;
        if (!sink(e.pin, e.t, e.level)) return;
        lvl[e.pin] = e.level;
    }
}
