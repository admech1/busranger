#include "sidrun.h"
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace SidRun {
namespace {
constexpr double Pi = 3.14159265358979323846;
enum { TRI = 16, SAW = 32, PUL = 64, NOI = 128 };
struct Text { Q_DECLARE_TR_FUNCTIONS(SidRun) };

class Maker {
public:
    Run r;
    double t = 0.2;
    void put(double at, int reg, int val) { r.writes.push_back({at, reg, val & 255}); }
    void freq(double at, int v, double hz) { const int f = int(std::min(65535.0, std::floor(hz * 16777216 / Clock + 0.5))); put(at, v * 7, f); put(at, v * 7 + 1, f >> 8); }
    void pw(double at, int v, double w) { const int x = int(w); put(at, v * 7 + 2, x); put(at, v * 7 + 3, x >> 8); }
    void ctl(double at, int v, int x) { put(at, v * 7 + 4, x); }
    void adsr(double at, int v, int ad, int sr) { put(at, v * 7 + 5, ad); put(at, v * 7 + 6, sr); }
    void cut(double at, double c) { const int x = int(std::max(0.0, std::min(2047.0, std::floor(c + 0.5)))); put(at, 21, x & 7); put(at, 22, x >> 3); }
    void res(double at, int q, int route) { put(at, 23, q << 4 | route); }
    void mode(double at, int m, int vol = 15) { put(at, 24, m | vol); }
    void reset(double at) { for (int i = 0; i < 24; i++) put(at, i, 0); mode(at, 0); }
    void begin(const char *id, const QString &name, const QString &hear) { reset(t); t += 0.06; r.tests.push_back({id, name, hear, t, t, {}}); }
    template <class F> void part(const QString &label, double dur, F f) { r.tests.last().parts.push_back({label, t, t + dur}); f(t, dur); t += dur; r.tests.last().t1 = t; }
    void tone(double at, double dur, int v, int wave, double hz) { freq(at, v, hz); pw(at, v, 2048); adsr(at, v, 0, 0xF0); ctl(at, v, wave | 1); ctl(at + dur - 0.02, v, wave); }
};

Run build()
{
    Maker k;
    const auto tr = [](const char *s) { return Text::tr(s); };
    k.reset(0);
    const double marker = k.r.marker = k.t;                  // three beeps at 1 kHz on all voices, so that one dead voice can't hide them
    for (const auto &[a, d] : {std::pair{0.0, 0.1}, {0.2, 0.1}, {0.4, 0.3}}) for (int v = 0; v < 3; v++) {
        k.freq(marker, v, 1000); k.pw(marker, v, 2048); k.adsr(marker, v, 0, 0xF0); k.ctl(marker + a, v, PUL | 1); k.ctl(marker + a + d, v, PUL);
    }
    k.t += 0.9;

    k.begin("voices", tr("Each voice alone"), tr("Dead or weak voices"));
    for (int v = 0; v < 3; v++) k.part(tr("Voice %1").arg(v + 1), .6, [&](double a, double d) { k.tone(a, d, v, SAW, 220); });
    k.begin("waves", tr("Basic waveforms"), tr("Tone of the plain sounds"));
    for (const auto &[n, x] : {std::pair{tr("Triangle"), int(TRI)}, {tr("Sawtooth"), int(SAW)}, {tr("Pulse"), int(PUL)}, {tr("Noise"), int(NOI)}}) { const int w = x; k.part(n, .6, [&](double a, double d) { k.tone(a, d, 0, w, w == NOI ? 1500 : 220); }); }
    k.begin("combined", tr("Combined waveforms"), tr("Two waveforms switched on together, where chips vary a lot"));
    for (const auto &[n, x] : {std::pair{tr("Triangle + sawtooth"), TRI | SAW}, {tr("Triangle + pulse"), TRI | PUL}, {tr("Sawtooth + pulse"), SAW | PUL}, {tr("All three"), TRI | SAW | PUL}}) { const int w = x; k.part(n, .6, [&](double a, double d) { k.tone(a, d, 0, w, 220); }); }
    k.begin("envelope", tr("Notes starting and fading"), tr("Plucks, swells and fade-outs"));
    k.part(tr("Pluck"), .8, [&](double a, double) { k.freq(a, 0, 330); k.adsr(a, 0, 0x08, 0x00); k.ctl(a, 0, TRI | 1); });
    k.part(tr("Swell"), .9, [&](double a, double) { k.ctl(a, 0, TRI); k.freq(a, 0, 220); k.adsr(a, 0, 0x90, 0xF6); k.ctl(a + .02, 0, SAW | 1); k.ctl(a + .6, 0, SAW); });
    k.part(tr("Long fade"), 1.1, [&](double a, double) { k.freq(a, 0, 440); k.adsr(a, 0, 0x00, 0xF9); k.ctl(a, 0, TRI | 1); k.ctl(a + .15, 0, TRI); });
    k.begin("sweep", tr("Filter opening on noise"), tr("How dull or bright each filter setting is"));
    k.part(tr("Filter off"), .4, [&](double a, double) { k.freq(a, 0, 3995); k.adsr(a, 0, 0, 0xF0); k.ctl(a, 0, NOI | 1); });
    for (int i = 1; i <= 12; i++) k.part(tr("Filter at %1").arg(int(std::floor(i * 2047 / 12.0 + .5))), .3, [&](double a, double) { k.cut(a, i * 2047 / 12.0); k.res(a, 0, 1); k.mode(a, 16); });
    k.part(tr("Full resonance at 1024"), .5, [&](double a, double) { k.cut(a, 1024); k.res(a, 15, 1); });
    k.begin("squelch", tr("Resonant bass sweep"), tr("The classic SID squelch"));
    k.part(tr("Up and down"), 3, [&](double a, double d) {
        for (int v = 0; v < 2; v++) { k.freq(a, v, v ? 110.6 : 55); k.adsr(a, v, 0, 0xF0); k.ctl(a, v, SAW | 1); }
        k.res(a, 15, 3); k.mode(a, 16);
        for (double x = 0; x < d - .02; x += .02) k.cut(a + x, 200 + 1700 * (1 - std::abs(2 * x / d - 1)));
    });
    k.begin("modes", tr("Band-pass and high-pass"), tr("Thin, nasal filter sounds"));
    for (const auto &[n, m] : {std::pair{tr("Band-pass"), 32}, {tr("High-pass"), 64}}) { const int w = m; k.part(n, 1.2, [&](double a, double d) {
        k.freq(a, 0, 110); k.adsr(a, 0, 0, 0xF0); k.ctl(a, 0, SAW | 1); k.res(a, 8, 1); k.mode(a, w);
        for (double x = 0; x < d - .02; x += .02) k.cut(a + x, 300 + 1500 * x / d);
    }); }
    k.begin("drive", tr("Loud chord through the filter"), tr("Growl and distortion"));
    k.part(tr("Chord"), 1.8, [&](double a, double d) {
        const double hz[] = {110, 164.8, 220};
        for (int v = 0; v < 3; v++) { k.freq(a, v, hz[v]); k.pw(a, v, 1500 + 300 * v); k.adsr(a, v, 0, 0xF0); k.ctl(a, v, (v == 1 ? SAW : PUL) | 1); }
        k.res(a, 10, 7); k.mode(a, 16);
        for (double x = 0; x < d - .02; x += .02) k.cut(a + x, 1100 + 500 * std::sin(x * 7));
    });
    k.begin("digi", tr("Sampled drums"), tr("Samples played through the volume register"));
    k.part(tr("Drums"), 1.2, [&](double a, double d) {
        quint32 s = 7; int last = -1;
        for (int i = 0; i < d * 6000 - 60; i++) {
            const double x = i / 6000.0, hit = std::fmod(x, .3); const int n = int(std::floor(x / .3)) % 2;
            s = quint32(quint64(double(s) * 1103515245.0 + 12345.0)) & 0x7FFFFFFF;   // rounded as in JavaScript
            const double y = n ? (s / double(0x7FFFFFFF) * 2 - 1) * std::exp(-hit * 18) : std::sin(2 * Pi * (60 * hit + 6 * (1 - std::exp(-hit * 30)))) * std::exp(-hit * 9);
            const int q = int(std::max(0.0, std::min(15.0, std::floor(7.5 + 7.4 * y + .5))));
            if (q != last) k.mode(a + x, 0, last = q);
        }
        k.mode(a + d - .005, 0);
    });
    k.begin("silence", tr("Silence"), tr("Hiss and leakage"));
    k.part(tr("Nothing playing"), 1, [&](double a, double) { for (int v = 0; v < 3; v++) { k.freq(a, v, 440 * (v + 1)); k.ctl(a, v, SAW); } });
    k.begin("tune", tr("Short tune"), tr("Everything working together"));
    k.part(tr("Tune"), 8, [&](double a, double d) {
        const auto hz = [](int n) { return 440 * std::pow(2.0, (n - 69) / 12.0); };
        const int roots[] = {45, 41, 36, 43}, chords[4][3] = {{69, 72, 76}, {69, 72, 77}, {67, 72, 76}, {67, 71, 74}};
        k.adsr(a, 0, 0x08, 0x26); k.adsr(a, 1, 0x09, 0xA6); k.res(a, 11, 3); k.mode(a, 16);
        for (int f = 0; f < d * 50 - 2; f++) {
            const double at = a + f / 50.0; const int bar = f / 50 % 4, step = f / 6, in6 = f % 6, beat = f % 25;
            k.freq(at, 0, hz(chords[bar][f % 3] + (step % 4 == 3 ? 12 : 0))); k.pw(at, 0, 2048 + 1500 * std::sin(f / 22.0));
            if (f % 12 == 0) k.ctl(at, 0, PUL | 1);
            if (f % 12 == 9) k.ctl(at, 0, PUL);
            if (in6 == 0) { k.freq(at, 1, hz(roots[bar] + (step % 2 ? 12 : 0))); k.ctl(at, 1, SAW | 1); }
            if (in6 == 4) k.ctl(at, 1, SAW);
            k.cut(at, 700 + 700 * (1 - std::cos(f / 64.0)) / 2 + (5 - in6) * 90);
            if (beat == 0) { k.adsr(at, 2, 0x06, 0); k.ctl(at, 2, PUL | 1); k.pw(at, 2, 2048); k.freq(at, 2, 180); }
            else if (beat < 5) k.freq(at, 2, 180 - beat * 30);
            else if (beat == 5) k.ctl(at, 2, PUL);
            else if (beat == 12) { k.adsr(at, 2, 0x07, 0); k.ctl(at, 2, NOI | 1); k.freq(at, 2, 2600); }
            else if (beat == 17) k.ctl(at, 2, NOI);
        }
    });
    k.reset(k.t);
    k.t += 0.2;
    std::stable_sort(k.r.writes.begin(), k.r.writes.end(), [](const Write &a, const Write &b) { return a.at < b.at; });
    k.r.seconds = k.t;
    k.r.samples = int(std::ceil(k.t * Rate));
    return k.r;
}
}

const Run &run() { static const Run r = build(); return r; }
int test(const char *id) { const auto &t = run().tests; for (int i = 0; i < t.size(); i++) if (!std::strcmp(t[i].id, id)) return i; return -1; }

QByteArray csv()
{
    QByteArray s = "time_us,register,value\n";
    for (const auto &w : run().writes) s += QByteArray::number(qint64(std::floor(w.at * 1e6 + .5))) + ',' + QByteArray::number(w.reg) + ',' + QByteArray::number(w.val) + '\n';
    return s;
}

quint32 hash() { quint32 h = 2166136261u; for (char c : csv()) h = (h ^ uchar(c)) * 16777619u; return h; }

// ================================================================ simulated chips, simplified
const std::vector<Demo> &demos()
{
    static const std::vector<Demo> d = [] {
        const Model a{false, 210, 13000, 1150, 190, 1.0, .35, .5, 1.6, 2.6, .55, 220, 1.6, .0022, .0012, 15000, {1, 1, 1}}, b{true, 30, 12500, 0, 1, 2.2, 0, .08, 4, 1.15, .95, 0, .08, .0006, .0001, 19000, {1, 1, 1}};
        std::vector<Demo> v{{"demo1", QT_TRANSLATE_NOOP("SidRun", "Demo 1, typical 6581"), "6581", "6581R4AR", "2286", a}, {"demo2", QT_TRANSLATE_NOOP("SidRun", "Demo 2, dark filter"), "6581", "6581R3", "4884", a},
                            {"demo3", QT_TRANSLATE_NOOP("SidRun", "Demo 3, bright filter"), "6581", "6581R4", "1186", a}, {"demo4", QT_TRANSLATE_NOOP("SidRun", "Demo 4, typical 8580"), "8580", "8580R5", "3390", b},
                            {"demo5", QT_TRANSLATE_NOOP("SidRun", "Demo 5, near twin of demo 4"), "8580", "8580R5", "1892", b}, {"demo6", QT_TRANSLATE_NOOP("SidRun", "Demo 6, voice 3 dead"), "6581", "6581", "0983", a}};
        Model &m2 = v[1].m, &m3 = v[2].m, &m5 = v[4].m, &m6 = v[5].m;
        m2.fMid = 1480; m2.fWid = 170; m2.fHi = 9000; m2.combGain = .4; m2.comb = 3.2; m2.dc = 1.9; m2.hiss = .003;
        m3.fMid = 880; m3.fWid = 200; m3.fHi = 16500; m3.combGain = .65; m3.dc = 1.35;
        m5.fHi = 12000; m5.combGain = .93; m5.hiss = .0007;
        m6.fMid = 1240; m6.dc = 1.75; m6.vg = {1, .97, 0};
        return v;
    }();
    return d;
}

std::vector<float> simulate(const Model &c, int seed, const std::atomic<bool> *stop)
{
    static constexpr int Steps[16] = {9, 32, 63, 95, 149, 220, 267, 313, 392, 977, 1954, 3126, 3907, 11720, 19532, 31251};
    constexpr int OS = 4, T = 48;
    constexpr double FS = Rate * OS, cyc = Clock / FS;
    const int samples = run().samples, N = samples * OS;
    std::vector<float> raw(static_cast<size_t>(N)), out(static_cast<size_t>(samples));
    quint32 rs = quint32(seed);
    const auto rnd = [&rs] { rs += 0x6D2B79F5; quint32 t = (rs ^ rs >> 15) * (1 | rs); t = (t + (t ^ t >> 7) * (61 | t)) ^ t; return (t ^ t >> 14) / 4294967296.0; };
    const auto cutoff = [&c](int reg) {
        if (c.is8580) return 30 + reg / 2047.0 * c.fHi;
        const auto s = [&c](double x) { return 1 / (1 + std::exp(-(x - c.fMid) / c.fWid)); };
        return c.fLo * std::pow(c.fHi / c.fLo, (s(reg) - s(0)) / (s(2047) - s(0)));
    };
    struct Voice { double ph = 0, cnt = 0; int f = 0, pw = 0, ctl = 0, env = 0, st = 2, ex = 0, nz = 0; quint32 lf = 0; } V[3];
    for (auto &v : V) v.lf = ((0x7FFFF8 ^ quint32(seed) * 7919) & 0x7FFFFF) | 1;
    int R[32] = {};
    double s1 = 0, s2 = 0, hx = 0, hy = 0, lp = 0, g0 = 0, k = 1.4;
    bool first = true;
    size_t e = 0;
    const auto &W = run().writes;
    const double hpA = std::exp(-2 * Pi * 16 / FS), lpA = 1 - std::exp(-2 * Pi * c.top / FS);
    for (int i = 0; i < N; i++) {
        if (!(i & 0xFFFF) && stop && *stop) return {};
        while (e < W.size() && W[e].at * FS <= i) {
            const int r = W[e].reg, x = W[e].val; e++; R[r] = x;
            if (r < 21) {
                Voice &v = V[r / 7]; const int q = r % 7, b = r - q;
                if (q < 2) v.f = R[b] | R[b + 1] << 8; else if (q < 4) v.pw = (R[b + 2] | R[b + 3] << 8) & 4095;
                else if (q == 4) { if ((x & 1) && !(v.ctl & 1)) v.st = 0; if (!(x & 1) && (v.ctl & 1)) v.st = 2; v.ctl = x; }
            } else if (r < 24) { g0 = Pi * std::min(20000.0, cutoff((R[21] & 7) | R[22] << 3)) / FS; k = 1 / (0.707 + (R[23] >> 4) / 15.0 * c.res); }
        }
        double fin = 0, dir = 0;
        for (int n = 0; n < 3; n++) {
            Voice &v = V[n]; const int b = n * 7; const double old = v.ph;
            v.ph = old + v.f * cyc; if (v.ph >= 16777216) v.ph -= 16777216;
            const int p = int(v.ph), sus = (R[b + 6] >> 4) * 17;
            v.cnt += cyc; const double per = Steps[v.st == 0 ? R[b + 5] >> 4 : v.st == 1 ? R[b + 5] & 15 : R[b + 6] & 15];
            if (v.cnt >= per) {
                v.cnt -= per; if (v.cnt >= per) v.cnt = 0;
                if (v.st == 0) { if (++v.env >= 255) { v.env = 255; v.st = 1; } }
                else { const int E = v.env, d = E > 93 ? 1 : E > 54 ? 2 : E > 26 ? 4 : E > 14 ? 8 : E > 6 ? 16 : 30; if (++v.ex >= d) { v.ex = 0; if (E > (v.st == 1 ? sus : 0)) v.env--; } }
            }
            const int wv = v.ctl >> 4;
            if (wv & 8) {
                int steps = int(std::floor((old + v.f * cyc + 524288) / 1048576)) - int(std::floor((old + 524288) / 1048576));
                while (steps-- > 0) v.lf = (v.lf << 1 | ((v.lf >> 22 ^ v.lf >> 17) & 1)) & 0x7FFFFF;
                const quint32 L = v.lf; v.nz = int((L >> 20 & 1) << 11 | (L >> 18 & 1) << 10 | (L >> 14 & 1) << 9 | (L >> 11 & 1) << 8 | (L >> 9 & 1) << 7 | (L >> 5 & 1) << 6 | (L >> 2 & 1) << 5 | (L & 1) << 4);
            }
            if (!v.env && c.leak == 0) continue;
            int w = 4095, cnt = 0;
            if (wv & 1) { w &= (p & 0x800000 ? ~p : p) >> 11 & 4095; cnt++; }
            if (wv & 2) { w &= p >> 12; cnt++; }
            if (wv & 4) { w &= (p >> 12) >= v.pw ? 4095 : 0; cnt++; }
            if (wv & 8) { w = v.nz; cnt = 1; }
            if (!cnt) continue;
            double o = w;
            if (cnt > 1) o = 4095 * c.combGain * std::pow(o / 4095, c.comb);
            const double y = (o - 2048 + c.wdc) / 2048 * (v.env / 255.0 + c.leak) * c.vg[size_t(n)];
            if (R[23] >> n & 1) fin += y; else dir += y;
        }
        const int m = R[24];
        double o = dir;
        if ((m & 0x70) || (R[23] & 7)) {
            const double g = g0 * (1 + c.fdist * std::max(-.8, std::min(1.5, s1))), a1 = 1 / (1 + g * (g + k)), v3 = std::tanh(fin * c.drive) / c.drive - s2;
            const double v1 = a1 * s1 + a1 * g * v3, v2 = s2 + g * v1, hp = fin - k * v1 - v2;
            s1 = std::max(-c.clip, std::min(c.clip, 2 * v1 - s1)); s2 = 2 * v2 - s2;
            if (m & 16) o += v2;
            if (m & 32) o += v1;
            if (m & 64) o += hp;
        }
        o = (o + c.dc) * (m & 15) / 15 * .2;
        if (first) { hx = o; first = false; }
        hy = hpA * (hy + o - hx); hx = o;
        lp += lpA * (hy - lp);
        raw[size_t(i)] = float(lp + (rnd() - .5) * 1.4 * c.hiss);
    }
    double fir[T], sum = 0;
    for (int i = 0; i < T; i++) { const double x = i - (T - 1) / 2.0, a = Pi * x * .225; fir[i] = std::sin(a) / a * (.54 - .46 * std::cos(2 * Pi * i / (T - 1))); sum += fir[i]; }
    for (int i = 0; i < samples; i++) { double s = 0; const int b = i * OS - T / 2; if (b >= 0 && b + T < N) for (int j = 0; j < T; j++) s += raw[size_t(b + j)] * fir[j] / sum; out[size_t(i)] = float(s); }
    return out;
}

// ================================================================ analysis
namespace {
constexpr int FftN = 2048, Hop = 512;
using Band = std::array<double, Bands>;
double dB(double p) { return 10 * std::log10(p + 1e-12); }

struct Ear {                                                 // 36 bands evenly spaced on the ear's own scale, 45 Hz to 15 kHz, with B-weighting
    std::array<double, Bands + 1> edge; Band mid; std::array<std::vector<std::pair<int, double>>, Bands> bins; std::vector<double> hann, cosT, sinT;
    Ear()
    {
        const auto E = [](double f) { return 21.4 * std::log10(1 + .00437 * f); };
        const double a = E(45), b = E(15000), hz = double(Rate) / FftN;
        for (int i = 0; i <= Bands; i++) edge[size_t(i)] = (std::pow(10, (a + (b - a) * i / Bands) / 21.4) - 1) / .00437;
        for (size_t i = 0; i < Bands; i++) {
            mid[i] = std::sqrt(edge[i] * edge[i + 1]);
            for (int k = 1; k < FftN / 2; k++) {
                const double o = std::min(edge[i + 1], (k + .5) * hz) - std::max(edge[i], (k - .5) * hz), f = k * hz;
                const double w = 20 * std::log10(148693636 * f * f * f / ((f * f + 424.36) * std::sqrt(f * f + 25122.25) * (f * f + 148693636))) + .17;
                if (o > 0) bins[i].push_back({k, o / hz * std::pow(10, w / 10)});
            }
        }
        for (int i = 0; i < FftN; i++) hann.push_back(.5 - .5 * std::cos(2 * Pi * i / FftN));
        for (int i = 0; i < FftN / 2; i++) { cosT.push_back(std::cos(-2 * Pi * i / FftN)); sinT.push_back(std::sin(-2 * Pi * i / FftN)); }
    }
};
const Ear &ear() { static const Ear e; return e; }

void fft(std::vector<double> &re, std::vector<double> &im)
{
    const Ear &w = ear();
    for (int i = 1, j = 0; i < FftN; i++) { int b = FftN >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) { std::swap(re[size_t(i)], re[size_t(j)]); std::swap(im[size_t(i)], im[size_t(j)]); } }
    for (int len = 2; len <= FftN; len <<= 1) for (int i = 0, h = len / 2; i < FftN; i += len) for (int k = 0; k < h; k++) {
        const size_t p = size_t(i + k), q = p + size_t(h), t = size_t(k * (FftN / len));
        const double c = w.cosT[t], s = w.sinT[t], xr = re[q] * c - im[q] * s, xi = re[q] * s + im[q] * c;
        re[q] = re[p] - xr; im[q] = im[p] - xi; re[p] += xr; im[p] += xi;
    }
}

Band bandsAt(const std::vector<float> &x, int at)
{
    static thread_local std::vector<double> re, im;
    re.assign(FftN, 0); im.assign(FftN, 0);
    for (int i = 0; i < FftN; i++) if (at + i >= 0 && size_t(at + i) < x.size()) re[size_t(i)] = x[size_t(at + i)] * ear().hann[size_t(i)];
    fft(re, im);
    Band o{};
    for (size_t b = 0; b < Bands; b++) for (const auto &[k, w] : ear().bins[b]) o[b] += (re[size_t(k)] * re[size_t(k)] + im[size_t(k)] * im[size_t(k)]) * 16 / (3.0 * FftN * FftN) * w;
    return o;
}
}

int frameAt(double t) { return int(std::floor(t * Rate / Hop + .5)); }
double bandHz(int b) { return ear().mid[size_t(b)]; }
bool usesFilter(int t) { const char *id = run().tests[t].id; for (const char *f : {"sweep", "squelch", "modes", "drive", "tune"}) if (!std::strcmp(id, f)) return true; return false; }

Analysis analyse(const std::vector<float> &pcm)
{
    Analysis r;
    const int F = r.frames = int((pcm.size() + Hop - 1) / Hop);
    std::vector<Band> pow(static_cast<size_t>(F));
    for (int f = 0; f < F; f++) pow[size_t(f)] = bandsAt(pcm, f * Hop - FftN / 2);
    r.lev.resize(size_t(F) * Bands);
    for (int f = 0; f < F; f++) for (size_t b = 0; b < Bands; b++) {   // over about 80 ms, roughly how the ear blurs time
        double s = 0; int n = 0;
        for (int d = -3; d <= 3; d++) if (f + d >= 0 && f + d < F) { s += pow[size_t(f + d)][b]; n++; }
        r.lev[size_t(f) * Bands + b] = float(dB(s / n));
    }
    const auto &tests = run().tests;
    const int sweep = test("sweep"), silence = test("silence"), waves = test("waves");
    for (int t = 0; t < tests.size(); t++) for (int i = 0; i < tests[t].parts.size(); i++) {   // noise never matches moment by moment, so each steady part gets its average
        if (t != sweep && t != silence && !(t == waves && i == 3)) continue;
        const int a = frameAt(tests[t].parts[i].t0) + 3, z = std::min(F - 3, frameAt(tests[t].parts[i].t1) - 3);
        for (size_t b = 0; b < Bands; b++) { double s = 0; for (int f = a; f < z; f++) s += pow[size_t(f)][b]; s = dB(s / (z - a)); for (int f = a - 3; f < z + 3; f++) r.lev[size_t(f) * Bands + b] = float(s); }
    }
    const auto mean = [&](const Part &p) { Band o{}; const int a = frameAt(p.t0 + .06), z = std::max(a + 1, frameAt(p.t1 - .06)); for (int f = a; f < z && f < F; f++) for (size_t b = 0; b < Bands; b++) o[b] += pow[size_t(f)][b] / (z - a); return o; };
    const auto level = [&](const Part &p) { double s = 0; for (double x : mean(p)) s += x; return dB(s); };
    const auto part = [&](const char *id, int i) -> const Part & { return tests[test(id)].parts[i]; };
    Measured &M = r.m;
    M.saw = level(part("waves", 1));
    for (int i = 0; i < 3; i++) M.voices[size_t(i)] = level(part("voices", i));
    for (int i = 0; i < 4; i++) M.comb[size_t(i)] = level(part("combined", i)) - M.saw;
    M.digi = level(part("digi", 0)) - M.saw;
    M.hiss = level(part("silence", 0)) - M.saw;
    const Band open = mean(part("sweep", 0));                // the filter: a two-pole low-pass fitted to filtered noise against noise without filter
    for (int i = 1; i <= 12; i++) {
        const Band m = mean(part("sweep", i));
        Band q; for (size_t b = 0; b < Bands; b++) q[b] = dB(m[b]) - dB(open[b]);
        double best = 1e9, fc = 0;
        for (double f = 80; f < 20000; f *= 1.03) {
            Band h; double g = 0, wt = 0, er = 0;
            for (size_t b = 0; b < Bands; b++) h[b] = -dB(1 + std::pow(ear().mid[b] / f, 4));
            for (size_t b = 3; b < Bands; b++) if (q[b] > -30) { const double w = h[b] > -25 ? 1 : .15; g += (q[b] - h[b]) * w; wt += w; }
            if (wt > 0) g /= wt;
            for (size_t b = 3; b < Bands; b++) if (q[b] > -30) er += std::min(100.0, (q[b] - g - h[b]) * (q[b] - g - h[b]));
            if (er < best) { best = er; fc = f; }
        }
        M.cut.push_back({int(std::floor(i * 2047 / 12.0 + .5)), fc});
    }
    const Band on = mean(part("sweep", 13)), off = mean(part("sweep", 6));   // resonance: how far it lifts the sound above the same setting without it
    M.res = -99;
    const auto up = [&](size_t b) { return dB(on[b]) - dB(off[b]); };
    for (size_t b = 3; b < Bands - 1; b++) if (dB(open[b]) - dB(off[b]) < 20) M.res = std::max(M.res, (up(b - 1) + up(b) + up(b + 1)) / 3);
    return r;
}

double cutAt(const Measured &m, int reg)
{
    if (m.cut.size() < 2) return 0;
    size_t i = 1;
    while (i + 1 < m.cut.size() && m.cut[i].reg < reg) i++;
    const Cut &a = m.cut[i - 1], &b = m.cut[i];
    return a.hz * std::pow(b.hz / a.hz, double(reg - a.reg) / (b.reg - a.reg));
}

QStringList dead(const Measured &m)
{
    QStringList l;
    const double top = *std::max_element(m.voices.begin(), m.voices.end());
    for (size_t i = 0; i < 3; i++) if (top - m.voices[i] > 25) l << QString::number(i + 1);
    return l;
}

namespace {
double matchGain(const Analysis &a, const Analysis &b, bool filterToo)   // puts both chips at the same typical level
{
    std::vector<double> d;
    const auto &tests = run().tests;
    const int F = std::min(a.frames, b.frames);
    for (int t = 0; t < tests.size(); t++) {
        if (t == test("silence") || t == test("digi") || (!filterToo && usesFilter(t))) continue;
        for (int f = frameAt(tests[t].t0 + .05); f < std::min(F, frameAt(tests[t].t1 - .05)); f += 4) {
            double x = 0, y = 0;
            for (size_t k = size_t(f) * Bands; k < size_t(f + 1) * Bands; k++) { x += std::pow(10, a.lev[k] / 10); y += std::pow(10, b.lev[k] / 10); }
            if (dB(x) > -45 && dB(y) > -45) d.push_back(dB(x) - dB(y));
        }
    }
    std::sort(d.begin(), d.end());
    return d.empty() ? 0 : d[d.size() / 2];
}

struct Map { std::vector<float> D, W; };
Map map(const Analysis &a, const Analysis &b, double gain, int F)   // B minus A in dB, without what is too quiet or drowned out
{
    Map m{std::vector<float>(size_t(F) * Bands), std::vector<float>(size_t(F) * Bands)};
    for (size_t f = 0; f < size_t(F); f++) {
        double pk = -200;
        for (size_t k = f * Bands; k < (f + 1) * Bands; k++) pk = std::max({pk, double(a.lev[k]), b.lev[k] + gain});
        const double fl = std::max(-84.0, pk - 45);
        for (size_t k = f * Bands; k < (f + 1) * Bands; k++) { const double x = std::max(fl, double(a.lev[k])), y = std::max(fl, b.lev[k] + gain); m.D[k] = float(y - x); m.W[k] = float(std::pow(2, (std::max(x, y) - pk) / 10) * std::pow(2, (pk + 20) / 20)); }
    }
    return m;
}
}

Difference compare(const Analysis &a, const Analysis &b, bool filterToo)
{
    Difference r;
    const int F = r.frames = std::min(a.frames, b.frames);
    r.gain = matchGain(a, b, filterToo);
    const Map m = map(a, b, r.gain, F);
    const auto score = [&](double t0, double t1) { double s = 0, w = 0; for (size_t k = size_t(frameAt(t0)) * Bands; k < size_t(std::min(F, frameAt(t1))) * Bands; k++) { const double d = std::min(24.0, double(std::abs(m.D[k]))); s += m.W[k] * d * d; w += m.W[k]; } return w > 0 ? std::sqrt(s / w) : 0; };
    double sum = 0; int n = 0;
    for (int t = 0; t < run().tests.size(); t++) {
        const Test &T = run().tests[t];
        const bool in = filterToo || !usesFilter(t);
        r.score.push_back(in ? score(T.t0, T.t1) : -1);
        r.parts.push_back({});
        for (const auto &p : T.parts) r.parts.back().push_back(in ? score(p.t0 + .04, p.t1) : -1);
        if (!in) continue;
        sum += r.score.back() * r.score.back(); n++;
        if (r.top < 0 || r.score.back() > r.score[size_t(r.top)]) r.top = t;
    }
    r.overall = std::sqrt(sum / n);
    return r;
}

QString word(double s) { return s < 0 ? Text::tr("Left out") : s < 1.5 ? Text::tr("Hard to hear") : s < 3 ? Text::tr("Slight") : s < 6 ? Text::tr("Clearly heard") : Text::tr("Obvious"); }

QVector<Finding> findings(const Analysis &A, const Analysis &B, const Difference &d, bool filterToo)
{
    const Measured &a = A.m, &b = B.m;
    QVector<Finding> out;
    const auto add = [&out](double size, const QString &text, const char *id, int part = -1) { out.push_back({size, text, test(id), part}); };
    const auto n = [](double x) { return QString::number(std::abs(x), 'f', 0); };
    const auto hz = [](double x) { return x >= 1000 ? QString("%1 kHz").arg(x / 1000, 0, 'f', 1) : QString("%1 Hz").arg(std::floor(x / 10 + .5) * 10); };
    const double ta = *std::max_element(a.voices.begin(), a.voices.end()), tb = *std::max_element(b.voices.begin(), b.voices.end());
    bool gone = false;
    for (size_t i = 0; i < 3; i++) {
        const bool da = ta - a.voices[i] > 25, db = tb - b.voices[i] > 25;
        const double x = (b.voices[i] - tb) - (a.voices[i] - ta);
        const int v = int(i) + 1;
        if (da != db) { gone = true; add(50, Text::tr("Voice %1 is dead on %2, so any part it plays goes missing.").arg(v).arg(da ? "A" : "B"), "voices", int(i)); }
        else if (!da && std::abs(x) > 1.5) add(std::abs(x), (x > 0 ? Text::tr("Voice %1 is %2 dB stronger on B, compared with its other voices.") : Text::tr("Voice %1 is %2 dB weaker on B, compared with its other voices.")).arg(v).arg(n(x)), "voices", int(i));
    }
    if (filterToo) {
        const double ca = cutAt(a, 1024), cb = cutAt(b, 1024), oct = std::log2(cb / ca), r = b.res - a.res;
        if (std::abs(oct) > .15) add(std::abs(oct) * 6, (oct < 0 ? Text::tr("Filtered sounds are duller on B. Half way up, its filter lets through up to %1, against %2 on A.") : Text::tr("Filtered sounds are brighter on B. Half way up, its filter lets through up to %1, against %2 on A.")).arg(hz(cb), hz(ca)), "sweep", 6);
        if (std::abs(r) > 2.5) add(std::abs(r), r > 0 ? Text::tr("Resonance is sharper on B, so sweeps squelch more.") : Text::tr("Resonance is softer on B, so sweeps squelch less."), "squelch");
    }
    const double g = b.digi - a.digi, h = b.hiss - a.hiss;
    if (std::abs(g) > 1.5) add(std::abs(g), (g > 0 ? Text::tr("Sampled drums are %1 dB louder on B.") : Text::tr("Sampled drums are %1 dB quieter on B.")).arg(n(g)), "digi");
    int ci = 0; double cd = 0;
    for (size_t i = 0; i < 4; i++) { const double q = std::max(-45.0, b.comb[i]) - std::max(-45.0, a.comb[i]); if (std::abs(q) > std::abs(cd)) { cd = q; ci = int(i); } }
    if (std::abs(cd) > 1.5) add(std::min(20.0, std::abs(cd)), (cd > 0 ? Text::tr("%1 played together: %2 dB louder on B.") : Text::tr("%1 played together: %2 dB quieter on B.")).arg(ci == 3 ? Text::tr("Triangle, sawtooth and pulse") : run().tests[test("combined")].parts[ci].label, n(cd)), "combined", ci);
    if (std::abs(h) > 3 && std::max(a.hiss, b.hiss) > -58) add(std::abs(h) * .5, (h > 0 ? Text::tr("Background hiss is %1 dB higher on B.") : Text::tr("Background hiss is %1 dB lower on B.")).arg(n(h)), "silence");
    const Map m = map(A, B, d.gain, d.frames);
    const Part &w = run().tests[test("waves")].parts[1];
    const auto region = [&](double lo, double hi) { double s = 0, q = 0; for (int f = frameAt(w.t0 + .05); f < std::min(d.frames, frameAt(w.t1 - .05)); f++) for (size_t k = 0; k < Bands; k++) if (ear().mid[k] >= lo && ear().mid[k] < hi) { const size_t i = size_t(f) * Bands + k; s += double(m.W[i]) * m.D[i]; q += m.W[i]; } return q > 0 ? s / q : 0; };
    const double tr = region(4000, 2e4) - region(200, 2000);
    if (std::abs(tr) > 1) add(std::abs(tr) * 1.5, (tr > 0 ? Text::tr("Plain waveforms have %1 dB more treble on B, before the filter is used.") : Text::tr("Plain waveforms have %1 dB less treble on B, before the filter is used.")).arg(n(tr)), "waves", 1);
    const double cv = d.score[size_t(test("drive"))];
    if (cv > 2.5 && !gone) add(cv * .8, cv > 5 ? Text::tr("The loud filtered chord has a very different growl.") : Text::tr("The loud filtered chord has a noticeably different growl."), "drive");
    std::stable_sort(out.begin(), out.end(), [](const Finding &x, const Finding &y) { return x.size > y.size; });
    return out;
}

// ================================================================ recordings
Aligned align(const std::vector<float> &x)
{
    constexpr int hop = 220;
    const int n = int(x.size() / hop) - 2, len = int(std::floor(.85 * Rate / hop + .5));
    std::vector<float> on(size_t(std::max(0, n))), en(on.size());
    const double c = 2 * std::cos(2 * Pi * 1000 / Rate);
    for (int i = 0; i < n; i++) {
        double s1 = 0, s2 = 0, e = 0;
        for (int j = 0; j < 441; j++) { const double v = x[size_t(i * hop + j)], s = v + c * s1 - s2; s2 = s1; s1 = s; e += v * v; }
        const double p = (s1 * s1 + s2 * s2 - c * s1 * s2) * 2 / 441;
        on[size_t(i)] = e > 1e-4 ? float(std::min(1.0, p / e)) : 0; en[size_t(i)] = float(e);
    }
    std::vector<int> tpl;
    double pos = 0, neg = 0, best = -9; int at = 0;
    for (int i = 0; i < len; i++) { const double t = double(i) * hop / Rate; const int v = t < .095 || (t > .2 && t < .295) || (t > .4 && t < .695) ? 1 : (t > .11 && t < .19) || (t > .31 && t < .39) || t > .72 ? -1 : 0; tpl.push_back(v); pos += v > 0; neg += v < 0; }
    for (int i = 0; i + len < n; i++) {
        double a = 0, b = 0, m = 0;
        for (int j = 0; j < len; j++) m = std::max(m, double(en[size_t(i + j)]));
        for (int j = 0; j < len; j++) if (tpl[size_t(j)] && en[size_t(i + j)] > .05 * m) (tpl[size_t(j)] > 0 ? a : b) += on[size_t(i + j)];
        const double q = a / pos - b / neg;
        if (q > best) { best = q; at = i; }
    }
    Aligned r;
    if (best < .5) { r.error = Text::tr("The three start beeps were not found. The recording must be of the whole test run, with the beeps at the start."); return r; }
    float pk = 0;
    const auto abs = [&x](int i) { return i >= 0 && size_t(i) < x.size() ? std::abs(x[size_t(i)]) : 0.f; };
    for (int i = at * hop; i < at * hop + 4000; i++) pk = std::max(pk, abs(i));
    int i0 = std::max(0, at * hop - 700);
    while (size_t(i0) < x.size() && abs(i0) < pk * .25f) i0++;
    const int start = i0 - int(std::floor(run().marker * Rate + .5)), need = int(std::floor((run().seconds - .25) * Rate + .5)), have = int(x.size()) - start;
    if (have < need) { r.error = Text::tr("The recording stops %1 seconds before the test run ends.").arg(double(need - have) / Rate, 0, 'f', 1); return r; }
    int clip = 0;
    for (int i = 0; i < run().samples; i++) { const int k = start + i; const float v = k >= 0 && size_t(k) < x.size() ? x[size_t(k)] : 0; r.pcm.push_back(v); clip += std::abs(v) > .995f; }
    r.clipped = clip > 50;
    return r;
}

std::vector<float> resample(const std::vector<float> &x, double from)
{
    if (from == Rate || x.empty()) return x;
    const double step = from / Rate, cut = std::min(1.0, 1 / step);   // windowed sinc, so that nothing folds back
    const int half = int(std::ceil(16 / cut));
    std::vector<float> r(size_t(double(x.size()) / step));
    constexpr int Table = 512;
    std::vector<double> k(size_t(half * Table + 2));
    for (size_t i = 0; i < k.size(); i++) { const double t = double(i) / Table, a = Pi * t * cut; k[i] = t >= half ? 0 : (i ? std::sin(a) / a : 1) * cut * (.5 + .5 * std::cos(Pi * t / half)); }
    for (size_t i = 0; i < r.size(); i++) {
        const double at = double(i) * step; const qint64 m = qint64(at);
        double s = 0;
        for (qint64 j = std::max<qint64>(0, m - half + 1); j <= std::min<qint64>(qint64(x.size()) - 1, m + half); j++) s += x[size_t(j)] * k[size_t(std::abs(double(j) - at) * Table)];
        r[i] = float(s);
    }
    return r;
}

bool readWav(const QByteArray &f, std::vector<float> *mono, int *rate, QString *err)
{
    const auto no = [err] { *err = Text::tr("That is not a WAV file the app can read. Save it as WAV with 16, 24 or 32 bits."); return false; };
    const auto u16 = [&f](qsizetype i) { return qFromLittleEndian<quint16>(f.constData() + i); };
    const auto u32 = [&f](qsizetype i) { return qFromLittleEndian<quint32>(f.constData() + i); };
    if (f.size() < 44 || !f.startsWith("RIFF") || f.mid(8, 4) != "WAVE") return no();
    int fmt = 0, ch = 0, bits = 0;
    for (qsizetype at = 12; at + 8 <= f.size();) {
        const QByteArray id = f.mid(at, 4);
        const qsizetype have = f.size() - at - 8, size = std::min<qsizetype>(u32(at + 4), have);
        at += 8;
        if (id == "fmt " && size >= 16) { fmt = u16(at); ch = u16(at + 2); *rate = int(u32(at + 4)); bits = u16(at + 14); if (fmt == 0xFFFE && size >= 26) fmt = u16(at + 24); }
        else if (id == "data") {
            const bool pcm = fmt == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32), flt = fmt == 3 && bits == 32;
            if (!(pcm || flt) || ch < 1 || ch > 16 || *rate < 8000 || *rate > 384000) return no();
            const int b = bits / 8;
            const qsizetype n = size / (b * ch);
            if (n > qsizetype(*rate) * 600) { *err = Text::tr("That recording is longer than 10 minutes."); return false; }
            mono->assign(size_t(n), 0);
            for (qsizetype i = 0; i < n; i++) for (int c = 0; c < ch; c++) {
                const char *p = f.constData() + at + (i * ch + c) * b;
                double v;
                if (flt) { float q; const quint32 raw = qFromLittleEndian<quint32>(p); std::memcpy(&q, &raw, 4); v = std::isfinite(q) ? q : 0; }
                else v = b == 1 ? (uchar(*p) - 128) / 128.0 : b == 2 ? qFromLittleEndian<qint16>(p) / 32768.0 : b == 3 ? qint32(quint32(uchar(p[0])) << 8 | quint32(uchar(p[1])) << 16 | quint32(uchar(p[2])) << 24) / 2147483648.0 : qFromLittleEndian<qint32>(p) / 2147483648.0;
                (*mono)[size_t(i)] += float(v / ch);
            }
            return true;
        }
        at += size + (size & 1);
    }
    return no();
}

QByteArray wav(const std::vector<qint16> &pcm, size_t from, size_t count, double gain)
{
    from = std::min(from, pcm.size());
    count = std::min(count, pcm.size() - from);
    QByteArray h(44, '\0');
    const quint32 n = quint32(count * 2);
    const auto u32 = [&h](int at, quint32 v) { qToLittleEndian(v, h.data() + at); };
    std::memcpy(h.data(), "RIFF", 4); u32(4, 36 + n); std::memcpy(h.data() + 8, "WAVEfmt ", 8); u32(16, 16); u32(20, 1 | 1 << 16); u32(24, Rate); u32(28, Rate * 2); u32(32, 2 | 16 << 16); std::memcpy(h.data() + 36, "data", 4); u32(40, n);
    QByteArray d(qsizetype(n), Qt::Uninitialized);
    for (size_t i = 0; i < count; i++) qToLittleEndian(qint16(std::max(-32767.0, std::min(32767.0, pcm[from + i] * gain))), d.data() + i * 2);
    return h + d;
}
}
