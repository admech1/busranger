// boot_images KERNEL.SYS COMMAND.COM AUTOEXEC.BAT OUTDIR: one image of every size that starts FreeDOS, some with the kernel in pieces (tests/check_boot.sh)
#include "../src/fatimage.h"
#include <cstdio>
namespace fs = std::filesystem;
int main(int argc, char **argv)
{
    if (argc < 5) return 2;
    std::string err;
    const auto die = [&err](const char *t) { std::printf("%s: %s\n", t, err.c_str()); return 1; };
    std::vector<std::pair<std::string, FatFormat>> l;
    for (uint32_t kb : {160, 180, 320, 360, 720, 1200, 1440, 2880}) { FatFormat f; FatFormat::floppy(kb, f); l.push_back({"f" + std::to_string(kb), f}); }
    for (uint32_t mb : {10, 20, 40, 120, 504}) l.push_back({"h" + std::to_string(mb), FatFormat::disk(mb)});
    for (auto &x : l) for (int pieces = 0; pieces < 2; pieces++) {
        if (pieces && x.second.bytes() < 700000) continue;
        const fs::path f = fs::path(argv[4]) / (x.first + (pieces ? "p" : "") + ".img");
        FatImage i;
        if (!FatImage::create(f, x.second, err) || !i.open(f, true, err)) return die("create");
        if (i.makeBootable(err)) return die("must refuse without a kernel");
        if (pieces) {                                             // holes of 1 cluster at the front: the kernel falls into them
            const fs::path t = fs::path(argv[4]) / "tiny";
            { std::ofstream o(t); o << "x"; }
            for (int k = 0; k < 12; k++) if (!i.add(FatImage::Root, t, "T" + std::to_string(k), false, err)) return die("add");
            std::vector<FatEntry> e;
            i.list(FatImage::Root, e, err);
            for (const auto &y : e) if (y.name[0] == 'T' && (y.name.back() - '0') % 2 == 0 && !i.remove(FatImage::Root, y, err)) return die("remove");
        }
        const char *n[] = {"KERNEL.SYS", "COMMAND.COM", "AUTOEXEC.BAT"};
        for (int k = 0; k < 3; k++) if (!i.add(FatImage::Root, argv[1 + k], n[k], false, err)) return die("add");
        if (!i.makeBootable(err)) return die("makeBootable");
        std::printf("%s %u %u %u\n", f.filename().string().c_str(), x.second.cyls, x.second.heads, x.second.spt);
    }
    return 0;
}
