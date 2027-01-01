// Every ISA slot signal the ISA card can see (8-bit slot A/B, 16-bit extension C/D, speaker header).
// Pin id = index in this table (used in capture masks, protocol EDGE_STREAM records and VCD export).
#pragma once
#include <QString>
#include <QVector>

struct IsaSignal {
    const char *name;
    const char *finger;   // edge-finger position, "hdr" = speaker header, "pin" = trigger header
    const char *group;    // UI group
    bool        is16;     // only with the 16-bit extension board
    bool        viaRp;    // sampled by the RP2350B (not the FPGA) on Rev 2.17
    bool        busy;     // toggles at bus speed (stream as activity or capture, not edges)
};

const QVector<IsaSignal> &isaSignals();
int isaSignalIndex(const QString &name);   // -1 if unknown
// Bus groups shown as one hex lane when all members are selected
struct IsaBus { const char *name; QVector<int> pins; };   // pins LSB first
const QVector<IsaBus> &isaBuses();
