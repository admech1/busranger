// Decides whether the ROM bytes snooped now belong to the stored image (same PC) or to another PC, before anything is
// merged. No Qt here, so app/tests/test_rommerge.cpp can check it on its own.
// Limits are Claude's pick, TO CHECK: two different BIOSes differ in most bytes, the same one in close to none.
#pragma once
#include <cstdint>
#include <utility>
#include <vector>

class RomMerge {
public:
    enum Event { None, Confirmed, NewImage };   // NewImage: archive the stored image, clear it, then call takePending()
    static constexpr int kCompare = 64;         // bytes compared before deciding
    static constexpr int kPending = 4096;       // new bytes without enough overlap: not the stored BIOS
    static constexpr int kDiffPercent = 30;

    void begin(bool haveStored)
    {
        confirmed_ = !haveStored;
        compared_ = differ_ = informative_ = 0;
        pending_.clear();
    }
    bool confirmed() const { return confirmed_; }

    // One read while not confirmed. known / stored: what the stored image holds at this address.
    Event check(uint16_t addr, uint8_t data, bool known, uint8_t stored)
    {
        pending_.emplace_back(addr, data);
        if (data == 0xFF || (data == 0 && (!known || stored == 0))) return None;   // undriven bus / filler: says nothing
        informative_++;
        if (known) { compared_++; differ_ += data != stored; }
        if (compared_ >= kCompare) {
            confirmed_ = true;
            return differ_ * 100 >= compared_ * kDiffPercent ? NewImage : Confirmed;
        }
        if (informative_ >= kPending) { confirmed_ = true; return NewImage; }
        return None;
    }
    std::vector<std::pair<uint16_t, uint8_t>> takePending() { return std::exchange(pending_, {}); }

private:
    bool confirmed_ = false;
    int compared_ = 0, differ_ = 0, informative_ = 0;
    std::vector<std::pair<uint16_t, uint8_t>> pending_;
};
