// CI test of rommerge.h with made-up images. With two arguments (two 64 KB dumps) it runs on real ones.
#include "../src/rommerge.h"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <random>
using Img = std::vector<uint8_t>;
static int fails = 0;
static void expect(const char *what, RomMerge::Event got, RomMerge::Event want)
{
    std::printf("%s %s\n", got == want ? "ok  " : "FAIL", what);
    fails += got != want;
}
static RomMerge::Event run(const Img &pc, const Img &stored, int covStep, int start, int count, int noisePercent = 0)
{
    RomMerge m;
    m.begin(true);
    std::mt19937 r(7);
    for (int i = 0; i < count; i++) {
        const uint16_t a = uint16_t(start + i);
        uint8_t d = pc[a];
        if (int(r() % 100) < noisePercent) d ^= 0x10;
        const auto e = m.check(a, d, covStep && a % covStep == 0, stored[a]);
        if (e != RomMerge::None) return m.takePending().size() == size_t(i + 1) ? e : RomMerge::None;   // nothing lost
    }
    return RomMerge::None;
}
int main(int argc, char **argv)
{
    std::mt19937 r(1);
    Img a(65536), b(65536);
    for (auto &x : a) x = uint8_t(r());
    for (auto &x : b) x = uint8_t(r());
    if (argc == 3)
        for (int k = 0; k < 2; k++) {
            std::ifstream f(argv[k + 1], std::ios::binary);
            Img v((std::istreambuf_iterator<char>(f)), {});
            if (v.size() != 65536) { std::puts("need two 64 KB files"); return 2; }
            (k ? b : a) = v;
        }
    expect("same PC", run(a, a, 1, 0xE000, 8192), RomMerge::Confirmed);
    expect("same PC, 5 % bad reads", run(a, a, 1, 0xE000, 8192, 5), RomMerge::Confirmed);
    expect("same PC, image 1/4 known", run(a, a, 4, 0xE000, 8192), RomMerge::Confirmed);
    expect("other PC", run(b, a, 1, 0xE000, 8192), RomMerge::NewImage);
    expect("other PC, no overlap", run(b, a, 0, 0x4000, 32768), RomMerge::NewImage);
    expect("bus not driven (all FF)", run(Img(65536, 0xFF), a, 1, 0, 65536), RomMerge::None);
    RomMerge m;
    m.begin(false);
    expect("nothing stored: merge at once", m.confirmed() ? RomMerge::Confirmed : RomMerge::None, RomMerge::Confirmed);
    std::puts(fails ? "FAILED" : "all passed");
    return fails ? 1 : 0;
}
