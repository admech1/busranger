#include "ripplepanel.h"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include <cstring>
#include "railbox.h"
#include "stripchart.h"

namespace {
// ATX ripple / noise limits (mV p-p) per enum aop_rail: +12, +5, +3.3, -12, -5, 5VSB
const int kLimit[AOP_RAIL_COUNT] = {120, 50, 50, 120, 50, 50};
}

RipplePanel::RipplePanel(QWidget *parent) : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    auto *h = new QHBoxLayout;
    h->addWidget(new QLabel(tr("Rail")));
    rail_ = new QComboBox;
    for (int r = 0; r < AOP_RAIL_COUNT; r++) rail_->addItem(RailBox::railName(r), r);
    h->addWidget(rail_);
    side_ = new QComboBox;
    side_->addItem(tr("PC side"), 0);
    side_->addItem(tr("PSU side"), 1);
    side_->setToolTip(tr("Rev 15 has ripple inputs on both sides for +12, +5 and +3.3 V; -12 V and 5VSB: PSU side only."));
    h->addWidget(side_);
    h->addWidget(new QLabel(tr("Samples")));
    samples_ = new QSpinBox;
    samples_->setRange(200, 8192);
    samples_->setValue(4000);
    h->addWidget(samples_);
    h->addWidget(new QLabel(tr("Spacing")));
    period_ = new QDoubleSpinBox;
    period_->setDecimals(1);
    period_->setRange(0.6, 10000);
    period_->setValue(10);
    period_->setSuffix(tr(" µs"));
    h->addWidget(period_);
    auto *go = new QPushButton(tr("Measure ripple"));
    go->setObjectName("primary");
    connect(go, &QPushButton::clicked, this, &RipplePanel::run);
    h->addWidget(go);
    h->addStretch(1);
    load_ = new QPushButton(tr("PSU load test..."));
    load_->setToolTip(tr("Rev 15, PC off: puts about 1 A on +12, +5 and +3.3 V for about 22 ms each and measures the voltage drop."));
    connect(load_, &QPushButton::clicked, this, &RipplePanel::runLoadTest);
    h->addWidget(load_);
    v->addLayout(h);
    result_ = new QLabel(tr("Captures one rail on the sense board. 4000 x 10 µs = 40 ms shows mains ripple (4 half-cycles); "
                            "4000 x 1 µs shows PSU switching ripple. One capture lasts 60 ms at most. The board's input "
                            "clips at about 150 mV each way."));
    result_->setWordWrap(true);
    v->addWidget(result_);
    chart_ = new StripChart(tr("Ripple (AC part)"), "mV");
    chart_->setMinimumHeight(260);
    v->addWidget(chart_, 1);
}

void RipplePanel::run()
{
    if (!link_) { result_->setText(tr("Not connected.")); return; }
    aop_ripple_cmd_t c{};
    c.rail = uint8_t(rail_->currentData().toInt());
    c.side = uint8_t(side_->currentData().toInt());
    c.samples = uint16_t(samples_->value());
    c.period_ns = uint32_t(period_->value() * 1000.0 + 0.5);
    data_.clear();
    res_ = {};
    result_->setText(tr("Measuring %1 ...").arg(rail_->currentText()));   // before send: the reply can be immediate
    link_->send(AOP_NODE_SENSE, AOP_RIPPLE_CMD, &c, sizeof c);
}

void RipplePanel::runLoadTest()
{
    if (!link_) { result_->setText(tr("Not connected.")); return; }
    if (QMessageBox::question(this, tr("PSU load test"),
            tr("This turns the power supply ON with the PC held off and loads +12, +5 and +3.3 V with about 1 A for about "
               "22 ms each.\n\nThe PC must be off and the ARM switch on the board closed. Start?")) != QMessageBox::Yes) return;
    startLoadTest();
}

void RipplePanel::startLoadTest()
{
    aop_load_test_cmd_t c{};
    c.rail_mask = 7;
    c.flags = AOP_RC_ARMED;
    loadText_.clear();
    result_->setText(tr("Load test running ..."));
    link_->send(AOP_NODE_SENSE, AOP_LOAD_TEST_CMD, &c, sizeof c);
}

void RipplePanel::onLoadResult(const Frame &f)
{
    aop_load_test_result_t r;
    std::memcpy(&r, f.payload.constData(), sizeof r);
    static const char *why[] = {"", QT_TR_NOOP("not armed"), QT_TR_NOOP("the ARM switch on the board is open (or E-OFF is open)"),
                                QT_TR_NOOP("the PC is on or asks for power"), QT_TR_NOOP("an I/O expander is missing"),
                                QT_TR_NOOP("the power supply did not come up"), QT_TR_NOOP("stopped"),
                                QT_TR_NOOP("a load test is already running"), QT_TR_NOOP("no rail to test")};
    if (r.status || r.rail >= 3) {
        result_->setText(loadText_ + tr("<b style='color:#FF5C5C'>Load test not done:</b> %1").arg(r.status < 9 ? tr(why[r.status]) : tr("unknown reason")));
        return;
    }
    if (f.payload.size() < int(sizeof r + r.samples * 2)) return;
    if (loadText_.isEmpty()) chart_->resetTraces();
    // The board cannot measure this current: it is calculated from the resistor value.
    loadText_ += tr("<b>%1</b>: %2 V, %3 V with about %4 A load: drop %5 mV, source resistance about %6 mΩ<br>")
                     .arg(RailBox::railName(r.rail)).arg(r.base_mv / 1000.0, 0, 'f', 3).arg(r.min_mv / 1000.0, 0, 'f', 3)
                     .arg(r.load_ma / 1000.0, 0, 'f', 2).arg(r.base_mv - r.min_mv).arg(r.source_mohm);
    result_->setText(loadText_);
    const auto *d = reinterpret_cast<const char *>(f.payload.constData() + sizeof r);
    const int t = chart_->addTrace(RailBox::railName(r.rail), RailBox::railColor(r.rail));
    chart_->setWindow(r.samples / 1000.0);
    for (int i = 0; i < r.samples; i++) {
        int16_t v;
        std::memcpy(&v, d + i * 2, 2);
        chart_->addPoint(t, i / 1000.0, v - r.base_mv);   // change from the unloaded voltage
    }
}

void RipplePanel::onFrame(const Frame &f)
{
    if (f.hdr.src != AOP_NODE_SENSE) return;
    if (f.hdr.type == AOP_LOAD_TEST_RESULT && f.payload.size() >= int(sizeof(aop_load_test_result_t))) { onLoadResult(f); return; }
    if (f.hdr.type == AOP_RIPPLE_DATA && f.payload.size() >= int(sizeof(aop_ripple_data_t))) {
        aop_ripple_data_t h;
        std::memcpy(&h, f.payload.constData(), sizeof h);
        if (f.payload.size() < int(sizeof h + h.count * 2)) return;
        if (data_.size() < h.offset + h.count) data_.resize(h.offset + h.count);
        std::memcpy(data_.data() + h.offset, f.payload.constData() + sizeof h, h.count * 2u);
    } else if (f.hdr.type == AOP_RIPPLE_RESULT && f.payload.size() >= int(sizeof(aop_ripple_result_t))) {
        std::memcpy(&res_, f.payload.constData(), sizeof res_);
        if (res_.status) { result_->setText(tr("Ripple capture not possible: rail not supported, load test running or a part is missing.")); return; }
        const int r = res_.rail < AOP_RAIL_COUNT ? res_.rail : 0;
        const bool pass = res_.pp_mv <= kLimit[r];
        const double fs = res_.period_ns ? 1e9 / res_.period_ns : 0;
        result_->setText(tr("<b>%1</b>: %2 mV p-p (ATX limit %3 mV) <b style='color:%4'>%5</b> | AC RMS %6 mV | mean %7 V | "
                            "main frequency %8 Hz | %9 samples at %10 kS/s<br><i>Ripple above about %11 Hz reads low.</i>")
                             .arg(RailBox::railName(r)).arg(res_.pp_mv).arg(kLimit[r])
                             .arg(pass ? "#3DBE5C" : "#FF5C5C", pass ? tr("PASS") : tr("OVER"))
                             .arg(res_.rms_ac_mv).arg(res_.mean_mv / 1000.0, 0, 'f', 3).arg(res_.freq_hz)
                             .arg(res_.samples).arg(fs / 1000.0, 0, 'f', 1).arg(res_.corner_hz));
        // data blocks follow the result in the firmware; draw again as they arrive
        draw();
    }
    if (f.hdr.type == AOP_RIPPLE_DATA && res_.samples && data_.size() >= res_.samples) draw();
}

QString RipplePanel::resultText() const { return result_->text(); }

void RipplePanel::draw()
{
    if (!res_.samples || !res_.period_ns) return;
    chart_->resetTraces();
    const int r = res_.rail < AOP_RAIL_COUNT ? res_.rail : 0;
    const int t = chart_->addTrace(RailBox::railName(r), RailBox::railColor(r));
    const double dt = res_.period_ns / 1e9;
    chart_->setWindow(res_.samples * dt);
    for (int i = 0; i < data_.size() && i < res_.samples; i++) chart_->addPoint(t, i * dt, data_[i]);
}
