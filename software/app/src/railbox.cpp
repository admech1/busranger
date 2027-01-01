#include "railbox.h"
#include <QStringList>
#include <QDateTime>
#include <QGridLayout>
#include <QLabel>
#include <cmath>

namespace {
const char *kName[AOP_RAIL_COUNT] = {"+12 V", "+5 V", "+3.3 V", "-12 V", "-5 V", "5VSB"};
const double kNom[AOP_RAIL_COUNT] = {12.0, 5.0, 3.3, -12.0, -5.0, 5.0};
const char *kLampName[RailBox::LAMP_COUNT] = {"OV", "UV", "OC", "FUSE", "NO PSU"};
// R43: AT wire colours - +12 V yellow, +5 V red, +3.3 V orange, -12 V blue, -5 V white, 5VSB purple
const QColor kColor[AOP_RAIL_COUNT] = {QColor(0xFF, 0xD6, 0x0A), QColor(0xFF, 0x4D, 0x4D), QColor(0xFF, 0x8C, 0x1A),
                                       QColor(0x3D, 0x8B, 0xFF), QColor(0xF0, 0xF0, 0xF0), QColor(0xB3, 0x6B, 0xFF)};
const char *kCellGreen = "background:#1E5631;color:#E8FFE8;";
const char *kCellAmber = "background:#7A5A00;color:#FFF4D0;";
const char *kCellRed   = "background:#8B1A1A;color:#FFE8E8;";
const char *kCellOff   = "background:#2A2D33;color:#7D838C;";
}

RailBox::Limits RailBox::defaults()
{
    // ATX tolerances: +/-5 %, -12/-5 V +/-10 %; green band +/-3 %; OC limits to check against the sense firmware.
    return Limits{{3, 3, 3, 3, 3, 3}, {5, 5, 5, 10, 10, 5}, {15.0, 15.0, 15.0, 1.0, 0.5, 2.5}, 80.0};
}

const char *RailBox::railName(int r) { return kName[r]; }
QColor RailBox::railColor(int r) { return kColor[r]; }

RailBox::RailBox(QWidget *parent) : QWidget(parent)
{
    auto *g = new QGridLayout(this);
    g->setHorizontalSpacing(6);
    g->setVerticalSpacing(4);
    const char *heads[] = {QT_TR_NOOP("Rail"), QT_TR_NOOP("PSU side"), QT_TR_NOOP("PC side"), QT_TR_NOOP("Current"), QT_TR_NOOP("Alarms")};
    for (int c = 0; c < 5; c++) {
        auto *h = head_[c] = new QLabel(tr(heads[c]));
        h->setStyleSheet("color:#8A9099;font-weight:bold;");
        g->addWidget(h, 0, c == 4 ? 4 : c, 1, c == 4 ? LAMP_COUNT : 1, Qt::AlignCenter);
    }
    QFont num("Consolas");
    num.setStyleHint(QFont::Monospace);
    num.setPointSize(15);
    num.setBold(true);
    for (int r = 0; r < AOP_RAIL_COUNT; r++) {
        Row &row = rows_[r];
        row.name = new QLabel(kName[r]);
        row.name->setStyleSheet(QString("color:%1;font-weight:bold;font-size:15px;").arg(kColor[r].name()));
        g->addWidget(row.name, r + 1, 0);
        for (QLabel **l : {&row.psu, &row.pc, &row.amps}) {
            *l = new QLabel("--");
            (*l)->setFont(num);
            (*l)->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            (*l)->setMinimumWidth(110);
            (*l)->setStyleSheet(QString(kCellOff) + "border-radius:4px;padding:2px 8px;");
        }
        g->addWidget(row.psu, r + 1, 1);
        g->addWidget(row.pc, r + 1, 2);
        g->addWidget(row.amps, r + 1, 3);
        for (int l = 0; l < LAMP_COUNT; l++) {
            row.lamp[l] = new QLabel(kLampName[l]);
            row.lamp[l]->setAlignment(Qt::AlignCenter);
            row.lamp[l]->setMinimumWidth(l == NOPSU ? 58 : 42);
            g->addWidget(row.lamp[l], r + 1, 4 + l);
            setLamp(r, l, false);
        }
    }
    connect(&timer_, &QTimer::timeout, this, &RailBox::refresh);
    setRate(2);
    blink_.setInterval(400);
    connect(&blink_, &QTimer::timeout, this, [this] {
        blinkOn_ = !blinkOn_;
        for (int r = 0; r < AOP_RAIL_COUNT; r++)
            for (int l = 0; l < LAMP_COUNT; l++) setLamp(r, l, rows_[r].active & (1 << l));
    });
    blink_.start();
}

void RailBox::setRate(int hz) { timer_.start(1000 / std::max(1, hz)); }

bool RailBox::railOn(int r) const
{
    switch (r) {
    case AOP_RAIL_P12: return flags_ & AOP_PSF_FET_P12;
    case AOP_RAIL_P5:  return flags_ & AOP_PSF_FET_P5;
    case AOP_RAIL_P33: return flags_ & AOP_PSF_FET_P33;
    case AOP_RAIL_N12:
    case AOP_RAIL_N5:  return flags_ & AOP_PSF_FET_N12;
    default:           return true;   // 5VSB always on
    }
}

void RailBox::setPower(int state, uint16_t flags)
{
    state_ = state;
    flags_ = flags;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (int r = 0; r < AOP_RAIL_COUNT; r++) {
        if (railOn(r) && rows_[r].onSinceMs < 0) rows_[r].onSinceMs = now;
        if (!railOn(r)) rows_[r].onSinceMs = -1;
    }
}

void RailBox::addSample(const aop_rail_samples_t &s)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (int r = 0; r < AOP_RAIL_COUNT; r++) {
        Row &row = rows_[r];
        const double pc = s.mv[r] / 1000.0, psu = s.mv_psu[r] / 1000.0, a = std::abs(s.ma[r] / 1000.0);
        row.sumPc += pc; row.sumPsu += psu; row.sumA += a; row.n++;
        const double nom = std::abs(kNom[r]);
        const bool settled = railOn(r) && row.onSinceMs >= 0 && now - row.onSinceMs > 150;
        uint8_t act = 0;
        if (std::abs(pc) > nom * (1 + (lim_.amberPct[r] / 100.0))) act |= 1 << OV;
        if (settled && std::abs(pc) < nom * (1 - (lim_.amberPct[r] / 100.0)) && std::abs(psu) > nom * 0.5) act |= 1 << UV;
        if (a >= lim_.ocA[r]) act |= 1 << OC;
        if (settled && std::abs(psu) > nom * 0.5 && std::abs(pc) < nom * 0.2) act |= 1 << FUSE;
        if ((r == AOP_RAIL_5VSB || settled) && std::abs(psu) < nom * 0.2) act |= 1 << NOPSU;
        const uint8_t fresh = act & ~row.latched;
        if (fresh) {
            for (int l = 0; l < LAMP_COUNT; l++)
                if (fresh & (1 << l))
                    emit alarm(QString("%1 %2 (PSU %3 V, PC %4 V, %5 A)").arg(kName[r], kLampName[l])
                                   .arg(psu, 0, 'f', 2).arg(pc, 0, 'f', 2).arg(a, 0, 'f', 2));
        }
        row.latched |= act;
        row.active = act;
    }
}

void RailBox::setIsaSource(bool on)
{
    if (on == isa_) return;
    isa_ = on;
    head_[2]->setText(on ? tr("ISA slot") : tr("PC side"));
    head_[2]->setToolTip(on ? tr("Measured by the ISA card's ADC on the slot pins (no sense board)") : QString());
    const QString off = QString(kCellOff) + "border-radius:4px;padding:2px 8px;";
    for (int r = 0; r < AOP_RAIL_COUNT; r++) {
        Row &row = rows_[r];
        row.sumPsu = row.sumPc = row.sumA = 0;
        row.n = 0;
        row.onSinceMs = -1;
        const bool meas = r != AOP_RAIL_P33 && r != AOP_RAIL_5VSB;
        row.psu->setText(on ? "-" : "--");
        row.amps->setText(on ? "-" : "--");
        row.pc->setText(on && !meas ? "n/a" : "--");
        for (QLabel *l : {row.psu, row.pc, row.amps}) l->setStyleSheet(off);
        row.pc->setToolTip(on && !meas ? tr("Not on the 8-bit ISA slot - needs the sense board") : QString());
        for (int l = 0; l < LAMP_COUNT; l++) row.lamp[l]->setVisible(!on || l == OV || l == UV);
    }
    openMask_ = 0;
}

void RailBox::addSlotSample(const aop_slot_rails_t &s)
{
    setIsaSource(true);
    slotOn_ = s.flags & AOP_SRF_SLOT_ON;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const int src[AOP_RAIL_COUNT] = {AOP_SR_P12, AOP_SR_P5, -1, AOP_SR_N12, AOP_SR_N5, -1};
    openMask_ = 0;
    if (s.flags & AOP_SRF_N12_OPEN) openMask_ |= 1 << AOP_RAIL_N12;
    if ((s.flags & AOP_SRF_N5_OPEN) || s.mv[AOP_SR_N5] > -1500) openMask_ |= 1 << AOP_RAIL_N5;   // ~0 V on ATX too
    for (int r = 0; r < AOP_RAIL_COUNT; r++) {
        if (src[r] < 0) continue;
        Row &row = rows_[r];
        if (slotOn_ && row.onSinceMs < 0) row.onSinceMs = now;
        if (!slotOn_) row.onSinceMs = -1;
        const double pc = s.mv[src[r]] / 1000.0;
        row.sumPc += pc;
        row.n++;
        // -5 V reading ~0 V = not supplied (ATX12V 1.3+ has no -5 V; the pin then sits at 0 V, not floating). TO CHECK:
        // a dead -5 V on an AT supply is then not flagged either.
        // Not supplied = no alarm, and nothing latched: a UV caught while the floating pin passed 0.5-1 V at power-on
        // kept blinking on -5 V (2026-12-05). -5 V above -1.5 V counts as not supplied (TO CHECK for AT supplies).
        if (openMask_ & (1 << r)) {
            row.active = 0;
            row.latched = 0;
            for (int l = 0; l < LAMP_COUNT; l++) setLamp(r, l, false);
            continue;
        }
        const double nom = std::abs(kNom[r]);
        const bool settled = slotOn_ && row.onSinceMs >= 0 && now - row.onSinceMs > 500;
        uint8_t act = 0;
        if (std::abs(pc) > nom * (1 + (lim_.amberPct[r] / 100.0))) act |= 1 << OV;
        if (settled && std::abs(pc) < nom * (1 - (lim_.amberPct[r] / 100.0))) act |= 1 << UV;
        const uint8_t fresh = act & ~row.latched;
        for (int l = 0; l < LAMP_COUNT; l++)
            if (fresh & (1 << l)) emit alarm(QString("%1 %2 (ISA slot %3 V)").arg(kName[r], kLampName[l]).arg(pc, 0, 'f', 2));
        row.latched |= act;
        row.active = act;
    }
}

void RailBox::latchTrip(int rail, Lamp lamp)
{
    for (int r = 0; r < AOP_RAIL_COUNT; r++)
        if (rail < 0 || rail == r) { rows_[r].latched |= 1 << lamp; setLamp(r, lamp, false); }
}

void RailBox::acknowledge()
{
    for (int r = 0; r < AOP_RAIL_COUNT; r++) {
        rows_[r].latched = rows_[r].active;
        for (int l = 0; l < LAMP_COUNT; l++) setLamp(r, l, rows_[r].active & (1 << l));
    }
}

bool RailBox::hasUnacked() const
{
    for (const auto &row : rows_)
        if (row.latched & ~row.active) return true;
    return false;
}

void RailBox::setLamp(int r, int l, bool active)
{
    const Row &row = rows_[r];
    const bool latchedOnly = !active && (row.latched & (1 << l));
    QString css = "border-radius:3px;padding:2px 3px;font-weight:bold;font-size:11px;";
    const bool uv = l == UV;   // R52: undervoltage is blue
    if (active)
        css += l == NOPSU ? "background:#B07800;color:white;" : uv ? "background:#1A4EB0;color:white;" : "background:#D32F2F;color:white;";
    else if (latchedOnly)   // decision 55: every unacknowledged alarm flashes red, UV included (steady UV stays blue)
        css += blinkOn_ ? "background:#D32F2F;color:white;" : "background:#4A1C1C;color:#FF8A80;";
    else
        css += "background:#23262B;color:#4A4F57;";
    row.lamp[l]->setStyleSheet(css);
}

QString RailBox::summary() const
{
    QStringList out;
    out << QStringList{tr("Rail"), tr("PSU side"), tr("PC side"), tr("Current")}.join('\t');
    for (int r = 0; r < AOP_RAIL_COUNT; r++) {
        const Row &row = rows_[r];
        out << QStringList{row.name ? row.name->text() : QString(railName(r)), row.psu ? row.psu->text() : QString(),
                           row.pc ? row.pc->text() : QString(), row.amps ? row.amps->text() : QString()}.join('\t');
    }
    if (isa_) out << tr("No sense board: rails from the ISA card");
    return out.join('\n') + '\n';
}

void RailBox::refresh()
{
    for (int r = 0; r < AOP_RAIL_COUNT; r++) {
        Row &row = rows_[r];
        if (!row.n) continue;
        const double psu = row.sumPsu / row.n, pc = row.sumPc / row.n, a = row.sumA / row.n;
        row.sumPsu = row.sumPc = row.sumA = 0;
        row.n = 0;
        const double nom = std::abs(kNom[r]);
        if (isa_ && (openMask_ & (1 << r))) {
            row.pc->setText(tr("open"));
            row.pc->setToolTip(tr("Slot pin reads %1 V: rail not supplied (ATX12V 1.3+ supplies have no -5 V)").arg(pc, 0, 'f', 2));
            row.pc->setStyleSheet(QString(kCellOff) + "border-radius:4px;padding:2px 8px;");
            continue;
        }
        auto band = [&](double v, bool on) -> QString {
            if (!on && std::abs(v) < nom * 0.2) return kCellOff;
            const double mag = std::abs(v);   // negative rails by magnitude: rising towards 0 V = under
            if (mag < nom) {                  // R52: fade green (at nominal) -> blue (at the UV limit and below)
                const double t = qBound(0.0, (nom - mag) / (nom * lim_.amberPct[r] / 100.0), 1.0);
                const QColor g(0x1E, 0x56, 0x31), b(0x1A, 0x4E, 0xB0);
                const QColor c(int(g.red() + (b.red() - g.red()) * t), int(g.green() + (b.green() - g.green()) * t),
                               int(g.blue() + (b.blue() - g.blue()) * t));
                return QString("background:%1;color:#F0F6FF;").arg(c.name());
            }
            const double err = (mag - nom) / nom;   // over: green / amber / red bands as before
            return err <= lim_.greenPct[r] / 100.0 ? kCellGreen : err <= (lim_.amberPct[r] / 100.0) ? kCellAmber : kCellRed;
        };
        const QString pad = "border-radius:4px;padding:2px 8px;";
        if (isa_) {
            row.pc->setToolTip(QString());
            row.pc->setText(QString::number(pc, 'f', 3));
            row.pc->setStyleSheet(band(pc, slotOn_) + pad);
            continue;
        }
        row.psu->setText(QString::number(psu, 'f', 3));
        row.psu->setStyleSheet(band(psu, true) + pad);
        row.pc->setText(QString::number(pc, 'f', 3));
        row.pc->setStyleSheet(band(pc, railOn(r)) + pad);
        row.amps->setText(QString::number(a, 'f', 2));
        const char *ac = a >= lim_.ocA[r] ? kCellRed : a >= lim_.ocAmberPct / 100.0 * lim_.ocA[r] ? kCellAmber : (a < 0.01 ? kCellOff : kCellGreen);
        row.amps->setStyleSheet(ac + pad);
    }
}
