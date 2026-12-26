#include "beeps.h"
#include <algorithm>
#include <cmath>

BeepDecoder::Pattern BeepDecoder::finish()
{
    Pattern p;
    if (bursts_.isEmpty()) return p;
    p.t_s = bursts_.front().t_s;
    p.count = bursts_.size();
    double minD = 1e9, maxD = 0;
    long hzSum = 0;
    for (const auto &b : bursts_) { minD = std::min(minD, b.dur_ms); maxD = std::max(maxD, b.dur_ms); hzSum += b.hz; }
    p.hz = int(hzSum / bursts_.size());
    // gaps between bursts -> Phoenix-style groups when gap lengths split clearly
    QVector<double> gaps;
    for (int i = 1; i < bursts_.size(); i++)
        gaps << (bursts_[i].t_s - (bursts_[i - 1].t_s + bursts_[i - 1].dur_ms / 1000.0)) * 1000.0;
    double minG = 1e9, maxG = 0;
    for (double g : gaps) { minG = std::min(minG, g); maxG = std::max(maxG, g); }
    const bool grouped = gaps.size() >= 2 && minG > 0 && maxG / minG >= 2.0 && maxD / minD < 1.8;
    if (grouped) {
        const double thr = std::sqrt(minG * maxG);
        QStringList groups;
        int n = 1;
        for (double g : gaps) { if (g >= thr) { groups << QString::number(n); n = 1; } else n++; }
        groups << QString::number(n);
        p.key = p.text = groups.join('-');
    } else {
        int longs = 0, shorts = 0;
        const double thr = maxD / minD >= 1.8 ? std::sqrt(minD * maxD) : (minD >= 400 ? 0 : 1e9);
        for (const auto &b : bursts_) (b.dur_ms >= thr ? longs : shorts)++;
        QStringList parts;
        if (longs) parts << QString("%1 long").arg(longs);
        if (shorts) parts << QString("%1 short").arg(shorts);
        p.text = parts.join(", ");
        p.key = (longs ? QString("%1L").arg(longs) : QString()) + (shorts ? QString("%1S").arg(shorts) : QString());
    }
    bursts_.clear();
    return p;
}
