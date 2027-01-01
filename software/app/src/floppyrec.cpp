#include "floppyrec.h"
#include "floppylines.h"
#include "logicview.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTextStream>
#include <QVBoxLayout>
#include <algorithm>
#include <cstring>

namespace {
struct Ev { uint64_t t; quint16 l; quint8 kind; };
const quint16 kData = AOP_FL_RDATA | AOP_FL_WDATA;
}

FloppyRec::FloppyRec(QWidget *parent) : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    auto *t = new QLabel(tr("RECORD ALL LINES OVER TIME"));
    t->setObjectName("cardTitle");
    v->addWidget(t);
    auto *h = new QHBoxLayout;
    line_ = new QComboBox;
    line_->setToolTip(tr("The recording is made around this moment"));
    edge_ = new QComboBox;
    edge_->addItem(tr("comes on"), AOP_TRIG_RISING);
    edge_->addItem(tr("goes off"), AOP_TRIG_FALLING);
    edge_->addItem(tr("changes"), AOP_TRIG_ANY);
    track_ = new QSpinBox;
    track_->setMinimum(-1);
    track_->setSpecialValueText(tr("any track"));
    track_->setPrefix(tr("track "));
    track_->setValue(-1);
    window_ = new QComboBox;
    for (int ms : {5, 50, 200, 250, 1000, 5000, 20000}) window_->addItem(ms < 1000 ? tr("%1 ms").arg(ms) : tr("%1 s").arg(ms / 1000), ms);
    window_->setCurrentIndex(3);
    window_->setToolTip(tr("One turn of the disk takes 200 ms (167 ms at 360 turns a minute)"));
    pre_ = new QSpinBox;
    pre_->setRange(0, 90);
    pre_->setValue(20);
    pre_->setSuffix(tr(" % before"));
    run_ = new QPushButton(tr("Record"));
    now_ = new QPushButton(tr("Now"));
    now_->setToolTip(tr("Don't wait for the signal"));
    h->addWidget(run_);
    h->addWidget(now_);
    h->addWidget(new QLabel(tr("when")));
    h->addWidget(line_);
    h->addWidget(edge_);
    h->addWidget(new QLabel(tr("on")));
    h->addWidget(track_);
    h->addSpacing(8);
    h->addWidget(window_);
    h->addWidget(pre_);
    h->addStretch(1);
    v->addLayout(h);
    auto *h2 = new QHBoxLayout;
    pulsesOn_ = new QCheckBox(tr("Read and write data too"));
    pulsesOn_->setToolTip(tr("Every pulse from and to the head. There is room for about 128,000 of them, a bit more than one turn of a 1.44 MB disk."));
    busOn_ = new QCheckBox(tr("Record the ISA bus as well"));
    busOn_->setToolTip(tr("Starts the logic analyser at the same moment. It uses the card's trigger out, so that pin gives a pulse too."));
    fit_ = new QPushButton(tr("Show all"));
    save_ = new QPushButton(tr("Save (VCD)..."));
    save_->setToolTip(tr("For PulseView or GTKWave"));
    open_ = new QPushButton(tr("Open..."));
    open_->setToolTip(tr("A recording of the card (.frec)"));
    h2->addWidget(pulsesOn_);
    h2->addWidget(busOn_);
    h2->addStretch(1);
    for (auto *b : {fit_, save_, open_}) h2->addWidget(b);
    v->addLayout(h2);
    info_ = new QLabel;
    info_->setWordWrap(true);
    v->addWidget(info_);
    view_ = new LogicView;
    view_->setFollow(false);
    auto *sa = new QScrollArea;
    sa->setWidget(view_);
    sa->setWidgetResizable(true);
    sa->setMinimumHeight(110);
    v->addWidget(sa, 1);

    connect(run_, &QPushButton::clicked, this, [this] { busy_ ? stop() : arm(); });
    connect(now_, &QPushButton::clicked, this, &FloppyRec::now);
    connect(fit_, &QPushButton::clicked, view_, &LogicView::zoomToFit);
    connect(save_, &QPushButton::clicked, this, &FloppyRec::save);
    connect(open_, &QPushButton::clicked, this, [this] {
        QFile f(QFileDialog::getOpenFileName(this, tr("Open a recording"), {}, tr("Floppy recording (*.frec)")));
        if (f.fileName().isEmpty() || !f.open(QIODevice::ReadOnly)) return;
        if (!load(f.readAll())) { problem_ = tr("That is not a floppy recording, or it is damaged."); refresh(); }
    });
    again_.setSingleShot(true);
    connect(&again_, &QTimer::timeout, this, [this] {
        if (++tries_ > 4) {
            busy_ = false;
            problem_ = data_.isEmpty() && state_ == AOP_FRS_NONE ? tr("No answer: this needs a card with a BIOS module and its software 0.4 or newer.") : tr("The card stopped answering while the recording was fetched. Try again.");
            refresh();
        } else if (state_ == AOP_FRS_DONE) ask();
        else again_.start(1000);
    });
    lanes();
    refresh();
}

void FloppyRec::lanes()
{
    const int was = line_->count() ? line_->currentData().toInt() : int(fl::INDEX);
    line_->clear();
    QVector<LogicView::Lane> l;
    for (int i = 0; i < fl::LINES; i++) {
        const QString n = floppyLineName(i, shugart_);
        if (i != fl::RDATA && i != fl::WDATA) line_->addItem(n, i);
        l.push_back({n.section(':', 0, 0), {i}, i == fl::WGATE || i == fl::WDATA ? QColor(0xFF, 0x5C, 0x5C) : i < fl::INDEX ? QColor(0x4D, 0xA3, 0xFF) : QColor(0x5C, 0xD6, 0x5C)});
    }
    line_->setCurrentIndex(std::max(0, line_->findData(was)));
    lanes_ = l;
    order(0);
}

void FloppyRec::order(uint32_t moving)                                      // lines that change first, then what the drive says, then the rest
{
    auto l = lanes_;
    if (moving && !(moving & kData)) l.erase(std::remove_if(l.begin(), l.end(), [](const auto &a) { return kData >> a.pins[0] & 1; }), l.end());   // no pulses recorded
    const auto rank = [&](const LogicView::Lane &a) { return (moving >> a.pins[0] & 1 ? 0 : 2) + (a.pins[0] >= fl::INDEX ? 0 : 1); };
    std::stable_sort(l.begin(), l.end(), [&](const auto &a, const auto &b) { return rank(a) < rank(b); });
    view_->setLanes(l);
}

void FloppyRec::setLink(Link *l)
{
    link_ = l;
    ready_ = busy_ = false;
    again_.stop();
    problem_.clear();
    refresh();
}

void FloppyRec::setReady(bool ready, bool shugart, int tracks)
{
    if (shugart != shugart_) { shugart_ = shugart; lanes(); }
    track_->setMaximum(tracks + 1);
    if (ready == ready_) return;
    ready_ = ready;
    if (!ready && busy_ && state_ != AOP_FRS_DONE) { busy_ = false; again_.stop(); }
    refresh();
}

void FloppyRec::choose(int line, int edge, int track, int ms, bool data, bool bus)
{
    line_->setCurrentIndex(line_->findData(line));
    edge_->setCurrentIndex(edge_->findData(edge));
    track_->setValue(track);
    window_->setCurrentIndex(window_->findData(ms));
    pulsesOn_->setChecked(data);
    busOn_->setChecked(bus);
}

void FloppyRec::send(uint8_t op)
{
    if (!link_) return;
    aop_floppy_rec_t c{};
    c.op = op;
    c.cyl = -1;
    if (op == AOP_FR_ARM) {
        const uint16_t bit = uint16_t(1u << line_->currentData().toInt());
        const int e = edge_->currentData().toInt();
        c.on_active = e != AOP_TRIG_FALLING ? bit : 0;
        c.on_release = e != AOP_TRIG_RISING ? bit : 0;
        c.pre_pct = uint8_t(pre_->value());
        c.flags = busOn_->isChecked() ? AOP_FRF_BUS : 0;
        c.record = uint16_t(0x7FFF & (pulsesOn_->isChecked() ? 0x7FFF : ~kData));
        c.cyl = int16_t(track_->value());
        c.window_us = uint32_t(window_->currentData().toInt()) * 1000u;
    }
    link_->send(AOP_NODE_BIOS, AOP_FLOPPY_REC, &c, sizeof c);
}

void FloppyRec::arm()
{
    if (!ready_ || busy_) return;
    problem_.clear();
    result_.clear();
    bus_.clear();
    state_ = AOP_FRS_NONE;
    loaded_ = false;
    data_.clear();
    pulses_ = 0;
    view_->clear();
    view_->setMarker(-1);
    busy_ = true;
    tries_ = 2;
    again_.start(1000);
    if (busOn_->isChecked()) emit busWanted();
    send(AOP_FR_ARM);
    refresh();
}

void FloppyRec::stop() { if (state_ == AOP_FRS_DONE) { busy_ = false; again_.stop(); refresh(); } else send(AOP_FR_STOP); }
void FloppyRec::now() { if (busy_) send(AOP_FR_NOW); }

void FloppyRec::ask()                                                       // the next piece of the recording
{
    const uint32_t have = uint32_t(data_.size());
    aop_romemu_read_t r{have, std::min(1008u, s_.bytes - have)};
    link_->send(AOP_NODE_BIOS, AOP_FLOPPY_REC_READ, &r, sizeof r);
    again_.start(700);
}

void FloppyRec::onFrame(const Frame &f)
{
    if (f.hdr.type == AOP_FLOPPY_SYNC && f.payload.size() >= int(sizeof(aop_floppy_sync_t))) {
        aop_floppy_sync_t y;
        std::memcpy(&y, f.payload.constData(), sizeof y);
        bus_ = y.err ? tr("The card has no trigger out for the ISA bus recording.") : tr("The ISA bus recording's TRIG_OUT came %1 µs after this trigger.").arg(y.delay_ns / 1000.0, 0, 'f', 1);
        refresh();
        return;
    }
    if (f.hdr.src != AOP_NODE_BIOS || !busy_) return;
    if (f.hdr.type == AOP_FLOPPY_REC_STATUS && f.payload.size() >= int(sizeof s_)) {
        std::memcpy(&s_, f.payload.constData(), sizeof s_);
        again_.stop();
        if (s_.err) {
            busy_ = false;
            problem_ = s_.err == AOP_RX_NOT_ON ? tr("The card had already let go of the drive.") : s_.err == AOP_RX_BUSY ? tr("The card is busy as a stand-in BIOS or as a drive. Stop that first.") : tr("The card refused the recording (%1).").arg(s_.err);
        } else {
            if (state_ == AOP_FRS_DONE) return;                             // being fetched already
            state_ = s_.state;
            if (state_ == AOP_FRS_DONE) {
                tries_ = 0;
                if (s_.bytes && s_.bytes <= AOP_FREC_BLOCK * AOP_FREC_BLOCKS) ask(); else { busy_ = false; problem_ = tr("Nothing was recorded."); }
            } else if (state_ == AOP_FRS_NONE) { busy_ = false; problem_ = tr("The card stopped recording."); }
        }
        refresh();
        return;
    }
    if (f.hdr.type != AOP_FLOPPY_REC_DATA || f.payload.size() <= 4 || state_ != AOP_FRS_DONE) return;
    uint32_t at;
    std::memcpy(&at, f.payload.constData(), 4);
    if (at != uint32_t(data_.size())) return;                               // an old answer
    data_ += f.payload.mid(4);
    tries_ = 0;
    if (uint32_t(data_.size()) < s_.bytes) { ask(); refresh(); return; }
    again_.stop();
    busy_ = false;
    show(s_);
    refresh();
}

bool FloppyRec::load(const QByteArray &file)
{
    aop_floppy_rec_status_t s;
    if (busy_ || file.size() <= qsizetype(sizeof s)) return false;
    std::memcpy(&s, file.constData(), sizeof s);
    if (s.state != AOP_FRS_DONE || !s.unit_ns || s.unit_ns > 1000 || s.bytes != uint32_t(file.size() - qsizetype(sizeof s))) return false;
    data_ = file.mid(sizeof s);
    problem_.clear();
    bus_.clear();
    state_ = AOP_FRS_DONE;
    show(s);
    refresh();
    return loaded_;
}

void FloppyRec::show(const aop_floppy_rec_status_t &s)
{
    std::vector<Ev> ev;
    const int n = aop_floppyrec_decode(reinterpret_cast<const uint8_t *>(data_.constData()), uint32_t(data_.size()),
                                       [](void *x, uint64_t t, uint16_t l, uint8_t k) { static_cast<std::vector<Ev> *>(x)->push_back({t, l, k}); }, &ev);
    view_->clear();
    pulses_ = 0;
    loaded_ = n > 0;
    if (!loaded_) { problem_ = tr("The recording is damaged."); return; }
    const uint64_t pre = uint64_t(s.window_us) * s.pre_pct / 100 * 1000 / s.unit_ns, from = std::max<uint64_t>(ev[0].t, s.t_trig > pre ? s.t_trig - pre : 0);
    const auto ns = [&](uint64_t t) { return qint64((t < from ? 0 : t - from) * s.unit_ns); };
    int steps = 0, idx = 0, wr = 0;
    uint64_t idx0 = 0, idxN = 0;
    quint16 last = ev[0].l;
    for (int i = 0; i < fl::LINES; i++) if (!(kData >> i & 1)) view_->addEdge(i, 0, last >> i & 1);
    view_->addEdge(fl::RDATA, 0, 0);
    view_->addEdge(fl::WDATA, 0, 0);
    for (const Ev &e : ev) {
        if (e.kind == AOP_FRK_RDATA || e.kind == AOP_FRK_WDATA) {
            if (e.t < from) continue;
            const int pin = e.kind == AOP_FRK_RDATA ? fl::RDATA : fl::WDATA;
            view_->addEdge(pin, ns(e.t), 1);
            view_->addEdge(pin, ns(e.t) + 300, 0);                          // only the start of a pulse is recorded
            pulses_++;
            wr += pin == fl::WDATA;
            continue;
        }
        const quint16 up = e.l & ~last;
        for (int i = 0; i < fl::LINES; i++) if (!(kData >> i & 1) && (e.l ^ last) >> i & 1) view_->addEdge(i, ns(e.t), e.l >> i & 1);
        if (e.t >= from) {
            steps += up >> fl::STEP & 1;
            if (up >> fl::INDEX & 1) { if (!idx++) idx0 = e.t; idxN = e.t; }
        }
        last = e.l;
    }
    uint32_t moving = 0;
    for (int i = 0; i < fl::LINES; i++) if (view_->transitions(i).size() > 1) moving |= 1u << i;
    order(moving);
    trigNs_ = ns(s.t_trig);
    view_->setLatest(ns(std::max<uint64_t>(s.t_end, ev.back().t)));
    view_->setMarker(trigNs_);
    view_->zoomToFit();
    QStringList r;
    int why = -1;
    for (int i = 0; i < fl::LINES; i++) if (s.why >> i & 1) why = i;
    r << (why < 0 ? tr("Started by hand") : tr("Started by <b>%1</b>").arg(floppyLineName(why, shugart_).section(':', 0, 0)));
    if (idx > 1) r << tr("one turn %1 ms, %2 turns a minute").arg((idxN - idx0) * double(s.unit_ns) / 1e6 / (idx - 1), 0, 'f', 2).arg(60e9 * (idx - 1) / ((idxN - idx0) * double(s.unit_ns)), 0, 'f', 1);
    if (steps) r << tr("%1 steps").arg(steps);
    if (pulses_ - wr) r << tr("%L1 read pulses").arg(pulses_ - wr);
    if (wr) r << tr("%L1 write pulses").arg(wr);
    if (s.lost) r << tr("<span style='color:#FFC94D'>%L1 pulses missed</span>").arg(s.lost);
    if (s.full) r << tr("<span style='color:#FFC94D'>the memory was full before the end</span>");
    result_ = r.join(" · ");
}

QString FloppyRec::text() const { return info_->text(); }

void FloppyRec::refresh()
{
    run_->setText(busy_ ? tr("Stop") : tr("Record"));
    run_->setEnabled(ready_);
    now_->setEnabled(busy_ && state_ == AOP_FRS_ARMED);
    for (QWidget *w : {static_cast<QWidget *>(line_), static_cast<QWidget *>(edge_), static_cast<QWidget *>(track_), static_cast<QWidget *>(window_), static_cast<QWidget *>(pre_), static_cast<QWidget *>(pulsesOn_), static_cast<QWidget *>(busOn_)}) w->setEnabled(!busy_);
    fit_->setEnabled(loaded_);
    save_->setEnabled(loaded_);
    open_->setEnabled(!busy_);
    QString s;
    if (!problem_.isEmpty()) s = "<span style='color:#FFC94D'>" + problem_ + "</span>";
    else if (busy_ && state_ == AOP_FRS_DONE) s = tr("Fetching the recording: %1 of %2 KB").arg(data_.size() / 1024).arg(s_.bytes / 1024);
    else if (busy_ && state_ == AOP_FRS_TRIGGERED) s = tr("Started, recording...");
    else if (busy_) s = tr("Waiting for: %1 %2").arg(line_->currentText(), edge_->currentText());
    else if (loaded_) s = result_;
    else if (!ready_) s = tr("Take the drive or start listening first. Up = the line is on (the wire is low).");
    else s = tr("Up = the line is on (the wire is low). Recording replaces a stand-in BIOS that was only loaded, not saved, in the card.");
    if (!bus_.isEmpty()) s += "<br>" + bus_;
    info_->setText(s);
}

void FloppyRec::save()
{
    const QString fn = QFileDialog::getSaveFileName(this, tr("Save the recording"), "floppy.vcd", "VCD (*.vcd)");
    QFile file(fn);
    if (fn.isEmpty()) return;
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) { problem_ = tr("Could not write %1").arg(fn); refresh(); return; }
    QTextStream ts(&file);
    ts << "$version BUSRANGER $end\n$timescale 1 ns $end\n$scope module floppy $end\n";
    struct E { qint64 t; int pin, lvl; };
    std::vector<E> all;
    for (int i = 0; i < fl::LINES; i++) {
        QString n = floppyLineName(i, shugart_).section(':', 0, 0).toUpper();
        ts << "$var wire 1 " << QChar(33 + i) << ' ' << n.replace(QRegularExpression("[^A-Z0-9]+"), "_") << " $end\n";
        for (const auto &x : view_->transitions(i)) all.push_back({x.first, i, x.second});
    }
    ts << "$upscope $end\n$enddefinitions $end\n";
    std::stable_sort(all.begin(), all.end(), [](const E &a, const E &b) { return a.t < b.t; });
    qint64 last = -1;
    for (const E &e : all) { if (e.t != last) ts << '#' << (last = e.t) << '\n'; ts << e.lvl << QChar(33 + e.pin) << '\n'; }
}
