// Comparing C64 sound chips by ear and by numbers. Taken over from github.com/admech1/sid-tester (SID chip compare 0.1.1, software/src/engine.js): the 33 second list of register writes that
// every chip plays, the simplified simulated chips, the analysis in 36 bands of the ear and the plain-word findings. The list must stay exactly the same, or older
// recordings can't be compared any more; hash() is checked by ATXOVP_TEST_SID.
#pragma once
#include <QCoreApplication>
#include <QString>
#include <QVector>
#include <array>
#include <atomic>
#include <vector>

namespace SidRun {
constexpr int Rate = 44100;                                  // of all recordings
constexpr double Clock = 985248;                             // PAL C64: the chip's clock while it plays the list
struct Write { double at; int reg, val; };                   // seconds
struct Part { QString label; double t0, t1; };
struct Test { const char *id; QString name, hear; double t0, t1; QVector<Part> parts; };
struct Run { std::vector<Write> writes; QVector<Test> tests; double marker, seconds; int samples; };
const Run &run();
quint32 hash();                                              // of the list as microseconds, register, value
QByteArray csv();
int test(const char *id);

struct Model {                                               // a simulated chip, for trying things out only
    bool is8580; double fLo, fHi, fMid, fWid, res, fdist, drive, clip, comb, combGain, wdc, dc, hiss, leak, top; std::array<double, 3> vg;
};
struct Demo { const char *id, *name, *type, *marking, *date; Model m; };
const std::vector<Demo> &demos();
std::vector<float> simulate(const Model &c, int seed, const std::atomic<bool> *stop = nullptr);

enum { Bands = 36 };
struct Cut { int reg; double hz; };
struct Measured { double saw = 0, digi = 0, hiss = 0, res = 0; std::array<double, 3> voices{}; std::array<double, 4> comb{}; std::vector<Cut> cut; };
struct Analysis { int frames = 0; std::vector<float> lev; Measured m; };
Analysis analyse(const std::vector<float> &pcm);
double cutAt(const Measured &m, int reg);                    // Hz the low-pass lets through at a filter setting
double bandHz(int band);
int frameAt(double t);
QStringList dead(const Measured &m);                         // voices, 1 to 3

struct Difference { double gain = 0, overall = 0; int frames = 0, top = -1; std::vector<double> score; std::vector<std::vector<double>> parts; };   // in dB; top = the test that differs most; -1 = left out
bool usesFilter(int test);
Difference compare(const Analysis &a, const Analysis &b, bool filterToo);   // filterToo = false: other filter capacitors, so those tests say nothing about the chips
QString word(double score);
struct Finding { double size; QString text; int test, part; };
QVector<Finding> findings(const Analysis &a, const Analysis &b, const Difference &d, bool filterToo);

struct Aligned { QString error; std::vector<float> pcm; bool clipped = false; };
Aligned align(const std::vector<float> &x);                  // finds the three start beeps in a recording and cuts out the run
std::vector<float> resample(const std::vector<float> &x, double from);
bool readWav(const QByteArray &file, std::vector<float> *mono, int *rate, QString *err);
QByteArray wav(const std::vector<qint16> &pcm, size_t from, size_t count, double gain = 1);
}
