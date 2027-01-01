// Test of a C64 sound chip (SID 6581, 8580, 6582) in the tester board: the steps and the verdicts. The board and the chip are behind SidBus.
// Supply rule: always 9 V first. 12 V only when the user said 6581, the chip itself answered like a 6581, and the user confirmed it.
// Board rev 2.6: nothing is driven before the card is known to be the right way round in the board's slot. SA9 high switches both supplies of the chip on, low or not driven = off. Off is checked with the meter before the user may touch the chip.
// SD0-7 are the chip's, SA0, 1, 12, 3, 4 its A0-A4, SA11 always low, SA5 CS#, SA6 R/W, SA7 clock, SA8 RES# (low = reset), SA13 high = a weak test voltage on the chip's supply, SA10 high = 12 V (needs switch SW1 all OFF), DACK1#-3# low = this board and
// not a PC, contact B9 = the chip's supply on the card's +12 V meter, times 1.175. Audio by a lead to the card's audio input.
#pragma once
#include <QCoreApplication>
#include <QString>
#include <QVector>
#include <array>
#include <vector>

struct SidOp {                                               // each takes one cycle of the chip's 1 MHz clock, except Wait and Listen
    enum Kind { Write, Read, Wait, Listen, Reset } kind;     // Listen: v = samples of the sound, one every 20 cycles
    int a = 0, v = 0;
};
struct SidAnswer { std::vector<uint8_t> read; std::vector<float> sound; };   // sound in mV

struct SidLines { bool dack1, dack2, dack3, smemr; };       // true = high

class SidBus {
public:
    enum { SamplesPerSecond = 50000 };
    virtual ~SidBus() = default;
    virtual int millivolts() = 0;                            // on the chip's pin 28, by the card's meter
    virtual SidLines look() = 0;                             // only reads, with every line of the card not driven
    virtual void wait(int ms) = 0;
    // On: SD0-7 not driven, SA0-8 and SA10-13 low, then SA9 high, wait 20 ms. Off: SA10 low, SD0-7 not driven, SA0-8 and SA12 low, then SA9 low, wait 0.5 s.
    // The card itself has to switch off when the app or the USB link to it is gone.
    virtual void power(bool on) = 0;
    virtual void weak(bool on) = 0;                          // SA13, only while the chip is off: is the chip the wrong way round?
    virtual void ask12(bool on) = 0;                         // off = 9 V. Returns when the voltage has had time to change
    virtual SidAnswer run(const std::vector<SidOp> &ops) = 0;
    // The test run of sidrun.h, with the chip's clock at 985,248 Hz: plays the writes from one cycle up to another and gives back the sound in mV, one sample every
    // PlayStep cycles. Asked for piece by piece, but the card has to go on without a gap.
    enum { PlayStep = 20 };
    virtual std::vector<float> play(qint64 from, qint64 to) = 0;
};

// The simulated board with a chip in it, cycle by cycle
class SidSim : public SidBus {
public:
    enum Chip { Good6581, Good8580, Silent2, StuckD3, NoFilter, NoEnvelope3, Dead, Shorted, NoJumper, Wrong12, High9, Unplugged, BenchOn, StaysOn, ChipTurned, ChipMissed, Empty, CardTurned, CardOut, CardUnclear, COUNT };
    static QString name(int chip);
    explicit SidSim(int chip) : chip_(chip) { reset(); apply(); }
    int millivolts() override;
    SidLines look() override;
    void wait(int) override {}
    void power(bool on) override;
    void weak(bool on) override { blind_ |= chip_ >= CardTurned; weak_ = on; }
    void ask12(bool on) override;
    SidAnswer run(const std::vector<SidOp> &ops) override;
    std::vector<float> play(qint64 from, qint64 to) override;
    int volts() const { return volts_; }
    bool drivenBlind() const { return blind_; }              // for the test: lines driven although the card is not the right way round
    bool drivenOff() const { return drivenOff_; }            // for the test: the lines were used while the chip had no supply
    int highest() const { return highest_; }                 // for the test: the highest voltage the chip has seen
private:
    struct Voice { uint32_t acc = 0, lfsr = 0x7FFFF8, freq = 0; int pw = 0, ctrl = 0, ad = 0, sr = 0, env = 0, state = 0, rate = 0, exp = 0, out = 0; };   // state 0 release, 1 attack, 2 decay
    bool new_() const { return chip_ == Good8580 || chip_ == NoFilter || chip_ == Wrong12 || chip_ == High9 || chip_ == StaysOn; }
    void apply();
    void reset();
    void write(int a, int v);
    void cycle();
    static int wave(const Voice &v, bool ring);
    int chip_;
    bool power_ = false, was_ = false, twelve_ = false, on_ = false, drivenOff_ = false, blind_ = false, weak_ = false;
    int looks_ = 0;
    int volts_ = 0, highest_ = 0, seen3_ = 0, fc_ = 0, res_ = 0, route_ = 0, mode_ = 0;
    std::array<Voice, 3> v_;
    double lp_ = 0, bp_ = 0, out_ = 0, clock_ = 1e6;
};

class SidTest {
    Q_DECLARE_TR_FUNCTIONS(SidTest)
public:
    enum Say { Unknown, Is6581, Is8580 };                    // what the user read on the chip (6582 = 8580)
    enum State { Good, Bad, Look, Skipped };
    struct Line { State state; QString what, text; };
    // The weak test voltage on pin 28 in mV. Calculated by the board's design, not measured on a real chip: right way round 1000 to 1400, empty socket 1820,
    // backwards 750 to 920, short circuit 50. It may miss a backwards chip, so never say that a chip is the right way round.
    enum { WeakRest = 100, WeakBackwards = 1000, WeakShort = 300, WeakWait = 50 };
    enum Seat { Right, Turned, Missing, Unclear };           // the card in the board's slot
    static Seat seat(const std::vector<SidLines> &reads);
    enum Next { More, Ask12, Done };
    SidTest(SidBus *bus, Say say, bool record = false, bool lock9 = false) : bus_(bus), say_(say), record_(record), lock9_(lock9) {}   // lock9: the user says that SW1 is all ON, so 12 V isn't possible
    ~SidTest() { stop(); }
    void stop() { if (!over_) { stopped_ = true; end(); } }  // switches the chip off
    Next step();                                             // the next part of the test
    bool guard() { if (over_) return false; if (watch()) return true; end(); return false; }   // while the question waits: false = the voltage was wrong, the chip is off
    void answer12(bool yes) { yes12_ = yes; }                // after Ask12
    QString doing() const;                                   // what the next step does
    const QVector<Line> &lines() const { return lines_; }
    Say found() const { return found_; }                     // what the chip answers like
    int millivolts() const { return mv_; }                   // as last measured, -1 = nothing measured, because nothing was switched
    bool live() const { return mv_ >= 1000; }                // the chip has power
    bool recording() const { return part_ == Record; }
    std::vector<float> takeSound();                          // the whole test run at SidRun::Rate, empty if it was not recorded to the end
    bool faulty() const;
    QString verdict() const;
private:
    enum Part { Start, Bus, Type, Supply12, Waves, Envelope, Voices, Filter, Volume, Record, Off };
    void add(State s, const QString &what, const QString &text) { lines_ << Line{s, what, text}; }
    bool watch();                                            // is the voltage what it should be? If not, says so and ends the test
    Next end();
    bool chipCheck();                                        // false: do not switch on
    void bus();
    void type();
    void waves();
    void envelope();
    void voices();
    void filter();
    void volume();
    struct Tone { double size, hz; };
    Tone tone(int voice, int wave, double hz, int volume = 15, int mode = 0, int cutoff = 0);
    SidBus *bus_;
    Next recordOn();
    std::vector<float> sound_;                               // mV
    qint64 played_ = 0;
    bool record_ = false, complete_ = false;
    bool lock9_, switched_ = false;
    Say say_, found_ = Unknown;
    Part part_ = Start;
    int mv_ = -1;
    bool seated_ = false;                                    // the card is the right way round: only then may anything be driven
    bool twelve_ = false, yes12_ = false, asked_ = false, over_ = false, answers_ = false, started_ = false, stopped_ = false, stuck_ = false;
    QVector<Line> lines_;
};
