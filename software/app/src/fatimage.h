// Disk images of floppies and old hard disks: make them, list them, put files in and take them out. FAT12 and FAT16, plain sector files (.img).
// No Qt, so that tests/test_fatimage.cpp runs it alone (checked against mtools and fsck.fat).
#pragma once
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

struct FatEntry {
    std::string name;            // UTF-8: the long name if there is one, else the DOS name
    std::string dosName;         // 8.3, as the old PC shows it
    bool dir = false;
    uint8_t attr = 0;
    uint32_t size = 0, cluster = 0;
    uint16_t date = 0, time = 0;                                  // as DOS keeps them
    uint32_t slot = 0, slots = 1;                                 // where it is in its folder, long name entries included
};

struct FatFormat {               // what create() makes
    bool hard = false;           // hard disk: partition table and one partition
    uint32_t cyls = 80, heads = 2, spt = 18;
    std::string label;           // up to 11 characters
    uint64_t bytes() const { return uint64_t(cyls) * heads * spt * 512; }
    static bool floppy(uint32_t kb, FatFormat &f);                // 160 180 320 360 720 1200 1440 2880
    static FatFormat disk(uint32_t mb);                           // 16 heads, 63 sectors, at most 1024 cylinders (504 MB: the limit of old PC BIOSes)
};

class FatImage {
public:
    static constexpr uint32_t Root = 0;                           // folder number of the root folder
    static bool create(const std::filesystem::path &file, const FatFormat &f, std::string &err);   // replaces the file
    bool open(const std::filesystem::path &file, bool write, std::string &err);
    void close();
    bool isOpen() const { return f_.is_open(); }
    bool writable() const { return write_; }
    bool hard() const { return part_ != 0; }
    int fatBits() const { return bits_; }
    uint64_t totalBytes() const { return uint64_t(clusters_) * spc_ * 512; }
    uint64_t freeBytes() const;
    std::string label();
    bool list(uint32_t folder, std::vector<FatEntry> &out, std::string &err);
    // Files are copied in pieces; a file that does not fit is refused before anything changes.
    bool read(const FatEntry &e, const std::filesystem::path &to, std::string &err);
    bool read(const FatEntry &e, std::vector<uint8_t> &out, std::string &err);
    bool add(uint32_t folder, const std::filesystem::path &from, const std::string &name, bool longNames, std::string &err);   // a file; replaces one with the same name
    bool addTree(uint32_t folder, const std::filesystem::path &from, const std::string &name, bool longNames, std::string &err);   // a file, or a folder with everything in it
    bool extractTree(const FatEntry &e, const std::filesystem::path &toFolder, std::string &err);  // never over an existing file
    bool makeFolder(uint32_t folder, const std::string &name, bool longNames, uint32_t &made, std::string &err);
    bool remove(uint32_t folder, const FatEntry &e, std::string &err);                 // folders with their contents
    // Start code for FreeDOS: KERNEL.SYS must be in the root folder and in one piece (moved there if it isn't)
    bool makeBootable(std::string &err);
    bool plainStart();                                            // the start sector is create()'s or makeBootable()'s, not a DOS's own
    // Room a file or folder needs, in bytes of whole clusters
    uint64_t needs(const std::filesystem::path &from) const;
    static std::string safeName(const std::string &name);         // a name from an image, made safe for this computer
private:
    struct Slot { uint32_t sector, off; };
    bool rd(uint32_t lba, void *d, uint32_t n = 1);
    bool wr(uint32_t lba, const void *d, uint32_t n = 1);
    uint32_t fat(uint32_t c) const;
    void setFat(uint32_t c, uint32_t v);
    bool last(uint32_t v) const { return v >= (bits_ == 12 ? 0xFF8u : 0xFFF8u); }
    uint32_t sectorOf(uint32_t c) const { return data_ + (c - 2) * spc_; }
    bool chain(uint32_t c, std::vector<uint32_t> &out) const;     // false: damaged
    bool folderSectors(uint32_t folder, std::vector<uint32_t> &out) const;
    bool load(uint32_t folder, std::vector<uint8_t> &raw, std::vector<uint32_t> &secs, std::string &err);
    bool store(const std::vector<uint8_t> &raw, const std::vector<uint32_t> &secs, uint32_t first, uint32_t count);
    bool flush(std::string &err);
    bool alloc(uint32_t n, std::vector<uint32_t> &out);
    void release(uint32_t c);
    bool addEntry(uint32_t folder, const std::string &name, bool longNames, uint8_t attr, uint32_t cluster, uint32_t size, uint32_t stamp, std::string &err);
    bool find(uint32_t folder, const std::string &name, FatEntry &e, bool &found, std::string &err);
    bool walkOut(const FatEntry &e, const std::filesystem::path &to, int depth, std::string &err);
    bool walkRemove(uint32_t folder, const FatEntry &e, int depth, std::string &err);
    std::fstream f_;
    bool write_ = false;
    int bits_ = 12;
    uint32_t part_ = 0, spc_ = 1, clusters_ = 0, fatStart_ = 0, fatSize_ = 0, fats_ = 2, root_ = 0, rootEnts_ = 0, data_ = 0;
    std::vector<uint8_t> fat_;
    std::vector<bool> dirty_;                                     // FAT sectors to write
};
