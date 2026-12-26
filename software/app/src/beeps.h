// Beep code decoder (REQUESTS R6): collects tone bursts, closes a pattern after a pause, classifies
// short/long (threshold learned from the bursts) and Phoenix-style groups (e.g. 1-3-4-1).
#pragma once
#include <QString>
#include <QVector>

class BeepDecoder {
public:
    struct Burst { double t_s; double dur_ms; int hz; };
    struct Pattern { QString text, key; int hz = 0; double t_s = 0; int count = 0; };
    void add(const Burst &b) { bursts_.push_back(b); }
    bool pending() const { return !bursts_.isEmpty(); }
    Pattern finish();                      // classify and clear
    double lastEnd() const { return bursts_.isEmpty() ? 0 : bursts_.back().t_s + bursts_.back().dur_ms / 1000.0; }
private:
    QVector<Burst> bursts_;
};
