// The floppy recorder of the BIOS module, for the simulated card: trigger, window and the packed recording of aop_floppyrec.c.
#pragma once
#include <map>
#include <random>
#include <vector>
#include "atxovp_proto.h"

class FloppySimRec {
public:
    uint8_t arm(const aop_floppy_rec_t &c, uint64_t us);
    void stop(uint64_t us) { if (busy()) finish(us); }
    void now(uint64_t us) { if (st_.state == AOP_FRS_ARMED) trigger(us, 0); }
    void at(uint64_t us, uint16_t set, uint16_t clr) { plan_.insert({us, {set, clr}}); }   // a change of the lines, now or later
    void run(uint64_t us, int cyl);                                                       // take everything up to now
    void reset() { plan_.clear(); lines_ = 0; }
    bool busy() const { return st_.state == AOP_FRS_ARMED || st_.state == AOP_FRS_TRIGGERED; }
    uint16_t lines() const { return lines_; }
    const aop_floppy_rec_status_t &status() const { return st_; }
    const std::vector<uint8_t> &data() const { return data_; }
    bool news() { const bool n = news_; news_ = false; return n; }
private:
    struct Ev { uint64_t t; uint16_t l; };
    void trigger(uint64_t us, uint16_t why);
    void finish(uint64_t us);
    std::multimap<uint64_t, std::pair<uint16_t, uint16_t>> plan_;
    std::vector<Ev> ev_;
    std::vector<uint8_t> data_;
    std::mt19937 rnd_{1};
    aop_floppy_rec_t c_{};
    aop_floppy_rec_status_t st_{};
    uint64_t t0_ = 0, trig_ = 0;
    uint16_t lines_ = 0;
    int left_ = 1;
    bool news_ = false;
};
