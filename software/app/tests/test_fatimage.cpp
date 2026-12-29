// Disk images: makes every size, puts a folder tree in, takes it out again, deletes, and refuses damaged ones. test_fatimage FOLDER keeps the images for tests/check_fat.sh.
#include "../src/fatimage.h"
#include <cstdio>
#include <cstdlib>
#include <map>
#include <random>
namespace fs = std::filesystem;
static int fails;
#define CHECK(x) do { if (!(x)) { fails++; std::printf("line %d: %s  (%s)\n", __LINE__, #x, err.c_str()); } } while (0)
static std::map<std::string, std::string> tree(const fs::path &d)
{
    std::map<std::string, std::string> m;
    for (const auto &e : fs::recursive_directory_iterator(d)) {
        const auto n = fs::relative(e.path(), d).generic_u8string();
        std::string v = "<dir>";
        if (e.is_regular_file()) { std::ifstream f(e.path(), std::ios::binary); v.assign(std::istreambuf_iterator<char>(f), {}); }
        m[std::string(n.begin(), n.end())] = v;
    }
    return m;
}
static bool allOut(FatImage &i, const fs::path &to, std::string &err)
{
    std::vector<FatEntry> l;
    if (!i.list(FatImage::Root, l, err)) return false;
    fs::create_directories(to);
    for (const auto &e : l) if (!i.extractTree(e, to, err)) return false;
    return true;
}
int main(int argc, char **argv)
{
    std::string err;
    const fs::path w = argc > 1 ? fs::path(argv[1]) : fs::temp_directory_path() / "test_fatimage";
    fs::remove_all(w); fs::create_directories(w / "in/Sub Folder/DEEP");
    std::mt19937 r(1);
    const auto file = [&](const fs::path &p, size_t n) { std::ofstream f(p, std::ios::binary); for (size_t k = 0; k < n; k++) f.put(char(r())); };
    file(w / "in/AUTOEXEC.BAT", 60); file(w / "in/EMPTY.TXT", 0); file(w / "in/a long file name.text", 5000); file(w / "in/a long file name too.text", 700);
    file(w / fs::u8path("in/B\xC3\xBC" "cher.txt"), 512); file(w / "in/Sub Folder/readme.txt", 1025); file(w / "in/Sub Folder/DEEP/DATA.BIN", 40000);
    for (int k = 0; k < 40; k++) file(w / ("in/Sub Folder/DEEP/F" + std::to_string(k) + ".X"), size_t(k) * 13);
    const auto want = tree(w / "in");
    std::vector<std::pair<std::string, FatFormat>> sizes;
    for (uint32_t kb : {160, 180, 320, 360, 720, 1200, 1440, 2880}) { FatFormat f; CHECK(FatFormat::floppy(kb, f)); CHECK(f.bytes() == kb * 1024u); sizes.push_back({"f" + std::to_string(kb), f}); }
    for (uint32_t mb : {5, 10, 20, 32, 40, 130, 260, 504}) sizes.push_back({"h" + std::to_string(mb), FatFormat::disk(mb)});
    CHECK(sizes.back().second.cyls == 1024);
    for (auto &s : sizes) {
        s.second.label = "TEST " + s.first;
        const fs::path p = w / (s.first + ".img");
        CHECK(FatImage::create(p, s.second, err)); CHECK(fs::file_size(p) == s.second.bytes());
        FatImage i;
        CHECK(i.open(p, true, err)); CHECK(i.hard() == s.second.hard); CHECK(i.label() == "TEST " + std::string(1, char(s.first[0] - 32)) + s.first.substr(1));
        const uint64_t room = i.freeBytes();
        CHECK(room == i.totalBytes());
        CHECK(i.needs(w / "in") <= room);
        CHECK(i.addTree(FatImage::Root, w / "in", "", true, err));
        CHECK(i.addTree(FatImage::Root, w / "in/AUTOEXEC.BAT", "AUTOEXEC.BAT", true, err));          // again: replaced, not doubled
        i.close(); CHECK(i.open(p, false, err));
        CHECK(allOut(i, w / ("out_" + s.first), err)); CHECK(tree(w / ("out_" + s.first)) == want);
        CHECK(!i.remove(FatImage::Root, FatEntry(), err));                                            // write protected
        CHECK(!allOut(i, w / ("out_" + s.first), err));                                               // nothing is written over
        const uint64_t used = room - i.freeBytes();
        CHECK(used <= i.needs(w / "in"));
        // delete everything in a copy: all room comes back
        fs::copy_file(p, w / "del.img", fs::copy_options::overwrite_existing); CHECK(i.open(w / "del.img", true, err));
        std::vector<FatEntry> l; CHECK(i.list(FatImage::Root, l, err)); for (const auto &e : l) CHECK(i.remove(FatImage::Root, e, err));
        CHECK(i.list(FatImage::Root, l, err) && l.empty()); CHECK(i.freeBytes() == room);
        // DOS names only
        CHECK(i.addTree(FatImage::Root, w / "in", "", false, err)); CHECK(i.list(FatImage::Root, l, err));
        for (const auto &e : l) CHECK(e.name == e.dosName);
    }
    {   // full disk and full main folder: refused, image still good
        FatFormat f; FatFormat::floppy(360, f); CHECK(FatImage::create(w / "full.img", f, err));
        FatImage i; CHECK(i.open(w / "full.img", true, err)); file(w / "big", 400000);
        CHECK(!i.add(FatImage::Root, w / "big", "BIG", false, err)); CHECK(i.freeBytes() == i.totalBytes());
        int n = 0; while (n < 200 && i.add(FatImage::Root, w / "in/EMPTY.TXT", "E" + std::to_string(n), false, err)) n++;
        CHECK(n == 112);
    }
    {   // damaged and foreign files: an answer, never a hang or a crash
        std::ifstream f(w / "f360.img", std::ios::binary); const std::string good(std::istreambuf_iterator<char>(f), {});
        for (int k = 0; k < 3000; k++) {
            std::string b = good;
            const size_t zone = k % 3 ? 512 * 12 : b.size();
            for (int j = 0; j < 1 + k % 40; j++) b[r() % zone] = char(r());
            if (k % 7 == 0) b.resize(r() % b.size());
            { std::ofstream o(w / "bad.img", std::ios::binary); o << b; }
            FatImage i;
            if (!i.open(w / "bad.img", true, err)) continue;
            fs::remove_all(w / "bad"); allOut(i, w / "bad", err);
            std::vector<FatEntry> l; if (i.list(FatImage::Root, l, err)) for (const auto &e : l) { std::string x; if (!i.remove(FatImage::Root, e, x)) break; }
        }
        err.clear();
    }
    for (const char *n : {"..", "a/b", "C:\\x", "con.txt", "x. "}) { const std::string s = FatImage::safeName(n); CHECK(s != ".." && s.find_first_of("/\\:") == std::string::npos && s != "con.txt" && s.back() != ' '); }
    fs::remove_all(w / "bad"); fs::remove(w / "bad.img"); fs::remove(w / "del.img");
    if (argc < 2) fs::remove_all(w);
    std::printf("disk image test: %s\n", fails ? "FAIL" : "ok");
    return fails != 0;
}
