#include "isasignals.h"

const QVector<IsaSignal> &isaSignals()
{
    static const QVector<IsaSignal> t = [] {
        QVector<IsaSignal> v;
        // Address SA0-SA19: A31 (SA0) .. A12 (SA19)
        static const char *sa[20] = {"SA0", "SA1", "SA2", "SA3", "SA4", "SA5", "SA6", "SA7", "SA8", "SA9",
                                     "SA10", "SA11", "SA12", "SA13", "SA14", "SA15", "SA16", "SA17", "SA18", "SA19"};
        static const char *saPin[20] = {"A31", "A30", "A29", "A28", "A27", "A26", "A25", "A24", "A23", "A22",
                                        "A21", "A20", "A19", "A18", "A17", "A16", "A15", "A14", "A13", "A12"};
        for (int i = 0; i < 20; i++) v.push_back({sa[i], saPin[i], "Address", false, false, true});
        // Data SD0-SD7: A9 (SD0) .. A2 (SD7)
        static const char *sd[8] = {"SD0", "SD1", "SD2", "SD3", "SD4", "SD5", "SD6", "SD7"};
        static const char *sdPin[8] = {"A9", "A8", "A7", "A6", "A5", "A4", "A3", "A2"};
        for (int i = 0; i < 8; i++) v.push_back({sd[i], sdPin[i], "Data", false, false, true});
        // Commands
        v.push_back({"IOR", "B14", "Commands", false, false, true});
        v.push_back({"IOW", "B13", "Commands", false, false, true});
        v.push_back({"SMEMR", "B12", "Commands", false, false, true});
        v.push_back({"SMEMW", "B11", "Commands", false, false, true});
        // Control
        v.push_back({"BALE", "B28", "Control", false, false, true});
        v.push_back({"AEN", "A11", "Control", false, false, false});
        v.push_back({"RESET", "B2", "Control", false, false, false});
        v.push_back({"IOCHRDY", "A10", "Control", false, false, false});
        v.push_back({"OWS", "B8", "Control", false, false, false});
        v.push_back({"REFRESH", "B19", "Control", false, false, false});
        v.push_back({"TC", "B27", "Control", false, false, false});
        v.push_back({"IOCHCK", "A1", "Control", false, true, false});
        // Clocks
        v.push_back({"CLK", "B20", "Clocks", false, false, true});
        v.push_back({"OSC", "B30", "Clocks", false, false, true});
        // IRQ (8-bit slot lines go to the RP2350B on Rev 2.17)
        for (auto p : {std::pair{"IRQ3", "B25"}, {"IRQ4", "B24"}, {"IRQ5", "B23"}, {"IRQ6", "B22"}, {"IRQ7", "B21"},
                       {"IRQ9", "B4"}})
            v.push_back({p.first, p.second, "IRQ", false, true, false});
        // DMA
        for (auto p : {std::pair{"DRQ1", "B18"}, {"DRQ2", "B6"}, {"DRQ3", "B16"}})
            v.push_back({p.first, p.second, "DMA", false, true, false});
        for (auto p : {std::pair{"DACK1", "B17"}, {"DACK2", "B26"}, {"DACK3", "B15"}})
            v.push_back({p.first, p.second, "DMA", false, false, false});
        // Speaker header (not on the slot)
        v.push_back({"SPK_A", "hdr", "Speaker", false, false, false});
        v.push_back({"SPK_B", "hdr", "Speaker", false, false, false});
        // 16-bit extension (C/D fingers)
        static const char *la[7] = {"LA17", "LA18", "LA19", "LA20", "LA21", "LA22", "LA23"};
        static const char *laPin[7] = {"C8", "C7", "C6", "C5", "C4", "C3", "C2"};
        for (int i = 0; i < 7; i++) v.push_back({la[i], laPin[i], "16-bit address", true, false, true});
        static const char *sdh[8] = {"SD8", "SD9", "SD10", "SD11", "SD12", "SD13", "SD14", "SD15"};
        static const char *sdhPin[8] = {"C11", "C12", "C13", "C14", "C15", "C16", "C17", "C18"};
        for (int i = 0; i < 8; i++) v.push_back({sdh[i], sdhPin[i], "16-bit data", true, false, true});
        v.push_back({"SBHE", "C1", "16-bit control", true, false, true});
        v.push_back({"MEMR", "C9", "16-bit control", true, false, true});
        v.push_back({"MEMW", "C10", "16-bit control", true, false, true});
        v.push_back({"MEMCS16", "D1", "16-bit control", true, false, true});
        v.push_back({"IOCS16", "D2", "16-bit control", true, false, true});
        v.push_back({"MASTER", "D17", "16-bit control", true, false, false});
        for (auto p : {std::pair{"IRQ10", "D3"}, {"IRQ11", "D4"}, {"IRQ12", "D5"}, {"IRQ14", "D7"}, {"IRQ15", "D6"}})
            v.push_back({p.first, p.second, "16-bit IRQ", true, false, false});
        for (auto p : {std::pair{"DRQ0", "D9"}, {"DRQ5", "D11"}, {"DRQ6", "D13"}, {"DRQ7", "D15"},
                       {"DACK0", "D8"}, {"DACK5", "D10"}, {"DACK6", "D12"}, {"DACK7", "D14"}})
            v.push_back({p.first, p.second, "16-bit DMA", true, false, false});
        // Trigger headers of the card (rev 21). Only in the fast stream: Rev 2.17 just reports their levels.
        for (const char *n : {"TRIG_IN", "PROBE", "TRIG_OUT"}) v.push_back({n, "pin", "Trigger pins", false, false, false});
        return v;
    }();
    return t;
}

int isaSignalIndex(const QString &name)
{
    const auto &t = isaSignals();
    for (int i = 0; i < t.size(); i++)
        if (name == t[i].name) return i;
    return -1;
}

const QVector<IsaBus> &isaBuses()
{
    static const QVector<IsaBus> b = [] {
        QVector<IsaBus> v;
        IsaBus sa{"SA[19:0]", {}}, sd{"SD[7:0]", {}}, la{"LA[23:17]", {}}, sdh{"SD[15:8]", {}};
        for (int i = 0; i < 20; i++) sa.pins << isaSignalIndex(QString("SA%1").arg(i));
        for (int i = 0; i < 8; i++) sd.pins << isaSignalIndex(QString("SD%1").arg(i));
        for (int i = 17; i <= 23; i++) la.pins << isaSignalIndex(QString("LA%1").arg(i));
        for (int i = 8; i <= 15; i++) sdh.pins << isaSignalIndex(QString("SD%1").arg(i));
        v << sa << sd << la << sdh;
        return v;
    }();
    return b;
}
