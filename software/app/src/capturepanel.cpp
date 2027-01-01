#include "capturepanel.h"
#include "isasignals.h"
#include "logicview.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QHideEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardPaths>
#include <QTableView>
#include <QVBoxLayout>
#include <algorithm>
#include <cstring>

namespace {
std::filesystem::path path(const QString &s) { return std::filesystem::path(s.toStdWString()); }

QString portNote(uint32_t a)
{
    if (a <= 0x1F) return "DMA controller 1";
    if (a <= 0x3F) return "Interrupt controller 1";
    if (a <= 0x5F) return "Timer";
    if (a == 0x60 || a == 0x64) return "Keyboard controller";
    if (a == 0x61) return "Speaker / system control";
    if (a == 0x70 || a == 0x71) return "CMOS / clock";
    if (a >= 0x80 && a <= 0x8F) return a == 0x80 ? "POST code" : "DMA page";
    if (a >= 0xA0 && a <= 0xBF) return "Interrupt controller 2";
    if (a >= 0xC0 && a <= 0xDF) return "DMA controller 2";
    if ((a >= 0x1F0 && a <= 0x1F7) || a == 0x3F6) return "Hard disk (IDE 1)";
    if ((a >= 0x170 && a <= 0x177) || a == 0x376) return "Hard disk (IDE 2)";
    if (a >= 0x200 && a <= 0x207) return "Joystick";
    if (a >= 0x220 && a <= 0x22F) return "Sound card";
    if (a >= 0x2F8 && a <= 0x2FF) return "COM2";
    if (a >= 0x378 && a <= 0x37F) return "LPT1";
    if (a >= 0x3B0 && a <= 0x3DF) return "Video";
    if (a >= 0x3F0 && a <= 0x3F7) return "Floppy";
    if (a >= 0x3F8 && a <= 0x3FF) return "COM1";
    return {};
}
}

// ------------------------------------------------------------------ list
void CycleModel::sync()
{
    beginResetModel();
    {
        std::lock_guard<std::mutex> g(s_.m);
        rows_ = int(s_.shown.size());
        gone_ = s_.gone;
    }
    endResetModel();
}

// While the display stands still the capture goes on: a row keeps its cycle until the memory is needed again, then it goes blank.
bool CycleModel::cycle(int row, CapCycle &c, CapCycle *before) const
{
    std::lock_guard<std::mutex> g(s_.m);
    const auto &v = s_.shown;
    const uint64_t off = s_.gone - gone_;
    if (row < 0 || row >= rows_ || uint64_t(row) < off || uint64_t(row) - off >= v.size()) return false;
    const size_t k = size_t(uint64_t(row) - off);
    c = s_.cyc.at(v[k]);
    if (before) *before = k ? s_.cyc.at(v[k - 1]) : c;
    return true;
}

int CycleModel::rowOf(uint64_t n) const
{
    std::lock_guard<std::mutex> g(s_.m);
    const auto it = std::lower_bound(s_.shown.begin(), s_.shown.end(), n);
    return it != s_.shown.end() && *it == n ? int(it - s_.shown.begin()) : -1;
}

QVariant CycleModel::headerData(int s, Qt::Orientation o, int role) const
{
    if (o != Qt::Horizontal || role != Qt::DisplayRole) return {};
    static const char *const h[] = {QT_TRANSLATE_NOOP("CapturePanel", "Time (µs)"), QT_TRANSLATE_NOOP("CapturePanel", "Since last (µs)"), QT_TRANSLATE_NOOP("CapturePanel", "Cycle"), QT_TRANSLATE_NOOP("CapturePanel", "Address"), QT_TRANSLATE_NOOP("CapturePanel", "Data"), QT_TRANSLATE_NOOP("CapturePanel", "Length"), QT_TRANSLATE_NOOP("CapturePanel", "Note")};
    return CapturePanel::tr(h[s]);
}

QVariant CycleModel::data(const QModelIndex &i, int role) const
{
    if (role == Qt::ForegroundRole) {
        CapCycle c;
        static const QColor col[8] = {QColor(0x4D, 0xA3, 0xFF), QColor(0xFF, 0xC9, 0x4D), QColor(0x5C, 0xD6, 0x5C), QColor(0xFF, 0x9F, 0x1C),
                                      QColor(0xC0, 0x7C, 0xFF), QColor(0xC0, 0x7C, 0xFF), QColor(0x8A, 0x90, 0x99), QColor(0xFF, 0x5C, 0x5C)};
        if (i.column() == 2 && cycle(i.row(), c)) return col[c.kind];
        return {};
    }
    if (role == Qt::TextAlignmentRole && (i.column() < 2 || i.column() == 5)) return int(Qt::AlignRight | Qt::AlignVCenter);
    if (role != Qt::DisplayRole) return {};
    CapCycle c, b;
    if (!cycle(i.row(), c, &b)) return {};
    const bool lost = c.kind == CK_LOST;
    switch (i.column()) {
    case 0: return QString::number(double(c.t) / 100, 'f', 2);
    case 1: return QString::number((double(c.t) - double(b.t)) / 100, 'f', 2);
    case 2: return QString(kCapKind[c.kind]);
    case 3: return lost ? QString() : QString("%1").arg(c.addr, c.kind <= CK_IOW ? 4 : 6, 16, QChar('0')).toUpper();
    case 4:
        if (lost || c.kind == CK_REFRESH) return {};
        return (c.flags & CF_SBHE_N) ? QString("%1").arg(c.data & 0xFF, 2, 16, QChar('0')).toUpper() : QString("%1").arg(c.data, 4, 16, QChar('0')).toUpper();
    case 5: return lost ? QString() : QString("%1 ns").arg(c.ticks * 10);
    default: break;
    }
    if (lost) {
        static const char *const w[] = {"line changes the card had no room for", "bus cycles", "audio samples", "network datagrams"};
        return QString("%1 %2 missing here").arg(c.addr).arg(w[c.data & 3]);
    }
    QStringList n;
    if (c.dack < 8) n << QString("DMA channel %1").arg(c.dack);
    if (!(c.flags & CF_SBHE_N) && c.kind != CK_REFRESH) n << "16 bit";
    if (c.flags & CF_WAIT) n << "waited";
    if (c.flags & CF_ZWS) n << "zero wait";
    if (c.kind <= CK_IOW && !portNote(c.addr & 0x3FF).isEmpty()) n << portNote(c.addr & 0x3FF);
    return n.join(", ");
}

// ------------------------------------------------------------------ window
CapturePanel::CapturePanel(QWidget *parent) : QWidget(parent, Qt::Window), model_(new CycleModel(store_, this))
{
    setWindowTitle(tr("Fast capture"));
    resize(1400, 860);
    auto *top = new QVBoxLayout(this);
    auto hex = [](const QString &t, const QString &hint, int w) {
        auto *e = new QLineEdit(t);
        e->setValidator(new QRegularExpressionValidator(QRegularExpression("[0-9A-Fa-f]{0,6}"), e));
        e->setPlaceholderText(hint);
        e->setMaximumWidth(w);
        return e;
    };

    // ---- what the card sends
    auto *r1 = new QHBoxLayout;
    source_ = new QComboBox;
    source_->addItem(tr("Ethernet"), int(CapEngine::Net));
    source_->addItem(tr("USB 2.0 (second cable)"), int(CapEngine::Usb));
    source_->addItem(tr("Simulated card"), int(CapEngine::Sim));
    source_->setToolTip(tr("Rev 15 cards only. Ethernet needs a gigabit port, a direct cable is best."));
    run_ = new QPushButton(tr("Start"));
    run_->setObjectName("go");
    auto *open = new QPushButton(tr("Open recording..."));
    record_ = new QCheckBox(tr("Record to a file"));
    record_->setToolTip(tr("Everything the card sends, also what no longer fits in memory. Up to about 35 MB/s."));
    r1->addWidget(new QLabel(tr("From")));
    r1->addWidget(source_);
    r1->addWidget(run_);
    r1->addWidget(record_);
    r1->addWidget(open);
    r1->addSpacing(16);
    r1->addWidget(new QLabel(tr("Capture")));
    cycles_ = new QCheckBox(tr("Bus cycles:"));
    cycles_->setChecked(true);
    r1->addWidget(cycles_);
    const char *const kn[4] = {QT_TR_NOOP("I/O"), QT_TR_NOOP("Memory"), QT_TR_NOOP("DMA"), QT_TR_NOOP("Refresh")};
    for (int i = 0; i < 4; i++) {
        kind_[i] = new QCheckBox(tr(kn[i]));
        kind_[i]->setChecked(i < 3);
        r1->addWidget(kind_[i]);
        connect(cycles_, &QCheckBox::toggled, kind_[i], &QWidget::setEnabled);
    }
    lines_ = new QCheckBox(tr("Line changes"));
    lines_->setToolTip(tr("Every change of every slot line except the two clocks, 10 ns steps. Much more data than bus cycles."));
    r1->addWidget(lines_);
    audio_ = new QCheckBox(tr("Audio"));
    audio_->setToolTip(tr("Audio input samples. Only useful in a recording (tools/rev15/capture.py --file ... --wav ...)."));
    r1->addWidget(audio_);
    r1->addStretch();
    top->addLayout(r1);

    // ---- what is shown, and when to stop
    auto *r2 = new QHBoxLayout;
    r2->addWidget(new QLabel(tr("Show")));
    for (int i = 0; i < 4; i++) {
        show_[i] = new QCheckBox(tr(kn[i]));
        show_[i]->setChecked(true);
        r2->addWidget(show_[i]);
        connect(show_[i], &QCheckBox::toggled, this, &CapturePanel::applyFilter);
    }
    from_ = hex("", tr("from"), 80);
    to_ = hex("", tr("to"), 80);
    data_ = hex("", tr("any"), 60);
    r2->addWidget(new QLabel(tr("address")));
    r2->addWidget(from_);
    r2->addWidget(to_);
    r2->addWidget(new QLabel(tr("data")));
    r2->addWidget(data_);
    for (auto *e : {from_, to_, data_}) connect(e, &QLineEdit::editingFinished, this, &CapturePanel::applyFilter);
    r2->addSpacing(16);
    stopOn_ = new QCheckBox(tr("Stop at address"));
    stopOn_->setToolTip(tr("Stops the capture this many cycles after the first cycle with this address (and data, if given)."));
    stopAddr_ = hex("80", "", 80);
    stopData_ = hex("", tr("any"), 60);
    after_ = new QSpinBox;
    after_->setRange(0, 1000000);
    after_->setValue(1000);
    after_->setSuffix(tr(" cycles later"));
    stopTrig_ = new QCheckBox(tr("at trigger in"));
    stopTrig_->setToolTip(tr("Stops the capture this many cycles after the trigger input goes high. Needs a card with that input, and Line changes on."));
    connect(stopTrig_, &QCheckBox::toggled, this, [this](bool on) { if (on) lines_->setChecked(true); });
    r2->addWidget(stopOn_);
    r2->addWidget(stopAddr_);
    r2->addWidget(new QLabel(tr("data")));
    r2->addWidget(stopData_);
    r2->addWidget(stopTrig_);
    r2->addWidget(after_);
    r2->addStretch();
    follow_ = new QCheckBox(tr("Follow"));
    follow_->setChecked(true);
    auto *csv = new QPushButton(tr("Save list..."));
    auto *vcd = new QPushButton(tr("Save lines (VCD)..."));
    r2->addWidget(follow_);
    r2->addWidget(csv);
    r2->addWidget(vcd);
    top->addLayout(r2);

    table_ = new QTableView;
    table_->setModel(model_);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setShowGrid(false);
    table_->verticalHeader()->hide();
    table_->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    table_->verticalHeader()->setDefaultSectionSize(22);
    table_->horizontalHeader()->setStretchLastSection(true);
    const int w[] = {150, 120, 110, 90, 70, 90};
    for (int i = 0; i < 6; i++) table_->setColumnWidth(i, w[i]);

    auto *low = new QWidget;
    auto *lv = new QVBoxLayout(low);
    lv->setContentsMargins(0, 0, 0, 0);
    auto *r3 = new QHBoxLayout;
    span_ = new QComboBox;
    for (int us : {5, 20, 100, 500, 2000}) span_->addItem(us < 1000 ? tr("%1 µs").arg(us) : tr("%1 ms").arg(us / 1000), us);
    span_->setCurrentIndex(1);
    linesNote_ = new QLabel;
    linesNote_->setObjectName("muted");
    r3->addWidget(new QLabel(tr("Lines around the selected cycle")));
    r3->addWidget(span_);
    r3->addWidget(linesNote_, 1);
    lv->addLayout(r3);
    view_ = new LogicView;
    view_->setFollow(false);
    auto *scroll = new QScrollArea;
    scroll->setWidget(view_);
    scroll->setWidgetResizable(true);
    lv->addWidget(scroll, 1);
    QVector<LogicView::Lane> lanes;
    QVector<int> used;
    for (const auto &b : isaBuses()) { lanes.push_back({b.name, b.pins, QColor(0x4D, 0xA3, 0xFF)}); used += b.pins; }
    for (int i = 0; i < isaSignals().size(); i++) {
        const auto &s = isaSignals()[i];
        if (used.contains(i) || QString(s.group) == "Clocks") continue;
        lanes.push_back({s.name, {i}, QString(s.group).contains("IRQ") ? QColor(0xFF, 0x5C, 0x5C) : QString(s.group).contains("DMA") ? QColor(0xC0, 0x7C, 0xFF) : QColor(0xFF, 0xC9, 0x4D)});
    }
    view_->setLanes(lanes);

    auto *split = new QSplitter(Qt::Vertical);
    split->addWidget(table_);
    split->addWidget(low);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 2);
    top->addWidget(split, 1);
    card_ = new QLabel;
    card_->setObjectName("muted");
    status_ = new QLabel(tr("Press Start."));
    top->addWidget(status_);
    top->addWidget(card_);

    connect(run_, &QPushButton::clicked, this, [this] { was_ ? stop() : start(); });
    connect(open, &QPushButton::clicked, this, [this] {
        const QString fn = QFileDialog::getOpenFileName(this, tr("Open recording"), {}, tr("Capture (*.isa);;All files (*)"));
        if (!fn.isEmpty()) openFile(fn);
    });
    connect(csv, &QPushButton::clicked, this, [this] { save(false); });
    connect(vcd, &QPushButton::clicked, this, [this] { save(true); });
    connect(table_->selectionModel(), &QItemSelectionModel::currentRowChanged, this, [this](const QModelIndex &i) {
        CapCycle c;
        if (!i.isValid() || !model_->cycle(i.row(), c)) return;
        follow_->setChecked(false);                          // the person looks at one cycle: hold the display
        showLines(c.t);
    });
    connect(span_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] {
        CapCycle c;
        if (model_->cycle(table_->currentIndex().row(), c)) showLines(c.t);
    });
    connect(follow_, &QCheckBox::toggled, this, [this](bool on) { if (on) { model_->sync(); table_->scrollToBottom(); } });
    connect(&timer_, &QTimer::timeout, this, &CapturePanel::tick);
    timer_.setInterval(200);
}

void CapturePanel::setLink(Link *l)
{
    link_ = l;
    haveSt_ = false;
    st_ = {};
    card_->clear();
    if (l) l->send(AOP_NODE_ISA, AOP_STREAM_CFG);            // empty = ask only; other cards do not answer
}

void CapturePanel::onFrame(const Frame &f)
{
    if (f.hdr.type != AOP_STREAM_STATUS || f.payload.size() < int(sizeof st_)) return;
    std::memcpy(&st_, f.payload.constData(), sizeof st_);
    haveSt_ = true;
    if (!st_.gateware) { card_->setText(tr("Card: the FPGA is not running")); return; }
    if ((st_.gateware & 0xF0) == 0x40) { card_->setText(tr("Card: loaded with the graphics card design, which has no capture stream")); return; }
    const QString net = !(st_.net & 1) ? tr("no cable or no link") : !(st_.net & 2) ? tr("link is not gigabit, no capture possible") : tr("gigabit link");
    const QString usb = !(st_.usb & 1) ? tr("not connected") : (st_.usb & 2) ? tr("high speed") : tr("full speed only, too slow for most captures");
    card_->setText(tr("Card: Ethernet %1 (%2.%3.%4.%5), USB 2.0 %6, records dropped by the card %7")
                       .arg(net).arg(st_.ip[0]).arg(st_.ip[1]).arg(st_.ip[2]).arg(st_.ip[3]).arg(usb).arg(st_.drops));
}

// Tell the card what to send. Without a connection to its main USB port it sends what it was last told (after power-up: all but refresh).
void CapturePanel::configure()
{
    if (!link_) return;
    aop_stream_cfg_t c{};
    c.sources = uint8_t((cycles_->isChecked() ? AOP_STS_CYCLES : 0) | (lines_->isChecked() ? AOP_STS_LINES : 0) | (audio_->isChecked() ? AOP_STS_AUDIO : 0));
    c.dest = source_->currentData().toInt() == CapEngine::Usb ? AOP_STD_USB : AOP_STD_NET;
    for (int i = 0; i < 4; i++) c.kinds |= uint8_t(kind_[i]->isChecked() << i);
    c.flags = AOP_STF_MASK | AOP_STF_CLEAR;
    for (int i = 0; i < 96; i++)
        if (*kCapLine[i] && std::strcmp(kCapLine[i], "CLK") && std::strcmp(kCapLine[i], "OSC")) c.mask[i / 8] |= uint8_t(1u << (i % 8));
    link_->send(AOP_NODE_ISA, AOP_STREAM_CFG, &c, sizeof c);
}

bool CapturePanel::filter(CapFilter &f) const
{
    f.kinds = uint8_t((show_[0]->isChecked() ? 3 : 0) | (show_[1]->isChecked() ? 12 : 0) | (show_[2]->isChecked() ? 48 : 0) | (show_[3]->isChecked() ? 64 : 0) | 128);
    f.lo = from_->text().isEmpty() ? 0 : from_->text().toUInt(nullptr, 16);
    f.hi = to_->text().isEmpty() ? (from_->text().isEmpty() ? 0xFFFFFF : f.lo) : to_->text().toUInt(nullptr, 16);
    f.data = data_->text().isEmpty() ? -1 : int(data_->text().toUInt(nullptr, 16) & 0xFFFF);
    return f.lo <= f.hi;
}

void CapturePanel::applyFilter()
{
    CapFilter f;
    filter(f);
    { std::lock_guard<std::mutex> g(store_.m); store_.setFilter(f); }
    model_->sync();
    if (follow_->isChecked()) table_->scrollToBottom();
}

void CapturePanel::start()
{
    if (before) before();
    CapEngine::Setup s;
    s.source = CapEngine::Source(source_->currentData().toInt());
    s.cycles = cycles_->isChecked();
    s.lines = lines_->isChecked();
    if (haveSt_) { std::memcpy(s.card, st_.ip, 4); if (st_.port) s.port = st_.port; }
    if (record_->isChecked()) {
        const QString def = QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).filePath(QDateTime::currentDateTime().toString("'capture-'yyyyMMdd-HHmmss'.isa'"));
        const QString fn = QFileDialog::getSaveFileName(this, tr("Record to"), def, tr("Capture (*.isa)"));
        if (fn.isEmpty()) return;
        s.record = path(fn);
    }
    if (s.source != CapEngine::Sim) configure();
    begin(s);
}

void CapturePanel::begin(const CapEngine::Setup &s)
{
    engine_.stop();
    CapFilter f, h;
    filter(f);
    h.lo = h.hi = stopAddr_->text().toUInt(nullptr, 16);
    h.data = stopData_->text().isEmpty() ? -1 : int(stopData_->text().toUInt(nullptr, 16) & 0xFFFF);
    {
        std::lock_guard<std::mutex> g(store_.m);
        store_.clear();
        store_.setFilter(f);
        store_.setStop(stopOn_->isChecked() && !stopAddr_->text().isEmpty(), h, uint32_t(after_->value()));
        store_.setStopTrig(stopTrig_->isChecked(), uint32_t(after_->value()));
    }
    model_->sync();
    view_->clear();
    follow_->setChecked(true);
    lastBytes_ = 0;
    lastMs_ = QDateTime::currentMSecsSinceEpoch();
    rate_ = 0;
    ticks_ = 0;
    engine_.start(s);
    was_ = true;
    run_->setText(tr("Stop"));
    timer_.start();
}

void CapturePanel::openFile(const QString &fn)
{
    CapEngine::Setup s;
    s.source = CapEngine::File;
    s.file = path(fn);
    begin(s);
}

void CapturePanel::stop()
{
    engine_.stop();
    tick();
}

void CapturePanel::hideEvent(QHideEvent *e)
{
    if (was_ && !e->spontaneous()) stop();                   // closed, not minimised
    QWidget::hideEvent(e);
}

void CapturePanel::tick()
{
    const qint64 ms = QDateTime::currentMSecsSinceEpoch();
    const quint64 b = engine_.bytes;
    if (ms - lastMs_ >= 1000) { rate_ = double(b - lastBytes_) / double(ms - lastMs_) / 1000; lastBytes_ = b; lastMs_ = ms; }
    bool frozen;
    uint64_t hit, now, cycles, states, lost, bad;
    {
        std::lock_guard<std::mutex> g(store_.m);
        frozen = store_.frozen; hit = store_.hit; now = store_.now(); cycles = store_.cyc.end(); states = store_.st.end(); lost = store_.lost; bad = store_.bad;
    }
    if (frozen && engine_.running()) engine_.stop();
    const bool on = engine_.running();
    if (follow_->isChecked() && !(frozen && was_)) {
        model_->sync();
        table_->scrollToBottom();
        if (states) { const uint64_t half = uint64_t(span_->currentData().toInt()) * 50; showLines(now > half ? now - half : 0); }
    }
    QStringList s;
    const QString m = QString::fromStdString(engine_.message());
    if (!m.isEmpty()) s << m;
    s << tr("%L1 cycles, %L2 line changes, %3 MB").arg(cycles).arg(states).arg(double(b) / 1e6, 0, 'f', 1);
    if (on) s << tr("%1 MB/s").arg(rate_, 0, 'f', 1);
    if (engine_.recorded) s << tr("%1 MB recorded").arg(double(engine_.recorded) / 1e6, 0, 'f', 1);
    s << (lost ? tr("%L1 records LOST (marked in the list)").arg(lost) : tr("nothing lost"));
    if (bad) s << tr("%L1 records damaged").arg(bad);
    if (frozen) s << tr("stopped by the stop condition");
    status_->setText(s.join(" · "));
    if (on && link_ && ++ticks_ % 5 == 0) link_->send(AOP_NODE_ISA, AOP_STREAM_CFG);
    if (!on && was_) {
        was_ = false;
        timer_.stop();
        run_->setText(tr("Start"));
        model_->sync();
        const int row = hit == UINT64_MAX ? -1 : model_->rowOf(hit);
        if (row >= 0) { table_->setCurrentIndex(model_->index(row, 0)); table_->scrollTo(model_->index(row, 0), QAbstractItemView::PositionAtCenter); }
        else table_->scrollToBottom();
    }
}

void CapturePanel::showLines(uint64_t t)
{
    static const QVector<int> pin = [] {
        QVector<int> v(96, -1);
        for (int i = 0; i < 96; i++) if (*kCapLine[i]) v[i] = isaSignalIndex(kCapLine[i]);
        return v;
    }();
    const uint64_t half = uint64_t(span_->currentData().toInt()) * 50;               // half of the window in 10 ns ticks
    std::vector<CapState> s;
    {
        std::lock_guard<std::mutex> g(store_.m);
        if (store_.st.end() == store_.st.begin()) { view_->clear(); linesNote_->setText(tr("none captured: switch on 'Line changes' and start again")); return; }
        for (uint64_t i = store_.firstState(t > half ? t - half : 0); i < store_.st.end() && s.size() < 50000 && (s.empty() || store_.st.at(i).t <= t + half); i++)
            s.push_back(store_.st.at(i));
    }
    view_->clear();
    for (size_t k = 0; k < s.size(); k++)
        for (int i = 0; i < 96; i++)
            if (pin[i] >= 0 && (!k || s[k].bit(i) != s[k - 1].bit(i))) view_->addEdge(pin[i], qint64(s[k].t) * 10, s[k].bit(i));
    view_->setLatest(std::max<qint64>(qint64(s.back().t) * 10 + 100, qint64(t) * 10));
    view_->zoomToFit();
    linesNote_->setText(s.back().t + 2 * half < t || s.front().t > t + half ? tr("no line changes in memory for that time") : tr("%1 changes").arg(s.size()));
}

void CapturePanel::save(bool vcd)
{
    const QString fn = QFileDialog::getSaveFileName(this, vcd ? tr("Save lines") : tr("Save list"), vcd ? "capture.vcd" : "capture.csv", vcd ? "VCD (*.vcd)" : "CSV (*.csv)");
    if (fn.isEmpty()) return;
    std::ofstream o(path(fn), std::ios::binary | std::ios::trunc);
    std::lock_guard<std::mutex> g(store_.m);
    const bool ok = o && (vcd ? store_.writeVcd(o) : store_.writeCsv(o));
    status_->setText(ok ? tr("Saved %1").arg(fn) : tr("Could not write %1").arg(fn));
}
