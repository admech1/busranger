#include "floppysimrec.h"
#include <algorithm>
#include <cstring>

static const uint16_t kPulse = AOP_FL_RDATA | AOP_FL_WDATA;

uint8_t FloppySimRec::arm(const aop_floppy_rec_t &c, uint64_t us)
{
    if (c.pre_pct > 90 || !c.record || c.window_us < 1000 || c.window_us > AOP_FREC_WINDOW_MAX) return AOP_RX_SIZE;
    c_ = c;
    st_ = {};
    st_.state = AOP_FRS_ARMED;
    st_.pre_pct = c.pre_pct;
    st_.flags = c.flags;
    st_.unit_ns = AOP_FREC_UNIT_NS;
    st_.window_us = c.window_us;
    data_.clear();
    ev_.assign(1, {us, lines_});
    t0_ = us;
    left_ = std::max<int>(1, c.nth);
    return AOP_RX_OK;
}

void FloppySimRec::trigger(uint64_t us, uint16_t why)
{
    st_.state = AOP_FRS_TRIGGERED;
    st_.why = why;
    st_.t_trig = (us - t0_) * 50;
    trig_ = us;
    news_ = true;
}

void FloppySimRec::run(uint64_t us, int cyl)
{
    const uint64_t pre = uint64_t(c_.window_us) * c_.pre_pct / 100, post = c_.window_us - pre;
    while (!plan_.empty() && plan_.begin()->first <= us) {
        const auto e = *plan_.begin();
        if (st_.state == AOP_FRS_TRIGGERED && e.first > trig_ + post) finish(trig_ + post);
        plan_.erase(plan_.begin());
        const uint16_t was = lines_;
        lines_ = uint16_t((lines_ & ~e.second.second) | e.second.first);
        if (was == lines_ || !busy()) continue;
        ev_.push_back({std::max(e.first, ev_.back().t), lines_});
        const uint16_t up = lines_ & ~was, down = was & ~lines_, why = uint16_t((up & c_.on_active) | (down & c_.on_release));
        if (st_.state == AOP_FRS_ARMED && why && (lines_ & c_.need_mask) == (c_.need_lines & c_.need_mask) && (c_.cyl < 0 || c_.cyl == cyl) && --left_ == 0) trigger(e.first, why);
    }
    if (st_.state == AOP_FRS_TRIGGERED && us >= trig_ + post) finish(trig_ + post);
    if (st_.state == AOP_FRS_ARMED) {                    // forget what is older than the part before the trigger
        size_t n = 0;
        while (n + 1 < ev_.size() && ev_[n + 1].t + pre < us) n++;
        ev_.erase(ev_.begin(), ev_.begin() + long(n));
        if (ev_[0].t + pre < us) ev_[0].t = us - pre;
    }
}

void FloppySimRec::finish(uint64_t us)
{
    aop_frec_block_t b{};
    std::vector<uint16_t> w;
    const uint16_t keep = c_.record & uint16_t(~kPulse);
    const auto flush = [&](uint64_t t, uint16_t l) {
        if (!w.empty() || data_.empty()) {
            b.used = uint16_t(w.size());
            w.resize((AOP_FREC_BLOCK - sizeof b) / 2);
            const auto *p = reinterpret_cast<const uint8_t *>(&b);
            data_.insert(data_.end(), p, p + sizeof b);
            p = reinterpret_cast<const uint8_t *>(w.data());
            data_.insert(data_.end(), p, p + w.size() * 2);
            w.clear();
            b.seq++;
        }
        b.t = t; b.lines = l;
    };
    const uint64_t pre = uint64_t(c_.window_us) * c_.pre_pct / 100;
    const uint64_t from = st_.state == AOP_FRS_TRIGGERED && trig_ > t0_ + pre ? trig_ - pre : ev_[0].t;
    size_t i = 0;
    while (i + 1 < ev_.size() && ev_[i + 1].t <= from) i++;
    uint64_t t = (std::max(from, ev_[i].t) - t0_) * 50;
    const uint64_t end = (us - t0_) * 50;
    uint16_t l = ev_[i].l & keep;
    b.t = t; b.lines = l;
    st_.t_start = t;
    for (; i < ev_.size() && !st_.full; i++) {
        const uint64_t next = i + 1 < ev_.size() ? std::min(end, (ev_[i + 1].t - t0_) * 50) : end;
        const uint16_t raw = ev_[i].l;                   // pulses of the disk until the next change
        const bool wr = raw & AOP_FL_WGATE, on = raw & (AOP_FL_SELECT_A | AOP_FL_SELECT_B) && raw & (AOP_FL_MOTOR_A | AOP_FL_MOTOR_B) && c_.record & (wr ? AOP_FL_WDATA : AOP_FL_RDATA);
        while (on) {
            const uint32_t d = 100 + 50 * (rnd_() % 3);  // 2, 3 or 4 us as on a high density disk
            if (t + d >= next) break;
            if (w.size() >= 500) flush(t, l);
            if (data_.size() >= (AOP_FREC_BLOCKS - 1) * AOP_FREC_BLOCK) { st_.full = 1; break; }
            w.push_back(uint16_t(d));
            t += d;
        }
        if (st_.full || i + 1 >= ev_.size() || (ev_[i + 1].t - t0_) * 50 > end) break;
        const uint16_t nl = ev_[i + 1].l & keep;
        if (nl == l) continue;
        if (w.size() >= 500) flush(t, l);
        if (data_.size() >= (AOP_FREC_BLOCKS - 1) * AOP_FREC_BLOCK) { st_.full = 1; break; }
        const uint64_t d = next - t;
        w.push_back(uint16_t(0x8000 | (d & 0x7FFF)));
        if (d >> 15) w.push_back(uint16_t(0x8000 | (d >> 15)));
        w.push_back(nl);
        t = next;
        l = nl;
    }
    flush(t, l);
    st_.t_end = st_.full ? t : end;
    st_.bytes = uint32_t(data_.size());
    st_.state = AOP_FRS_DONE;
    news_ = true;
}
