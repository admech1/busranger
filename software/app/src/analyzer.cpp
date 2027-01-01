#include "analyzer.h"
#include "isasignals.h"
#include "logicview.h"
#include "lamp.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QHideEvent>
#include <QLabel>
#include <QLineEdit>
#include <QRegularExpressionValidator>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QSplitter>
#include <QTextStream>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
QColor groupColor(const QString &g)
{
    if (g.contains("Address")) return QColor(0x4D, 0xA3, 0xFF);
    if (g.contains("data", Qt::CaseInsensitive)) return QColor(0x5C, 0xD6, 0x5C);
    if (g == "Commands") return QColor(0xFF, 0xC9, 0x4D);
    if (g.contains("Control")) return QColor(0xFF, 0x9F, 0x1C);
    if (g == "Clocks") return QColor(0xB0, 0xB0, 0xB0);
    if (g.contains("IRQ")) return QColor(0xFF, 0x5C, 0x5C);
    if (g.contains("DMA")) return QColor(0xC0, 0x7C, 0xFF);
    return QColor(0x80, 0xDE, 0xEA);
}
QString rate(double sps)
{
    if (sps >= 1e6) return QString("%1 MS/s").arg(sps / 1e6, 0, 'f', sps >= 1e7 ? 0 : 1);
    if (sps >= 1e3) return QString("%1 kS/s").arg(sps / 1e3, 0, 'f', sps >= 1e4 ? 0 : 1);
    return QString("%1 S/s").arg(sps, 0, 'f', 0);
}
QString dur(double s)
{
    if (s >= 1) return QString("%1 s").arg(s, 0, 'f', 2);
    if (s >= 1e-3) return QString("%1 ms").arg(s * 1e3, 0, 'f', 2);
    return QString("%1 µs").arg(s * 1e6, 0, 'f', 1);
}
QString resText(double ns)
{
    return ns >= 1000 ? QString("%1 µs").arg(ns / 1000, 0, 'f', ns >= 10000 ? 0 : 2) : QString("%1 ns").arg(ns, 0, 'f', 0);
}
// the groups of isasignals.cpp
[[maybe_unused]] const char *const kGroups[] = {QT_TRANSLATE_NOOP("LogicAnalyzer", "16-bit control"), QT_TRANSLATE_NOOP("LogicAnalyzer", "Address"), QT_TRANSLATE_NOOP("LogicAnalyzer", "Clocks"), QT_TRANSLATE_NOOP("LogicAnalyzer", "Commands"), QT_TRANSLATE_NOOP("LogicAnalyzer", "Control"), QT_TRANSLATE_NOOP("LogicAnalyzer", "Data"), QT_TRANSLATE_NOOP("LogicAnalyzer", "Speaker"), QT_TRANSLATE_NOOP("LogicAnalyzer", "Trigger pins")};
struct Preset { const char *name; QStringList pins; };
const QVector<Preset> &presets()
{
    static const QVector<Preset> p = [] {
        QStringList sa, sd;
        for (int i = 0; i < 20; i++) sa << QString("SA%1").arg(i);
        for (int i = 0; i < 8; i++) sd << QString("SD%1").arg(i);
        return QVector<Preset>{
            {QT_TRANSLATE_NOOP("LogicAnalyzer", "Choose a preset..."), {}},
            {QT_TRANSLATE_NOOP("LogicAnalyzer", "POST writes (port 80h trigger)"), sa + sd + QStringList{"IOW", "AEN", "RESET"}},
            {QT_TRANSLATE_NOOP("LogicAnalyzer", "Reset / power-up"), {"RESET", "AEN", "REFRESH", "IOCHRDY", "IOCHCK"}},
            {QT_TRANSLATE_NOOP("LogicAnalyzer", "Memory reads (ROM fetch)"), sa + sd + QStringList{"SMEMR", "BALE"}},
            {QT_TRANSLATE_NOOP("LogicAnalyzer", "I/O cycles"), sa + sd + QStringList{"IOR", "IOW", "AEN", "BALE", "IOCHRDY"}},
            {QT_TRANSLATE_NOOP("LogicAnalyzer", "I/O reads + writes (long window)"), sa + sd + QStringList{"IOR", "IOW", "AEN", "RESET"}},
            {QT_TRANSLATE_NOOP("LogicAnalyzer", "Interrupts"), {"IRQ3", "IRQ4", "IRQ5", "IRQ6", "IRQ7", "IRQ9", "IRQ10", "IRQ11", "IRQ12", "IRQ14", "IRQ15"}},
            {QT_TRANSLATE_NOOP("LogicAnalyzer", "DMA"), {"DRQ1", "DRQ2", "DRQ3", "DACK1", "DACK2", "DACK3", "TC", "AEN"}},
            {QT_TRANSLATE_NOOP("LogicAnalyzer", "Refresh"), {"REFRESH", "SMEMR", "SA0", "SA1", "SA2", "SA3", "SA4", "SA5", "SA6", "SA7"}},
            {QT_TRANSLATE_NOOP("LogicAnalyzer", "Clocks"), {"CLK", "OSC"}},
            {QT_TRANSLATE_NOOP("LogicAnalyzer", "Speaker"), {"SPK_A", "SPK_B"}},
            {QT_TRANSLATE_NOOP("LogicAnalyzer", "Trigger pins and I/O cycles"), sa + sd + QStringList{"IOR", "IOW", "AEN", "TRIG_IN", "PROBE", "TRIG_OUT"}},
            {QT_TRANSLATE_NOOP("LogicAnalyzer", "Clear all"), {}},
        };
    }();
    return p;
}
}

LogicAnalyzer::LogicAnalyzer(QWidget *parent) : QWidget(parent, Qt::Window)
{
    setWindowTitle(tr("Logic analyser"));   // Qt adds " - ISA Debug Card" (display name)
    resize(1500, 860);

    // ---- left: pin picker + info
    auto *left = new QWidget;
    auto *lv = new QVBoxLayout(left);
    preset_ = new QComboBox;
    for (const auto &p : presets()) preset_->addItem(tr(p.name));
    connect(preset_, qOverload<int>(&QComboBox::activated), this, &LogicAnalyzer::applyPreset);
    lv->addWidget(preset_);
    tree_ = new QTreeWidget;
    tree_->setHeaderLabels({tr("Signal"), tr("Pin"), tr("Via")});
    tree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree_->setColumnWidth(1, 44);
    tree_->setColumnWidth(2, 44);
    QHash<QString, QTreeWidgetItem *> groups;
    const auto &sig = isaSignals();
    for (int i = 0; i < sig.size(); i++) {
        const QString g = sig[i].group;
        if (!groups.contains(g)) {
            auto *gi = new QTreeWidgetItem(tree_, {tr(sig[i].group)});
            gi->setFlags(gi->flags() | Qt::ItemIsAutoTristate | Qt::ItemIsUserCheckable);
            gi->setCheckState(0, Qt::Unchecked);
            gi->setForeground(0, groupColor(g));
            groups[g] = gi;
        }
        auto *it = new QTreeWidgetItem(groups[g], {sig[i].name, sig[i].finger, sig[i].viaRp ? "RP" : "FPGA"});
        it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
        it->setCheckState(0, Qt::Unchecked);
        it->setData(0, Qt::UserRole, i);
        QString tip = QString("%1 on edge finger %2").arg(sig[i].name, sig[i].finger);
        if (QString(sig[i].group) == "Trigger pins")
            tip = tr("%1 on the card's trigger header, up to 5 V.\nOnly over USB 2.0 or Ethernet: Rev 2.17 shows the level, but can't record it.").arg(sig[i].name);
        if (sig[i].viaRp) tip += tr("\nSampled by the RP2350B on Rev 2.17 (slower, same timebase)");
        if (sig[i].busy) tip += tr("\nBusy line: toggles at bus speed - best in triggered capture");
        if (sig[i].is16) tip += tr("\nNeeds the 16-bit extension board");
        it->setToolTip(0, tip);
    }
    connect(tree_, &QTreeWidget::itemChanged, this, [this] {
        if (updating_) return;
        updateInfo();
    });
    lv->addWidget(tree_, 1);
    info_ = new QLabel;
    info_->setWordWrap(true);
    info_->setTextFormat(Qt::RichText);
    info_->setObjectName("laInfo");
    info_->setStyleSheet("QLabel#laInfo{background:#1F2227;border:1px solid #2C3036;border-radius:6px;padding:8px;}");
    info_->setMinimumHeight(190);
    info_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    lv->addWidget(info_);
    left->setMinimumWidth(300);
    left->setMaximumWidth(380);

    // ---- right: controls + view
    auto *right = new QWidget;
    auto *rv = new QVBoxLayout(right);
    auto *ctl = new QHBoxLayout;
    mode_ = new QComboBox;
    mode_->addItem(tr("Stream: edges"), AOP_CAP_STREAM_EDGES);
    mode_->addItem(tr("Stream: raw samples"), AOP_CAP_STREAM_RAW);
    mode_->addItem(tr("Triggered capture"), AOP_CAP_TRIGGERED);
    res_ = new QComboBox;
    for (int ns : {10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000}) res_->addItem(resText(ns), ns);
    res_->addItem(tr("per bus cycle"), 0);
    trigPin_ = new QComboBox;
    for (int i = 0; i < sig.size(); i++) trigPin_->addItem(sig[i].name, i);
    trigPin_->insertSeparator(isaSignalIndex("TRIG_IN"));
    trigPin_->setCurrentText("IOW");
    trigEdge_ = new QComboBox;
    trigEdge_->addItem(tr("falling"), AOP_TRIG_FALLING);
    trigEdge_->addItem(tr("rising"), AOP_TRIG_RISING);
    trigEdge_->addItem(tr("any"), AOP_TRIG_ANY);
    pre_ = new QSpinBox;
    pre_->setRange(0, 100);
    pre_->setValue(20);
    pre_->setSuffix(tr(" % pre"));
    window_ = new QComboBox;
    for (int us : {10, 50, 100, 500, 1000, 5000, 20000, 100000, 500000, 1000000, 3000000})
        window_->addItem(us >= 1000 ? QString("%1 ms").arg(us / 1000) : QString("%1 µs").arg(us), us);
    window_->setCurrentIndex(2);
    res_->setToolTip(tr("'per bus cycle': the FPGA records only when one of the SELECTED strobes (IOR IOW SMEMR SMEMW "
                        "BALE AEN RESET IOCHRDY) changes, sampling SA/SD then - a far longer window. Leave SMEMR/BALE "
                        "unselected to skip BIOS ROM fetches (FPGA monitor v4+)."));
    // address-qualified trigger (FPGA monitor v3+): trigger edge AND (SA0-19 ^ value) & mask == 0
    addrOn_ = new QCheckBox(tr("Only when address"));
    addrVal_ = new QLineEdit("080");
    addrMask_ = new QLineEdit("3FF");
    for (auto *e : {addrVal_, addrMask_}) {
        e->setValidator(new QRegularExpressionValidator(QRegularExpression("[0-9A-Fa-f]{1,5}"), e));
        e->setMaximumWidth(70);
    }
    addrOn_->setToolTip(tr("Trigger only on a cycle to this address (hex), e.g. 080 with IOW falling = a POST write.\n"
                           "Mask 3FF = I/O ports (SA0-9); FFFFF = a full memory address."));
    auto *runB = new QPushButton(tr("Run"));
    runB->setObjectName("go");
    auto *stopB = new QPushButton(tr("Stop"));
    auto *fitB = new QPushButton(tr("Fit"));
    auto *vcdB = new QPushButton(tr("Export VCD..."));
    follow_ = new QCheckBox(tr("Follow"));
    follow_->setChecked(true);
    groupBus_ = new QCheckBox(tr("Buses as hex"));
    groupBus_->setChecked(true);
    ctl->addWidget(new QLabel(tr("Mode")));
    ctl->addWidget(mode_);
    ctl->addWidget(new QLabel(tr("Resolution")));
    ctl->addWidget(res_);
    ctl->addWidget(new QLabel(tr("Trigger")));
    ctl->addWidget(trigPin_);
    ctl->addWidget(trigEdge_);
    ctl->addWidget(pre_);
    ctl->addWidget(new QLabel(tr("Window")));
    ctl->addWidget(window_);
    ctl->addStretch();
    for (auto *w : {static_cast<QWidget *>(follow_), static_cast<QWidget *>(groupBus_)}) ctl->addWidget(w);
    ctl->insertWidget(0, runB);
    ctl->insertWidget(1, stopB);
    rv->addLayout(ctl);
    auto *ctl2 = new QHBoxLayout;
    ctl2->addWidget(addrOn_);
    ctl2->addWidget(addrVal_);
    ctl2->addWidget(new QLabel(tr("mask")));
    ctl2->addWidget(addrMask_);
    ctl2->addWidget(new QLabel(tr("<span style='color:#8A9099'>Triggered capture of pins SA/SD/strobes is lossless in FPGA "
                                  "block RAM (8192 changes).</span>")));
    ctl2->addStretch();
    auto *plain = new QCheckBox(tr("In plain words (later)"));
    plain->setToolTip(tr("Not working yet. For example \"COM1 set to 9600 baud\" or \"floppy motor on\" next to each cycle."));
    plain->setEnabled(false);
    ctl2->addWidget(plain);
    rv->addLayout(ctl2);
    auto *ctl3 = new QHBoxLayout;                            // the trigger headers, live
    ctl3->addWidget(new QLabel(tr("Trigger pins")));
    const char *const pn[3] = {"TRIG_IN", "PROBE", "TRIG_OUT"};
    for (int i = 0; i < 3; i++) {
        pin_[i] = new Lamp(pn[i]);
        pin_[i]->setToolTip(tr("Level now, asked for once a second. Tick the signal on the left to record it."));
        ctl3->addWidget(pin_[i]);
    }
    clock_ = new QLabel(tr("Clock in: -"));
    clock_->setToolTip(tr("The clock input is only measured. It can't be recorded as a signal yet."));
    ctl3->addWidget(clock_);
    auto *k14 = new QLabel(tr("<span style='color:#8A9099'>Spare pin K14: not used yet, and 3.3 V only</span>"));
    k14->setToolTip(tr("The other pins take 0 to 5 V. K14 goes straight into the FPGA: 5 V damages it."));
    ctl3->addWidget(k14);
    ctl3->addStretch();
    auto *tb = new QPushButton(tr("Set trigger out..."));
    tb->setToolTip(tr("Which events give a pulse on trigger out: POST codes, watched I/O cycles or trigger in"));
    connect(tb, &QPushButton::clicked, this, &LogicAnalyzer::triggerPanelWanted);
    ctl3->addWidget(tb);
    ctl3->addWidget(fitB);
    ctl3->addWidget(vcdB);
    rv->addLayout(ctl3);
    view_ = new LogicView;
    auto *sa = new QScrollArea;
    sa->setWidget(view_);
    sa->setWidgetResizable(true);
    ioList_ = new QTreeWidget;
    ioList_->setHeaderLabels({tr("Time"), tr("Cycle"), tr("Port"), tr("Data"), tr("Note")});
    ioList_->setRootIsDecorated(false);
    ioList_->setUniformRowHeights(true);
    ioList_->setColumnWidth(0, 110);
    ioList_->setColumnWidth(1, 60);
    ioList_->setColumnWidth(2, 70);
    ioList_->setColumnWidth(3, 60);
    ioList_->setToolTip(tr("I/O cycles decoded from SA0-9, SD0-7, IOR/IOW and AEN (time from the trigger).\n"
                           "Reads from motherboard X-bus devices (e.g. the keyboard controller) may show FFh: they "
                           "do not drive the slot data lines on many boards."));
    auto *vsplit = new QSplitter(Qt::Vertical);
    vsplit->addWidget(sa);
    vsplit->addWidget(ioList_);
    vsplit->setStretchFactor(0, 3);
    vsplit->setStretchFactor(1, 1);
    rv->addWidget(vsplit, 1);
    status_ = new QLabel(tr("Pick pins (or a preset), then Run."));
    rv->addWidget(status_);

    auto *split = new QSplitter;
    split->addWidget(left);
    split->addWidget(right);
    split->setStretchFactor(1, 1);
    auto *top = new QVBoxLayout(this);
    top->setContentsMargins(4, 4, 4, 4);
    top->addWidget(split);

    connect(runB, &QPushButton::clicked, this, &LogicAnalyzer::run);
    connect(stopB, &QPushButton::clicked, this, &LogicAnalyzer::stop);
    connect(fitB, &QPushButton::clicked, view_, &LogicView::zoomToFit);
    connect(vcdB, &QPushButton::clicked, this, &LogicAnalyzer::exportVcd);
    connect(follow_, &QCheckBox::toggled, view_, &LogicView::setFollow);
    connect(groupBus_, &QCheckBox::toggled, this, &LogicAnalyzer::rebuildLanes);
    for (auto *c : {mode_, res_, window_})
        connect(c, qOverload<int>(&QComboBox::currentIndexChanged), this, &LogicAnalyzer::updateInfo);
    connect(view_, &LogicView::cursorsChanged, this, [this](qint64 a, qint64 b) {
        if (a >= 0 && b >= 0) status_->setText(tr("Cursor A-B: %1 ns").arg(b - a));
    });
    connect(&poll_, &QTimer::timeout, this, &LogicAnalyzer::pollFast);
    applyPreset(1);
    preset_->setCurrentIndex(1);
}

void LogicAnalyzer::setLink(Link *link)
{
    if (engine_.running()) stop();
    link_ = link;
    source_ = -1;
    st_ = {};
    for (auto *l : pin_) l->hold(false);
    clock_->setText(tr("Clock in: -"));
}

void LogicAnalyzer::onTrig(const aop_trig_status_t &s)
{
    const uint8_t bit[3] = {AOP_TRL_TRIG_IN, AOP_TRL_PROBE, AOP_TRL_TRIG_OUT};
    for (int i = 0; i < 3; i++) pin_[i]->hold(s.supported && s.levels & bit[i], i == 1 && s.levels & AOP_TRL_PULSING ? QColor(0xFF, 0xC9, 0x4D) : QColor(0x4C, 0xC3, 0x6A));
    clock_->setText(!s.supported ? tr("Clock in: not on this card") : !(s.levels & AOP_TRL_CLOCK) ? tr("Clock in: measuring") : !s.clk_hz ? tr("Clock in: none") : tr("Clock in: %1 MHz").arg(s.clk_hz / 1e6, 0, 'f', 5));
}

void LogicAnalyzer::select(const QStringList &names, const QString &trigger, int edge, int mode, int windowUs)
{
    updating_ = true;
    for (int g = 0; g < tree_->topLevelItemCount(); g++)
        for (int c = 0; c < tree_->topLevelItem(g)->childCount(); c++) {
            auto *it = tree_->topLevelItem(g)->child(c);
            it->setCheckState(0, names.contains(it->text(0)) ? Qt::Checked : Qt::Unchecked);
        }
    updating_ = false;
    mode_->setCurrentIndex(mode_->findData(mode));
    trigPin_->setCurrentText(trigger);
    trigEdge_->setCurrentIndex(trigEdge_->findData(edge));
    window_->setCurrentIndex(window_->findData(windowUs));
    addrOn_->setChecked(false);
    res_->setCurrentIndex(0);
    pre_->setValue(20);
    updateInfo();
}

void LogicAnalyzer::setDeviceInfo(int usbSpeed, quint32 bufferBytes, bool psram, bool x16)
{
    usbSpeed_ = usbSpeed;
    if (bufferBytes) buffer_ = bufferBytes;
    psram_ = psram;
    x16_ = x16;
    updateInfo();
}

QVector<int> LogicAnalyzer::selectedPins() const
{
    QVector<int> out;
    for (int g = 0; g < tree_->topLevelItemCount(); g++) {
        auto *gi = tree_->topLevelItem(g);
        for (int c = 0; c < gi->childCount(); c++)
            if (gi->child(c)->checkState(0) == Qt::Checked) out << gi->child(c)->data(0, Qt::UserRole).toInt();
    }
    std::sort(out.begin(), out.end());
    return out;
}

void LogicAnalyzer::applyPreset(int idx)
{
    if (idx <= 0) return;
    const auto &p = presets()[idx];
    updating_ = true;
    for (int g = 0; g < tree_->topLevelItemCount(); g++) {
        auto *gi = tree_->topLevelItem(g);
        for (int c = 0; c < gi->childCount(); c++) {
            auto *it = gi->child(c);
            it->setCheckState(0, p.pins.contains(it->text(0)) ? Qt::Checked : Qt::Unchecked);
        }
    }
    updating_ = false;
    // busy lines (address/data/strobes/clocks) can't stream on Full Speed: default to a triggered capture
    bool busy = false;
    for (const auto &n : p.pins) { const int i = isaSignalIndex(n); busy = busy || (i >= 0 && isaSignals()[i].busy); }
    mode_->setCurrentIndex(busy ? 2 : 0);
    if (QString(p.name).startsWith("Trigger pins")) {
        trigPin_->setCurrentText("TRIG_IN");
        trigEdge_->setCurrentIndex(trigEdge_->findData(AOP_TRIG_RISING));
        addrOn_->setChecked(false);
        res_->setCurrentIndex(0);
        pre_->setValue(20);
    } else if (QString(p.name).startsWith("POST writes")) {   // port 80h write, strobe sampling, from the trigger on
        trigPin_->setCurrentText("IOW");
        trigEdge_->setCurrentIndex(0);
        addrOn_->setChecked(true);
        addrVal_->setText("080");
        addrMask_->setText("3FF");
        res_->setCurrentIndex(res_->count() - 1);
        pre_->setValue(0);
        window_->setCurrentIndex(window_->findData(1000000));
    } else if (QString(p.name).startsWith("I/O reads")) {
        res_->setCurrentIndex(res_->count() - 1);
        window_->setCurrentIndex(window_->findData(1000000));
    }
    updateInfo();
}

quint32 LogicAnalyzer::resolutionNs() const { return quint32(res_->currentData().toInt()); }

// Live link budget (R5): what the selected channels get at the chosen resolution / mode.
void LogicAnalyzer::updateInfo()
{
    const auto pins = selectedPins();
    const auto &sig = isaSignals();
    const int n = pins.size();
    int busy = 0, viaRp = 0, need16 = 0;
    for (int p : pins) { busy += sig[p].busy; viaRp += sig[p].viaRp; need16 += sig[p].is16; }
    if (source_ >= 0) {                                      // a rev 15 card or later: every change, in 10 ns steps
        QString h = tr("<b>Connection</b>: %1<br><b>Channels</b>: %2").arg(source_ == CapEngine::Usb ? tr("USB 2.0") : source_ == CapEngine::Net ? tr("Ethernet") : tr("simulated stream")).arg(n);
        h += n ? tr("<br>Every change in 10 ns steps, about 2 million changes a second. Changes that did not fit are counted below.") : tr("<br><i>Select at least one pin.</i>");
        if (pins.contains(isaSignalIndex("CLK")) || pins.contains(isaSignalIndex("OSC"))) h += tr("<br><span style='color:#FFC94D'>CLK and OSC are too fast for this and are left out.</span>");
        info_->setText(h);
        rebuildLanes();
        return;
    }
    const double B = usbSpeed_ == 2 ? 35e6 : 1.0e6;                // practical bytes/s
    const double res = resolutionNs() ? resolutionNs() : 0;
    const double wantSps = res > 0 ? 1e9 / res : 8e6 / 4;            // per bus cycle ~ 2 M cycles/s worst case
    const int mode = mode_->currentData().toInt();
    QString h = tr("<b>Link</b>: USB %1 ≈ %2 MB/s<br>").arg(usbSpeed_ == 2 ? "High Speed" : "Full Speed").arg(B / 1e6, 0, 'f', 1);
    h += tr("<b>Channels</b>: %1").arg(n);
    if (busy) h += tr(" (%1 busy)").arg(busy);
    h += "<br>";
    if (!n) { info_->setText(h + tr("<i>Select at least one pin.</i>")); rebuildLanes(); return; }
    const double rawPerCh = std::min(100e6, B * 8.0 / n);
    if (mode == AOP_CAP_STREAM_RAW) {
        const bool ok = wantSps <= rawPerCh;
        h += tr("<b>Raw streaming</b>: up to <b>%1 per channel</b> (best resolution %2)<br>")
                 .arg(rate(rawPerCh), resText(1e9 / rawPerCh));
        h += ok ? tr("<span style='color:#5CD65C'>%1 continuous - fits the link.</span>").arg(resText(res ? res : 1e9 / wantSps))
                : tr("<span style='color:#FFC94D'>%1 needs %2/channel - link gives %3, so resolution drops to %4.</span>")
                      .arg(resText(res ? res : 1e9 / wantSps), rate(wantSps), rate(rawPerCh), resText(1e9 / rawPerCh));
    } else if (mode == AOP_CAP_STREAM_EDGES) {
        const double edges = B / 4.0;
        h += tr("<b>Edge streaming</b>: timestamps at %1, budget ≈ <b>%2 edges/s</b> total (≈ %3 per channel).<br>")
                 .arg(resText(res ? res : 10), rate(edges).replace(" S/s", "").replace("S/s", ""),
                      rate(edges / n).replace(" S/s", "").replace("S/s", ""));
        h += busy ? tr("<span style='color:#FFC94D'>%1 busy line(s) selected (address/data/strobes/clocks): during bus activity "
                       "these exceed the budget and data will be dropped - use Triggered capture for them.</span>").arg(busy)
                  : tr("<span style='color:#5CD65C'>Only slow lines selected - full %1 resolution, continuous.</span>").arg(resText(res ? res : 10));
    } else {
        const double bits = double(buffer_) * 8.0;
        const double window = bits / (n * wantSps);
        bool fpgaOnly = true;   // every pin a capture bit 0-35 -> FPGA block RAM (monitor v3+)
        for (int p : pins) fpgaOnly = fpgaOnly && p < 36;
        if (fpgaOnly) {
            h += tr("<b>Triggered capture</b> in FPGA block RAM: <b>lossless</b>, 8192 changes on %1 channel(s).<br>")
                     .arg(n);
            h += res ? tr("Every change is recorded: on a busy bus (SA follows every CPU cycle) that is ~1 ms.")
                     : tr("Per bus cycle: recorded only when a selected strobe changes - with only IOR/IOW/AEN "
                          "selected, 100 ms to seconds.");
        } else {
            h += tr("<b>Triggered capture</b> into %1 (%2 KB):<br>window up to <b>%3</b> at %4 on %5 channel(s).")
                     .arg(psram_ ? "PSRAM" : "RP SRAM").arg(buffer_ / 1024).arg(dur(window)).arg(res ? resText(res) : tr("per cycle")).arg(n);
            const double asked = window_->currentData().toDouble() * 1e-6;
            if (asked > window) h += tr("<br><span style='color:#FFC94D'>Selected window %1 is longer than the buffer allows.</span>").arg(dur(asked));
        }
    }
    if (viaRp) h += tr("<br><span style='color:#8A9099'>%1 line(s) come from the RP2350B (IRQ3-7/9, DRQ1-3, IOCHCK): "
                       "same timebase, coarser timing.</span>").arg(viaRp);
    if (need16 && !x16_) h += tr("<br><span style='color:#8A9099'>%1 line(s) need the 16-bit extension board (not detected).</span>").arg(need16);
    if (usbSpeed_ != 2) {
        const double hsPerCh = std::min(100e6, 35e6 * 8.0 / n);
        h += tr("<br><span style='color:#8A9099'>Next ISA card rev (High Speed): %1 per channel raw.</span>").arg(rate(hsPerCh));
    }
    info_->setText(h);
    rebuildLanes();
}

void LogicAnalyzer::rebuildLanes()
{
    const auto pins = selectedPins();
    const auto &sig = isaSignals();
    QVector<LogicView::Lane> lanes;
    QSet<int> done;
    if (groupBus_->isChecked())
        for (const auto &bus : isaBuses()) {
            bool all = true;
            for (int p : bus.pins) all = all && pins.contains(p);
            if (all) {
                lanes.push_back({bus.name, bus.pins, groupColor(sig[bus.pins[0]].group)});
                for (int p : bus.pins) done.insert(p);
            }
        }
    for (int p : pins)
        if (!done.contains(p)) lanes.push_back({sig[p].name, {p}, groupColor(sig[p].group)});
    view_->setLanes(lanes);
    if (mirror_) mirror_->setLanes(lanes);
}

void LogicAnalyzer::run()
{
    if (!link_) { status_->setText(tr("Not connected - connect a source in the main window first.")); return; }
    const auto pins = selectedPins();
    if (pins.isEmpty()) { status_->setText(tr("No pins selected.")); return; }
    aop_capture_cfg_t c{};
    for (int p : pins) c.pin_mask[p / 64] |= quint64(1) << (p % 64);
    c.period_ns = resolutionNs();
    c.mode = uint8_t(mode_->currentData().toInt());
    c.trig_pin = uint8_t(trigPin_->currentData().toInt());
    c.trig_edge = uint8_t(trigEdge_->currentData().toInt());
    c.pre_trigger_pct = uint8_t(pre_->value());
    c.window_ns = quint32(window_->currentData().toInt()) * 1000u;
    if (c.mode == AOP_CAP_TRIGGERED && addrOn_->isChecked()) {
        c.addr_mask = addrMask_->text().toUInt(nullptr, 16) & 0xFFFFFu;
        c.addr_value = addrVal_->text().toUInt(nullptr, 16) & 0xFFFFFu;
    }
    lvl_.clear();
    ioT0_ = -1;
    ioRows_ = 0;
    ioList_->clear();
    view_->clear();
    if (mirror_) mirror_->clear();
    rebuildLanes();
    view_->setFollow(c.mode != AOP_CAP_TRIGGERED && follow_->isChecked());
    lost_ = edges_ = 0;
    if (source_ >= 0) { runFast(c, pins); return; }
    if (st_.gateware && !qobject_cast<SimLink *>(link_)) {
        status_->setText((st_.gateware & 0xF0) == 0x40 ? tr("The card is loaded with the graphics design, which can't record signals.")
                                                       : tr("This card sends signals over its USB 2.0 port or Ethernet. Connect one of them to this computer first."));
        link_->send(AOP_NODE_ISA, AOP_STREAM_CFG);           // ask again: the cable may have been plugged in since
        return;
    }
    const int own = isaSignalIndex("TRIG_IN");
    if (!qobject_cast<SimLink *>(link_)) {                   // over the control USB: these three can't be recorded
        const bool trg = c.mode == AOP_CAP_TRIGGERED && c.trig_pin >= own;
        for (int p : pins) if (p >= own || trg) {
            status_->setText(tr("The trigger pins can only be recorded over the card's USB 2.0 port or Ethernet (rev 21). Connect one of them, or leave these pins out."));
            return;
        }
    }
    link_->send(AOP_NODE_ISA, AOP_CAPTURE_ARM, &c, sizeof c, AOP_F_ACK_REQ);
    status_->setText(c.mode == AOP_CAP_TRIGGERED ? tr("Armed - waiting for %1 %2%3...").arg(trigPin_->currentText(), trigEdge_->currentText(),
                                                      c.addr_mask ? tr(" at %1h").arg(addrVal_->text().toUpper()) : QString())
                                                  : tr("Streaming..."));
}

// The card sends every change of the lines it is asked for; trigger and window are made here.
void LogicAnalyzer::runFast(const aop_capture_cfg_t &c, const QVector<int> &pins)
{
    if (before) before();
    engine_.stop();
    cfg_ = c;
    aop_stream_cfg_t sc{};
    sc.sources = AOP_STS_LINES;
    sc.dest = source_ == CapEngine::Usb ? AOP_STD_USB : AOP_STD_NET;
    sc.flags = AOP_STF_MASK | AOP_STF_CLEAR;
    for (int i = 0; i < 96; i++) {
        if (!*kCapLine[i] || !std::strcmp(kCapLine[i], "CLK") || !std::strcmp(kCapLine[i], "OSC")) continue;
        const int p = isaSignalIndex(kCapLine[i]);
        if (pins.contains(p) || (c.mode == AOP_CAP_TRIGGERED && (p == c.trig_pin || (c.addr_mask && i < 20)))) sc.mask[i / 8] |= uint8_t(1u << (i % 8));
    }
    link_->send(AOP_NODE_ISA, AOP_STREAM_CFG, &sc, sizeof sc);
    { std::lock_guard<std::mutex> g(store_.m); store_.clear(); store_.setStop(false, {}, 0); }
    next_ = 0;
    haveLast_ = hit_ = false;
    CapEngine::Setup s;
    s.source = CapEngine::Source(source_);
    s.cycles = false;
    s.lines = true;
    std::memcpy(s.card, st_.ip, 4);
    if (st_.port) s.port = st_.port;
    engine_.start(s);
    capState_ = c.mode == AOP_CAP_TRIGGERED ? 2 : 1;
    status_->setText(c.mode == AOP_CAP_TRIGGERED ? tr("Waiting for %1 %2...").arg(trigPin_->currentText(), trigEdge_->currentText()) : tr("Streaming..."));
    poll_.start(50);
}

void LogicAnalyzer::edge(int pin, qint64 t, int level, bool first)
{
    if (first) lvl_[pin] = level; else decodeEdge(pin, level, t);
    view_->addEdge(pin, t, level);
    if (mirror_) mirror_->addEdge(pin, t, level);
    edges_++;
}

void LogicAnalyzer::pollFast()
{
    static const QVector<int> id = [] { QVector<int> v(96, -1); for (int i = 0; i < 96; i++) if (*kCapLine[i]) v[i] = isaSignalIndex(kCapLine[i]); return v; }();
    const bool trg = cfg_.mode == AOP_CAP_TRIGGERED;
    const uint64_t pre = uint64_t(cfg_.window_ns) * cfg_.pre_trigger_pct / 1000, post = cfg_.window_ns / 10 - pre;
    const auto pins = selectedPins();
    std::vector<CapState> show;
    bool done = false;
    uint64_t lost, now;
    {
        std::lock_guard<std::mutex> g(store_.m);
        lost = store_.lost; now = store_.now();
        if (next_ < store_.st.begin()) { next_ = store_.st.begin(); haveLast_ = false; lost_++; }
        const int tl = id.indexOf(cfg_.trig_pin);
        if (trg && !hit_)
            for (; next_ < store_.st.end() && !hit_; next_++) {
                const CapState &x = store_.st.at(next_);
                if (haveLast_ && tl >= 0 && x.bit(tl) != last_.bit(tl) && (cfg_.trig_edge == AOP_TRIG_ANY || (cfg_.trig_edge == AOP_TRIG_RISING) == x.bit(tl)) &&
                    !((x.l[0] ^ cfg_.addr_value) & cfg_.addr_mask & 0xFFFFF)) { hit_ = true; hitAt_ = x.t; }
                last_ = x;
                haveLast_ = true;
            }
        if (trg && hit_ && (now >= hitAt_ + post || store_.st.end() - store_.firstState(hitAt_) > (size_t(1) << 19))) {
            for (uint64_t i = store_.firstState(hitAt_ > pre ? hitAt_ - pre : 0); i < store_.st.end() && store_.st.at(i).t <= hitAt_ + post; i++) show.push_back(store_.st.at(i));
            done = true;
        }
        if (!trg) for (; next_ < store_.st.end() && show.size() < 200000; next_++) show.push_back(store_.st.at(next_));
    }
    if (trg) haveLast_ = haveLast_ && !done;
    for (const CapState &x : show) {
        const bool first = !haveLast_;
        if (first && ioT0_ < 0) ioT0_ = qint64(trg ? hitAt_ : x.t) * 10;
        // strobes last: an I/O cycle is read with the address and data of the same moment
        for (int pass = 0; pass < 2; pass++)
            for (int i = 0; i < 96; i++) {
                const bool strobe = i == 45 || i == 46;
                if (strobe != (pass == 1) || id[i] < 0 || !std::binary_search(pins.begin(), pins.end(), id[i])) continue;
                if (first || x.bit(i) != last_.bit(i)) edge(id[i], qint64(std::max(x.t, trg && hitAt_ > pre ? hitAt_ - pre : 0)) * 10, x.bit(i), first);
            }
        last_ = x;
        haveLast_ = true;
    }
    const qint64 end = qint64(done ? hitAt_ + post : now) * 10;
    if (!trg || done) { view_->setLatest(end); if (mirror_) mirror_->setLatest(end); }
    if (!ioPending_.isEmpty()) { ioList_->addTopLevelItems(ioPending_); ioPending_.clear(); }
    const QString miss = lost + quint64(lost_) ? tr("   (%1 changes LOST: choose fewer signals)").arg(lost + quint64(lost_)) : QString();
    const QString msg = QString::fromStdString(engine_.message());
    if (done) {
        stop();
        capState_ = 4;
        view_->zoomToFit();
        status_->setText(tr("Capture complete: %1 changes, %2 I/O cycles").arg(edges_).arg(ioRows_) + miss);
    } else if (!engine_.running()) {
        poll_.stop();
        status_->setText(msg.isEmpty() ? tr("Stopped") : msg);
    } else if (!msg.isEmpty() && !now) status_->setText(msg);
    else if (!trg) status_->setText(tr("Streaming: %1 changes").arg(edges_) + miss);
    else if (hit_) status_->setText(tr("Triggered, collecting..."));
}

void LogicAnalyzer::hideEvent(QHideEvent *e)
{
    if (engine_.running() && !e->spontaneous()) stop();
    QWidget::hideEvent(e);
}

void LogicAnalyzer::stop()
{
    if (source_ >= 0 || engine_.running()) {
        engine_.stop();
        poll_.stop();
        capState_ = 0;
        status_->setText(tr("Stopped"));
        return;
    }
    if (link_) link_->send(AOP_NODE_ISA, AOP_CAPTURE_ABORT);
}

void LogicAnalyzer::onFrame(const Frame &f)
{
    if (f.hdr.type == AOP_STREAM_STATUS && f.payload.size() >= int(sizeof st_)) {
        std::memcpy(&st_, f.payload.constData(), sizeof st_);
        const int was = source_;
        if (!qobject_cast<SimLink *>(link_)) {               // the simulated card answers like the small USB port
            const bool there = st_.gateware && (st_.gateware & 0xF0) != 0x40;
            source_ = there && (st_.usb & 3) == 3 ? int(CapEngine::Usb) : there && (st_.net & 3) == 3 ? int(CapEngine::Net) : -1;
        }
        if (was != source_) updateInfo();
        return;
    }
    if (f.hdr.type == AOP_CAPTURE_STATUS && f.payload.size() >= 1) {
        const char *st[] = {"Stopped", "Streaming...", "Armed - waiting for trigger...", "Triggered - collecting...", "Capture complete"};
        const int s = quint8(f.payload[0]);
        capState_ = s;
        status_->setText(s < 5 ? tr(st[s]) + (lost_ ? tr("   (%1 blocks lost - link budget exceeded)").arg(lost_) : QString()) : QString());
        if (s == 4) {
            view_->zoomToFit();
            if (ioRows_) status_->setText(status_->text() + tr("   -   %1 I/O cycles decoded").arg(ioRows_));
        }
        return;
    }
    if (f.hdr.type != AOP_EDGE_STREAM || f.payload.size() < int(sizeof(aop_edge_hdr_t))) return;
    aop_edge_hdr_t h;
    std::memcpy(&h, f.payload.constData(), sizeof h);
    const int n = std::min<int>(h.count, (f.payload.size() - int(sizeof h)) / int(sizeof(aop_edge_t)));
    qint64 cur = qint64(h.t0_ns);
    const qint64 per = h.period_ns ? h.period_ns : 10;
    const bool snap = h.flags & 1;
    if (snap && ioT0_ < 0)   // window start; the trigger is pre % into the window
        ioT0_ = cur + qint64(pre_->value()) * qint64(window_->currentData().toInt()) * 10;
    for (int i = 0; i < n; i++) {
        aop_edge_t e;
        std::memcpy(&e, f.payload.constData() + sizeof h + i * sizeof e, sizeof e);
        if (e.pin == 0xFF) { cur += qint64(65535) * per; continue; }
        cur += qint64(e.dt) * per;
        if (snap) lvl_[e.pin] = e.level;
        else decodeEdge(e.pin, e.level, cur);
        view_->addEdge(e.pin, cur, e.level);
        if (mirror_) mirror_->addEdge(e.pin, cur, e.level);
        edges_++;
    }
    if (h.flags & 2) {
        lost_++;
        status_->setText(tr("Streaming - %1 block(s) dropped: selected lines exceed the link budget").arg(lost_));
    }
    view_->setLatest(cur);
    if (mirror_) mirror_->setLatest(cur);
    if (capState_ == 3 && ioT0_ >= 0) {   // progress while a triggered capture is read back
        const double winMs = window_->currentData().toInt() / 1000.0;
        const double preMs = winMs * pre_->value() / 100.0;
        const double gotMs = qBound(0.0, (cur - ioT0_) / 1e6 + preMs, winMs);
        status_->setText(tr("Triggered - collecting: %1 of %2 ms (%3 %), %4 edges, %5 I/O cycles")
                             .arg(gotMs, 0, 'f', 3).arg(winMs, 0, 'f', 3).arg(int(gotMs * 100 / std::max(winMs, 1e-9)))
                             .arg(edges_).arg(ioRows_));
    }
    if (!ioPending_.isEmpty()) {
        ioList_->addTopLevelItems(ioPending_);
        ioPending_.clear();
    }
}

// One edge in time order (same-tick SA/SD changes arrive before IOR/IOW): the end of an I/O cycle (IOR/IOW rising,
// AEN low) gives one row with the address and data sampled at that edge.
void LogicAnalyzer::decodeEdge(int pin, int level, qint64 t)
{
    static const int IOR = isaSignalIndex("IOR"), IOW = isaSignalIndex("IOW"), AEN = isaSignalIndex("AEN");
    if ((pin == IOR || pin == IOW) && level == 1 && lvl_.value(pin, 1) == 0 && !lvl_.value(AEN, 0) && ioRows_ < 50000) {
        static QVector<int> sa, sd;
        if (sa.isEmpty()) {
            for (int b = 0; b < 10; b++) sa << isaSignalIndex(QString("SA%1").arg(b));
            for (int b = 0; b < 8; b++) sd << isaSignalIndex(QString("SD%1").arg(b));
        }
        bool have = lvl_.contains(sa[0]) && lvl_.contains(sd[0]);
        if (have) {
            int a = 0, d = 0;
            for (int b = 0; b < 10; b++) a |= lvl_.value(sa[b], 0) << b;
            for (int b = 0; b < 8; b++) d |= lvl_.value(sd[b], 0) << b;
            const bool wr = pin == IOW;
            QString note;
            if (wr && a == 0x080) note = tr("POST code");
            else if (a == 0x070 && wr) note = tr("CMOS index %1%2").arg(d & 0x7F, 2, 16, QChar('0')).arg(d & 0x80 ? tr(", NMI off") : QString());
            else if (a == 0x071) note = tr("CMOS data");
            else if (a == 0x060 || a == 0x064) note = wr ? tr("keyboard controller") : tr("keyboard controller (X-bus: may read FFh)");
            else if (a >= 0x3F8 && a <= 0x3FF) note = "COM1";
            else if (a >= 0x2F8 && a <= 0x2FF) note = "COM2";
            else if (a >= 0x378 && a <= 0x37F) note = "LPT1";
            const qint64 rel = ioT0_ >= 0 ? t - ioT0_ : t;
            auto *it = new QTreeWidgetItem({QString("%1 ms").arg(rel / 1e6, 0, 'f', 4), wr ? tr("write") : tr("read"),
                                            QString("%1h").arg(a, 3, 16, QChar('0')).toUpper(),
                                            QString("%1h").arg(d, 2, 16, QChar('0')).toUpper(), note});
            if (wr && a == 0x080) for (int c = 0; c < 5; c++) it->setForeground(c, QColor(0x5C, 0xD6, 0x5C));
            ioPending_ << it;
            ioRows_++;
        }
    }
    lvl_[pin] = level;
}

void LogicAnalyzer::exportVcd()
{
    const QString fn = QFileDialog::getSaveFileName(this, tr("Export VCD"), "capture.vcd", "VCD (*.vcd)");
    if (fn.isEmpty()) return;
    QFile file(fn);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return;
    QTextStream ts(&file);
    const auto pins = selectedPins();
    const auto &sig = isaSignals();
    auto id = [](int p) { return QString(QChar(33 + p % 90)) + (p >= 90 ? QString(QChar(33 + p / 90)) : QString()); };
    ts << "$date " << QDateTime::currentDateTime().toString(Qt::ISODate) << " $end\n$version ISA Debug Card $end\n"
       << "$timescale 1 ns $end\n$scope module isa $end\n";
    for (int p : pins) ts << "$var wire 1 " << id(p) << " " << sig[p].name << " $end\n";
    ts << "$upscope $end\n$enddefinitions $end\n";
    struct E { qint64 t; int pin; int lvl; };
    QVector<E> all;
    const qint64 t0 = view_->earliest();
    for (int p : pins)
        for (const auto &tr : view_->transitions(p)) all.push_back({tr.first - t0, p, tr.second});
    std::stable_sort(all.begin(), all.end(), [](const E &a, const E &b) { return a.t < b.t; });
    qint64 last = -1;
    for (const auto &e : all) {
        if (e.t != last) { ts << "#" << e.t << "\n"; last = e.t; }
        ts << e.lvl << id(e.pin) << "\n";
    }
    status_->setText(tr("Exported %1 edges to %2 (open with PulseView / GTKWave)").arg(all.size()).arg(fn));
}
