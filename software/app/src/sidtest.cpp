#include "sidtest.h"
#include "sidrun.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr double Clock = 1e6;
constexpr int Rate[16] = {9, 32, 63, 95, 149, 220, 267, 313, 392, 977, 1954, 3126, 3907, 11720, 19532, 31251};   // cycles for one step of the envelope
enum { V3 = 14, Osc3 = 0x1B, Env3 = 0x1C, Test = 8, Gate = 1, Tri = 0x10, Saw = 0x20, Pulse = 0x40, Noise = 0x80 };
int regOf(double hz) { return int(hz * 16777216 / Clock + 0.5); }
}

// ================================================================ the simulated chip
QString SidSim::name(int c)
{
    static const char *const n[COUNT] = {
        QT_TRANSLATE_NOOP("SidTest", "Good 6581"), QT_TRANSLATE_NOOP("SidTest", "Good 8580"), QT_TRANSLATE_NOOP("SidTest", "6581, voice 2 silent"), QT_TRANSLATE_NOOP("SidTest", "6581, data line D3 held low"),
        QT_TRANSLATE_NOOP("SidTest", "8580, filter dead"), QT_TRANSLATE_NOOP("SidTest", "6581, envelope 3 dead"), QT_TRANSLATE_NOOP("SidTest", "Chip does not answer"), QT_TRANSLATE_NOOP("SidTest", "Chip with a short circuit"),
        QT_TRANSLATE_NOOP("SidTest", "Good 6581, switch SW1 really all ON"), QT_TRANSLATE_NOOP("SidTest", "Board fault: 12 V instead of 9 V"), QT_TRANSLATE_NOOP("SidTest", "Board fault: 9.9 V instead of 9 V"),
        QT_TRANSLATE_NOOP("SidTest", "USB plug of the board not in"), QT_TRANSLATE_NOOP("SidTest", "Board fault: jumper BENCH ON fitted"),
        QT_TRANSLATE_NOOP("SidTest", "Good 8580, board does not switch off"),
        QT_TRANSLATE_NOOP("SidTest", "Chip the wrong way round"), QT_TRANSLATE_NOOP("SidTest", "Chip the wrong way round, not noticed before"), QT_TRANSLATE_NOOP("SidTest", "Empty socket"), QT_TRANSLATE_NOOP("SidTest", "Card the wrong way round"), QT_TRANSLATE_NOOP("SidTest", "Card not plugged in"),
        QT_TRANSLATE_NOOP("SidTest", "Card with a bad contact")};
    return QCoreApplication::translate("SidTest", n[c]);
}

int SidSim::millivolts()
{
    if (!on_) return !weak_ ? 20 : chip_ == Shorted ? 70 : chip_ == ChipTurned ? 850 : chip_ == Empty ? 1840 : 1220;
    return chip_ == Shorted ? 1500 : chip_ == ChipTurned || chip_ == ChipMissed ? 800 : volts_ == 12 ? 12000 : chip_ == High9 ? 9900 : 9100;
}
void SidSim::power(bool on) { blind_ |= chip_ >= CardTurned; power_ = on; was_ |= on; twelve_ &= on; if (!on) reset(); apply(); }
void SidSim::ask12(bool on) { blind_ |= chip_ >= CardTurned; twelve_ = on; apply(); }

SidLines SidSim::look()
{
    const bool floating = looks_++ & 1;                      // DACK1# and DACK3# have no pull-up on the card
    if (chip_ == CardTurned) return {floating, true, floating, false};
    if (chip_ == CardOut) return {floating, true, floating, true};
    return {chip_ == CardUnclear && floating, false, false, true};
}

void SidSim::apply()
{
    on_ = chip_ != Unplugged && (power_ || chip_ == BenchOn || (chip_ == StaysOn && was_));
    volts_ = !on_ || chip_ == Shorted || chip_ == ChipTurned || chip_ == ChipMissed ? 0 : chip_ == Wrong12 || (twelve_ && chip_ != NoJumper) ? 12 : 9;
    highest_ = std::max(highest_, volts_);
    if (volts_ == 12 && new_() && chip_ != Wrong12) chip_ = Dead;   // as in real life
}

void SidSim::reset() { v_ = {}; seen3_ = fc_ = res_ = route_ = mode_ = 0; lp_ = bp_ = out_ = 0; }

void SidSim::write(int a, int d)
{
    if (a < 21) {
        Voice &v = v_[a / 7];
        switch (a % 7) {
        case 0: v.freq = (v.freq & 0xFF00) | d; break;
        case 1: v.freq = (v.freq & 0xFF) | d << 8; break;
        case 2: v.pw = (v.pw & 0xF00) | d; break;
        case 3: v.pw = (v.pw & 0xFF) | (d & 15) << 8; break;
        case 4: if ((d ^ v.ctrl) & Gate) v.state = d & Gate; v.ctrl = d; break;
        case 5: v.ad = d; break;
        case 6: v.sr = d; break;
        }
    } else if (a == 0x15) fc_ = (fc_ & 0x7F8) | (d & 7);
    else if (a == 0x16) fc_ = (fc_ & 7) | d << 3;
    else if (a == 0x17) { res_ = d >> 4; route_ = d & 15; }
    else if (a == 0x18) mode_ = d;
}

int SidSim::wave(const Voice &v, bool ring)
{
    int w = 0xFFF;
    if (v.ctrl & Tri) w &= int(((v.acc >> 23 & 1) ^ ring ? ~v.acc : v.acc) >> 11) & 0xFFF;
    if (v.ctrl & Saw) w &= int(v.acc >> 12);
    if (v.ctrl & Pulse) w &= v.ctrl & Test || int(v.acc >> 12) >= v.pw ? 0xFFF : 0;
    if (v.ctrl & Noise) { const uint32_t s = v.lfsr; w &= int((s & 0x400000) >> 11 | (s & 0x100000) >> 10 | (s & 0x10000) >> 7 | (s & 0x2000) >> 5 | (s & 0x800) >> 4 | (s & 0x80) >> 1 | (s & 0x10) << 1 | (s & 4) << 2); }
    return v.ctrl & 0xF0 ? w : 0;
}

void SidSim::cycle()
{
    for (auto &v : v_) {
        const uint32_t was = v.acc;
        v.acc = v.ctrl & Test ? 0 : (v.acc + v.freq) & 0xFFFFFF;
        if (~was & v.acc & 0x80000) v.lfsr = (v.lfsr << 1 | ((v.lfsr >> 22 ^ v.lfsr >> 17) & 1)) & 0x7FFFFF;
        const int step = v.state == 1 ? v.ad >> 4 : v.state == 2 ? v.ad & 15 : v.sr & 15;
        if (++v.rate >= Rate[step]) {
            v.rate = 0;
            if (v.state == 1) { if (++v.env >= 255) { v.env = 255; v.state = 2; } v.exp = 0; }
            else {
                const int slow = v.env > 0x5D ? 1 : v.env > 0x36 ? 2 : v.env > 0x1A ? 4 : v.env > 0x0E ? 8 : v.env > 6 ? 16 : 30;
                if (++v.exp >= slow) { v.exp = 0; if (v.env && (v.state == 0 || v.env > (v.sr >> 4) * 17)) v.env--; }
            }
        }
    }
    const int now = wave(v_[2], false) >> 4;
    v_[2].out = new_() ? seen3_ : now;                       // the 8580 shows oscillator 3 one cycle later
    seen3_ = now;
    double direct = 0, in = 0;
    for (int i = 0; i < 3; i++) {
        const double s = (wave(v_[i], false) - 2048) / 2048.0 * v_[i].env / 255 * (chip_ == Silent2 && i == 1 ? 0 : 1);
        if (route_ >> i & 1) in += s; else if (i < 2 || !(mode_ & 0x80)) direct += s;
    }
    const double hz = new_() ? 30 + 12470.0 * fc_ / 2047 : 220 + 11800 * std::pow(fc_ / 2047.0, 2.5), w = 2 * M_PI * hz / clock_, hp = in - lp_ - bp_ * (1.4 - res_ * 0.05);
    bp_ += w * hp;
    lp_ += w * bp_;
    const double f = chip_ == NoFilter ? 0 : (mode_ & 0x10 ? lp_ : 0) + (mode_ & 0x20 ? bp_ : 0) + (mode_ & 0x40 ? hp : 0);
    out_ = (direct + f + (new_() ? 0.08 : 1.6)) * (mode_ & 15) / 15 * 600;
}

SidAnswer SidSim::run(const std::vector<SidOp> &ops)
{
    SidAnswer r;
    drivenOff_ |= !on_;
    const bool on = volts_ && chip_ != Dead && chip_ != Empty;
    const auto bus = [this](int d) { return chip_ == StuckD3 ? d & ~8 : d; };
    for (const auto &o : ops) switch (o.kind) {
    case SidOp::Reset: reset(); break;
    case SidOp::Write: if (on) { cycle(); write(o.a & 31, bus(o.v & 255)); } break;
    case SidOp::Read: if (on) cycle(); r.read.push_back(uint8_t(!on ? 0xFF : bus(o.a == Osc3 ? v_[2].out : o.a == Env3 ? (chip_ == NoEnvelope3 ? 0 : v_[2].env) : 0))); break;
    case SidOp::Wait: if (on) for (int i = 0; i < o.v; i++) cycle(); break;
    case SidOp::Listen: for (int i = 0; i < o.v; i++) { if (on) for (int k = 0; k < Clock / SamplesPerSecond; k++) cycle(); r.sound.push_back(on ? float(out_ + (i % 3 - 1)) : float(i % 3 - 1)); } break;
    }
    return r;
}

std::vector<float> SidSim::play(qint64 from, qint64 to)
{
    const auto &w = SidRun::run().writes;
    const auto at = [&w](size_t i) { return qint64(w[i].at * SidRun::Clock); };
    size_t i = size_t(std::lower_bound(w.begin(), w.end(), double(from), [](const SidRun::Write &x, double c) { return double(qint64(x.at * SidRun::Clock)) < c; }) - w.begin());
    std::vector<float> r;
    drivenOff_ |= !on_;
    clock_ = SidRun::Clock;
    const bool on = volts_ && chip_ != Dead && chip_ != Empty;
    for (qint64 c = from; c < to; c++) {
        for (; i < w.size() && at(i) <= c; i++) write(w[i].reg, w[i].val);
        if (on) cycle();
        if (c % PlayStep == 0) r.push_back(on ? float(out_) + float(c / PlayStep % 3 - 1) : 0);
    }
    clock_ = Clock;
    return r;
}

// ================================================================ the test
SidTest::Seat SidTest::seat(const std::vector<SidLines> &reads)
{
    const auto all = [&reads](auto f) { return !reads.empty() && std::all_of(reads.begin(), reads.end(), f); };
    if (all([](const SidLines &l) { return !l.dack2 && l.smemr && !l.dack1 && !l.dack3; })) return Right;
    if (all([](const SidLines &l) { return !l.smemr; })) return Turned;   // the right way round, nothing on the board can pull it low
    if (all([](const SidLines &l) { return l.dack2 && l.smemr; })) return Missing;
    return Unclear;
}

bool SidTest::chipCheck()
{
    const int rest = bus_->millivolts();
    const auto volt = [](int mv) { return QString::number(mv / 1000.0, 'f', 2); };
    const QString none = " " + tr("Nothing was switched on.");
    if (rest >= WeakRest) { add(Bad, tr("Chip"), tr("There are still %1 V on pin 28 although it is switched off, so the chip can't be checked.").arg(volt(rest)) + none + " " + tr("Wait a moment and try again.")); return false; }
    bus_->weak(true);
    bus_->wait(WeakWait);
    const int mv = bus_->millivolts() - rest;
    bus_->weak(false);
    if (mv < WeakShort) { add(Bad, tr("Chip"), tr("Only %1 V with the weak test voltage. The chip has a short circuit, or R13 or D1 is missing on the board.").arg(volt(mv)) + none); return false; }
    if (mv < WeakBackwards) { add(Bad, tr("Chip"), tr("The chip is probably the WRONG WAY ROUND: %1 V with the weak test voltage. Check pin 1.").arg(volt(mv)) + none); return false; }
    add(Good, tr("Chip"), tr("No sign of a backwards chip (%1 V with the weak test voltage). This can miss one, above all an 8580 or 6582, and an empty socket looks the same.").arg(volt(mv)));
    return true;
}

bool SidTest::watch()
{
    mv_ = bus_->millivolts();
    const QString v = QString::number(mv_ / 1000.0, 'f', 1);
    QString t;
    if (mv_ < 300 && !started_) t = tr("The chip gets no supply. Is the tester board's USB plug in? If it is, the chip may be the wrong way round or have a short circuit.");
    else if (mv_ < 8000) t = tr("Switched off at once, because there was only %1 V on pin 28. The chip may be the wrong way round or have a short circuit, or the tester board's USB supply is too weak. Check pin 1, and use a 5 V charger or powered hub of 1 A or more with a short lead. If both are right, try another chip and check the board with the meter.").arg(v);
    else if (!twelve_ && mv_ > 10000) t = tr("DANGER, switched off: %1 V instead of 9 V. Take the chip out, set SW1 all ON and do not use the board before it is repaired.").arg(v);
    else if (!twelve_ && mv_ > 9600) t = tr("Switched off: %1 V is too much for an 8580. The board needs another 7809.").arg(v);
    else if (twelve_ && mv_ > 13000) t = tr("Switched off: %1 V is too much for a 6581.").arg(v);
    if (t.isEmpty()) return true;
    bus_->power(false);
    add(Bad, tr("Supply"), t);
    return false;
}

// Switches the chip off and measures that it really is off
SidTest::Next SidTest::end()
{
    over_ = true;
    part_ = Off;
    twelve_ = false;
    if (!seated_) return Done;                               // nothing was switched, and nothing may be driven now
    bus_->power(false);
    mv_ = bus_->millivolts();
    if ((stuck_ = live())) add(Bad, tr("Switch"), tr("PULL THE USB PLUG of the tester board: there are %1 V on pin 28 although it is switched off. If jumper BENCH ON is fitted, take it off. If not, the board's switch is faulty.").arg(mv_ / 1000.0, 0, 'f', 1));
    return Done;
}

QString SidTest::doing() const
{
    switch (part_) {
    case Start: return tr("Checking the card and the chip, then switching on");
    case Bus: return tr("Talking to the chip");
    case Type: return tr("Finding out the type");
    case Supply12: return tr("Switching 12 V on");
    case Waves: return tr("Waveforms");
    case Envelope: return tr("Envelope");
    case Voices: return tr("Listening to the three voices");
    case Filter: return tr("Filter");
    case Volume: return tr("Volume");
    case Record: return tr("Recording the test run, %1 of %2 seconds").arg(played_ / SidRun::Clock, 0, 'f', 0).arg(SidRun::run().seconds, 0, 'f', 0);
    case Off: break;
    }
    return tr("Switching the chip off");
}

SidTest::Next SidTest::step()
{
    if (over_) return Done;
    if (part_ == Start) {                                    // it must be off before it is switched on, or the switch does not work
        std::vector<SidLines> reads;
        for (int i = 0; i < 20; i++) { reads.push_back(bus_->look()); bus_->wait(1); }
        const Seat s = seat(reads);
        const QString how = tr("Nothing was switched on.") + " ", out = tr("Pull both USB plugs, the card's and the tester board's, before you touch the card.");
        if (s == Turned) add(Bad, tr("Card"), tr("The card is the WRONG WAY ROUND in the tester board.") + " " + how + out + " " + tr("Its bracket belongs on the right, its parts to the front."));
        else if (s == Missing) add(Bad, tr("Card"), tr("The card is not plugged into the tester board, or not all the way.") + " " + how + out);
        else if (s == Unclear) add(Bad, tr("Card"), tr("It is not clear whether the card is the right way round, so there may be a bad contact.") + " " + how + out + " " + tr("Then clean the contacts and plug it in again."));
        if (s != Right) return end();
        seated_ = true;
        add(Good, tr("Card"), tr("It is the right way round in the tester board."));
        bus_->power(false);
        if (bus_->millivolts() >= 1000) return end();
        if (!chipCheck()) return end();
        bus_->power(true);
        switched_ = true;                                    // 8 to 9.6 V 20 ms after switching on, or watch() switches off: a backwards chip can hold about 5 V at more than 1 A
    }
    if (part_ != Off && !watch()) return end();              // before every part
    switch (part_) {
    case Start:
        started_ = true;
        add(Good, tr("Supply"), tr("%1 V on pin 28.").arg(mv_ / 1000.0, 0, 'f', 1));
        bus_->run({{SidOp::Reset}, {SidOp::Wait, 0, 1000}});
        part_ = Bus;
        return More;
    case Bus:
        bus();
        if (!answers_) return end();
        part_ = Type;
        return More;
    case Type:
        type();
        part_ = found_ == Is6581 ? Supply12 : Waves;
        return More;
    case Supply12:
        if (say_ == Is6581 && lock9_) add(Look, tr("Supply"), tr("Switch SW1 is all ON, so the test stays at 9 V. The chip answers like a 6581: switch off, set all four levers OFF and test again."));
        else if (say_ == Is6581 && !asked_) { asked_ = true; yes12_ = false; return Ask12; }
        if (say_ == Is6581 && yes12_ && found_ == Is6581) {
            bus_->ask12(true);
            twelve_ = true;
            if (!watch()) return end();
            if (mv_ < 10500) {
                bus_->ask12(false);
                twelve_ = false;
                add(Look, tr("Supply"), tr("It stays at %1 V, so lever 3 or 4 of switch SW1 is ON. Set all four OFF when the chip is off, and test again.").arg(mv_ / 1000.0, 0, 'f', 1));
            } else add(Good, tr("Supply"), tr("%1 V on pin 28.").arg(mv_ / 1000.0, 0, 'f', 1));
            bus_->run({{SidOp::Reset}, {SidOp::Wait, 0, 1000}});
        }
        part_ = Waves;
        return More;
    case Waves: waves(); part_ = Envelope; return More;
    case Envelope:
        envelope();
        part_ = Voices;
        if (found_ == Is6581 && !twelve_) { add(Skipped, tr("Sound"), tr("Not tested: a 6581 needs 12 V for this. If 6581 is printed on the chip, choose 6581, set the four levers of SW1 OFF and allow 12 V.")); return end(); }
        if (found_ == Unknown) { add(Skipped, tr("Sound"), tr("Not tested, because the type is not clear and so the right voltage is not known.")); return end(); }
        return More;
    case Voices: voices(); part_ = Filter; return More;
    case Filter: filter(); part_ = Volume; return More;
    case Volume:
        volume();
        if (!record_) return end();
        part_ = Record;
        bus_->run({{SidOp::Reset}, {SidOp::Wait, 0, 1000}});
        return More;
    case Record: return recordOn();
    case Off: break;
    }
    return end();
}

SidTest::Next SidTest::recordOn()                            // half a second at a time, so that the voltage is checked in between
{
    const qint64 all = qint64(SidRun::run().seconds * SidRun::Clock) + SidBus::PlayStep, to = std::min(all, played_ + qint64(SidRun::Clock / 2) / SidBus::PlayStep * SidBus::PlayStep);
    const auto s = bus_->play(played_, to);
    sound_.insert(sound_.end(), s.begin(), s.end());
    played_ = to;
    if (played_ < all) return More;
    complete_ = true;
    add(Good, tr("Recording"), tr("The %1 second test run is recorded for comparing.").arg(SidRun::run().seconds, 0, 'f', 0));
    return end();
}

std::vector<float> SidTest::takeSound()
{
    if (!complete_) return {};
    complete_ = false;
    auto r = SidRun::resample(sound_, SidRun::Clock / SidBus::PlayStep);
    r.resize(size_t(SidRun::run().samples));
    const float a = float(std::exp(-2 * M_PI * 16 / SidRun::Rate));   // the constant part away; 2.5 V = full scale
    float x0 = r.empty() ? 0 : r[0], y = 0;
    for (float &v : r) { y = a * (y + v - x0); x0 = v; v = y / 2500; }
    return r;
}

// Voice 3's sawtooth goes through all 256 values, and the chip shows it in a register
void SidTest::bus()
{
    std::vector<SidOp> p{{SidOp::Write, V3 + 4, Test | Saw}, {SidOp::Write, V3, 0}, {SidOp::Write, V3 + 1, 0x10}, {SidOp::Write, V3 + 4, Saw}};   // 1000h: one step of the shown value every 16 cycles
    for (int i = 0; i < 300; i++) { p.push_back({SidOp::Wait, 0, 15}); p.push_back({SidOp::Read, Osc3}); }
    const auto r = bus_->run(p).read;
    int one = 0, zero = 0, step = 0;
    for (size_t i = 0; i < r.size(); i++) { one |= r[i]; zero |= ~r[i] & 255; if (i) step += uint8_t(r[i] - r[i - 1]) == 1; }
    QStringList stuck;
    for (int b = 0; b < 8; b++) if (!(one >> b & 1) || !(zero >> b & 1)) stuck << tr((one >> b & 1) ? QT_TR_NOOP("D%1 always high (pin %2)") : QT_TR_NOOP("D%1 always low (pin %2)")).arg(b).arg(15 + b);
    if (stuck.size() == 8) {
        add(Bad, tr("Bus"), tr("The chip does not answer. Is there one in the socket? If so, it is dead, or the 5 V, the clock, reset, chip select, read/write or an address line does not reach it. Check the contacts of the socket and try a chip that is known to be good."));
        return;
    }
    if (!stuck.isEmpty()) {
        add(Bad, tr("Bus"), tr("The chip answers, but not on every data line: %1. The other tests need all of them, so they are left out.").arg(stuck.join(", ")));
        return;
    }
    if (r.size() < 2 || step < int(r.size()) - 5) {
        add(Bad, tr("Bus"), tr("The chip answers, but voice 3 does not count as it should. Two joined data lines or a fault inside the chip can do this."));
        return;
    }
    answers_ = true;
    add(Good, tr("Bus"), tr("All eight data lines work, and voice 3 counts at the right speed."));
}

// At the highest frequency the shown value moves on by one each cycle. The 8580 shows it one cycle later than the 6581.
void SidTest::type()
{
    int old = 0, late = 0;
    for (int i = 0; i < 8; i++) {
        const auto r = bus_->run({{SidOp::Write, V3 + 4, 0xFF}, {SidOp::Write, V3, 0xFF}, {SidOp::Write, V3 + 1, 0xFF}, {SidOp::Wait, 0, 20}, {SidOp::Write, V3 + 4, Saw}, {SidOp::Wait, 0, 3}, {SidOp::Read, Osc3}}).read;
        old += r[0] == 3;
        late += r[0] == 2;
    }
    found_ = old == 8 ? Is6581 : late == 8 ? Is8580 : Unknown;
    if (found_ == Unknown) { add(Look, tr("Type"), tr("Not clear. It stays at 9 V.")); return; }
    const QString t = found_ == Is6581 ? tr("It answers like a 6581 (12 V).") : tr("It answers like an 8580 or 6582 (9 V).");
    if (say_ == Unknown || say_ == found_) add(Good, tr("Type"), t);
    else if (found_ == Is8580) add(Look, tr("Type"), t + " " + tr("You chose 6581, so the marking may be false. It gets no 12 V."));
    else add(Look, tr("Type"), t + " " + tr("You chose 8580, so the marking may be false. It stays at 9 V."));
}

void SidTest::waves()
{
    const auto look = [this](int wave) {
        std::vector<SidOp> p{{SidOp::Write, V3 + 4, Test}, {SidOp::Write, V3, 0}, {SidOp::Write, V3 + 1, 0x10}, {SidOp::Write, V3 + 2, 0}, {SidOp::Write, V3 + 3, 8}, {SidOp::Write, V3 + 4, wave}};
        for (int i = 0; i < 512; i++) { p.push_back({SidOp::Wait, 0, 15}); p.push_back({SidOp::Read, Osc3}); }
        return bus_->run(p).read;
    };
    QStringList bad;
    auto r = look(Tri);
    int up = 0, down = 0;
    for (size_t i = 1; i < r.size(); i++) { const int d = r[i] - r[i - 1]; up += d == 2 || d == 1; down += d == -2 || d == -1; }
    if (up < 230 || down < 230) bad << tr("triangle");
    r = look(Pulse);
    const auto high = std::count(r.begin(), r.end(), 0xFF), low = std::count(r.begin(), r.end(), 0);
    if (high + low != qsizetype(r.size()) || std::abs(high - low) > 20) bad << tr("pulse");
    r = look(Noise);
    std::array<bool, 256> seen{};
    for (uint8_t x : r) seen[x] = true;
    if (std::count(seen.begin(), seen.end(), true) < 12) bad << tr("noise");
    if (bad.isEmpty()) add(Good, tr("Waveforms"), tr("Voice 3 makes sawtooth, triangle, pulse and noise."));
    else add(Bad, tr("Waveforms"), tr("Voice 3 does not make these as it should: %1").arg(bad.join(", ")));
}

void SidTest::envelope()
{
    // attack 2 ms, decay 6 ms to half, release 6 ms
    const auto r = bus_->run({{SidOp::Write, V3 + 4, 0}, {SidOp::Write, V3 + 5, 0}, {SidOp::Write, V3 + 6, 0}, {SidOp::Wait, 0, 80000}, {SidOp::Read, Env3}, {SidOp::Write, V3 + 6, 0x80}, {SidOp::Write, V3 + 5, 0x20}, {SidOp::Write, V3 + 4, Gate},
                              {SidOp::Wait, 0, 8000}, {SidOp::Read, Env3}, {SidOp::Wait, 0, 60000}, {SidOp::Read, Env3}, {SidOp::Write, V3 + 4, 0}, {SidOp::Wait, 0, 80000}, {SidOp::Read, Env3}}).read;
    const bool ok = r[0] < 3 && r[1] > 90 && r[1] < 160 && std::abs(r[2] - 0x88) < 3 && r[3] < 3;
    if (ok) add(Good, tr("Envelope"), tr("Voice 3 rises, holds and falls at the right speed."));
    else add(Bad, tr("Envelope"), tr("Voice 3 should go 0, about 127, 136, 0. It went %1, %2, %3, %4.").arg(r[0]).arg(r[1]).arg(r[2]).arg(r[3]));
}

SidTest::Tone SidTest::tone(int voice, int wave, double hz, int volume, int mode, int cutoff)
{
    std::vector<SidOp> p{{SidOp::Reset}, {SidOp::Wait, 0, 20}};
    const int b = voice * 7, f = regOf(hz);
    for (auto [a, v] : {std::pair{0x15, cutoff & 7}, {0x16, cutoff >> 3}, {0x17, mode ? 1 << voice : 0}, {0x18, mode | volume}, {b, f & 255}, {b + 1, f >> 8}, {b + 3, 8}, {b + 5, 0}, {b + 6, 0xF0}, {b + 4, wave | Gate}}) p.push_back({SidOp::Write, a, v});
    p.push_back({SidOp::Wait, 0, 30000});
    p.push_back({SidOp::Listen, 0, 5000});                   // 100 ms
    const auto s = bus_->run(p).sound;
    bus_->run({{SidOp::Write, b + 4, 0}});
    if (s.empty()) return {0, 0};
    double mean = 0, sq = 0;
    for (float x : s) mean += x;
    mean /= double(s.size());
    for (float x : s) sq += (x - mean) * (x - mean);
    const double rms = std::sqrt(sq / double(s.size()));
    int n = 0; bool up = false; double first = 0, last = 0;  // upward crossings, with some room against noise
    for (size_t i = 0; i < s.size(); i++) { const double x = s[i] - mean; if (up && x < -rms / 3) up = false; else if (!up && x > rms / 3) { up = true; (n++ ? last : first) = double(i); } }
    return {rms, n > 1 ? (n - 1) * double(SidBus::SamplesPerSecond) / (last - first) : 0};
}

void SidTest::voices()
{
    const double quiet = tone(0, 0, 440, 0).size;
    Tone t[3];
    double most = 0;
    for (int i = 0; i < 3; i++) { t[i] = tone(i, Tri, 440); most = std::max(most, t[i].size); }
    for (int i = 0; i < 3; i++) {
        const QString w = tr("Voice %1").arg(i + 1);
        if (t[i].size < std::max(10.0, quiet * 4)) add(Bad, w, tr("Silent."));
        else if (std::abs(t[i].hz - 440) > 9) add(Bad, w, tr("Wrong pitch: %1 Hz instead of 440 Hz.").arg(t[i].hz, 0, 'f', 0));
        else if (t[i].size < most / 2) add(Look, w, tr("Much quieter than the loudest voice."));
        else add(Good, w, tr("440 Hz, clean and loud enough."));
    }
}

void SidTest::filter()
{
    int v = 0;                                               // with a voice that can be heard
    while (v < 3 && tone(v, Tri, 1000).size < 10) v++;
    if (v == 3) { add(Skipped, tr("Filter"), tr("Not tested, no voice can be heard.")); return; }
    const double lowShut = tone(v, Tri, 1000, 15, 0x10, 0).size, lowOpen = tone(v, Tri, 1000, 15, 0x10, 2047).size;
    const double highShut = tone(v, Tri, 1000, 15, 0x40, 2047).size, highOpen = tone(v, Tri, 1000, 15, 0x40, 0).size;
    if (std::max(lowOpen, highOpen) < 10) add(Bad, tr("Filter"), tr("Nothing comes through it. Check the board's two filter capacitors too."));
    else if (lowOpen < 10 || highOpen < 10) add(Bad, tr("Filter"), lowOpen < 10 ? tr("Low-pass gives nothing.") : tr("High-pass gives nothing."));
    else if (lowShut > lowOpen / 2 || highShut > highOpen / 2) add(Look, tr("Filter"), tr("It passes sound but hardly changes it."));
    else add(Good, tr("Filter"), tr("Low-pass and high-pass work."));
}

void SidTest::volume()
{
    double loud = 0, half = 0, off = 0;
    for (int v = 0; v < 3 && loud < 10; v++) { loud = tone(v, Tri, 440, 15).size; half = tone(v, Tri, 440, 7).size; off = tone(v, Tri, 440, 0).size; }
    if (loud < 10) add(Skipped, tr("Volume"), tr("Not tested, no voice can be heard."));
    else if (half > loud * 0.3 && half < loud * 0.65 && off < loud * 0.1) add(Good, tr("Volume"), tr("Full, half and off are right."));
    else add(Bad, tr("Volume"), tr("The volume setting does not work as it should."));
}

bool SidTest::faulty() const { return std::any_of(lines_.begin(), lines_.end(), [](const Line &l) { return l.state == Bad; }); }

QString SidTest::verdict() const
{
    if (!over_ || stopped_) return tr("Stopped before the end.");
    if (part_ == Off && !started_ && !switched_) return tr("Not started.");
    if (part_ == Off && !started_) return tr("Switched off, the supply is not right.");
    if (stuck_ && std::count_if(lines_.begin(), lines_.end(), [](const Line &l) { return l.state == Bad; }) == 1) return tr("The board has a fault: it does not switch the chip off.");
    if (faulty()) return tr("Fault found.");
    for (const auto &l : lines_) if (l.state == Skipped) return tr("No fault so far, but not everything was tested.");
    for (const auto &l : lines_) if (l.state == Look) return tr("It works, but have a look at the yellow line.");
    return tr("The chip is good, as far as this test goes.");
}
