// Simulated ISA bus activity for the logic analyser (electrical levels; *-marked strobes idle high).
#pragma once
#include <QVector>
#include <QPair>
#include <functional>

struct SimBus {
    using Sink = std::function<bool(int pin, qint64 t_ns, int level)>;   // return false = stop (budget)
    // Generate all edges in [a, b). running: PC out of reset; inReset: PC powered but held in reset.
    // postWrites: (time ns, code) of port-80 writes. lvl: current level per pin (updated).
    static void gen(qint64 a, qint64 b, bool running, bool inReset, const QVector<QPair<qint64, int>> &postWrites,
                    int *lvl, const Sink &sink);
    static inline int outCode = -1, outUs = 10;                  // trigger out of the simulated card
    static inline bool outLow = false;
    static inline qint64 outAt = -1;                             // one pulse at this time (floppy trigger)
    static void idleLevels(int *lvl, bool powered, bool inReset);
};
