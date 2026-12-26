#include "seqedit.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {
const char *kRails4[4] = {"+12", "+5", "+3.3", "-12/-5"};
aop_seq_step_t st(uint8_t op, uint8_t mask = 0, uint16_t ms = 0, uint16_t limit = 0) { return {op, mask, ms, limit, 0}; }
}

QString RailSequence::opName(int op)
{
    switch (op) {
    case AOP_SEQ_RAILS_ON: return QObject::tr("Rails ON (wait for regulation)");
    case AOP_SEQ_RAILS_OFF: return QObject::tr("Rails OFF");
    case AOP_SEQ_WAIT: return QObject::tr("Wait");
    case AOP_SEQ_RELEASE_PG: return QObject::tr("Release PG");
    case AOP_SEQ_HOLD_PG: return QObject::tr("Hold PG low");
    case AOP_SEQ_WAIT_ISA: return QObject::tr("Wait for ISA_READY");
    default: return "?";
    }
}

QString RailSequence::maskText(uint8_t m)
{
    QStringList r;
    for (int i = 0; i < 4; i++) if (m & (1 << i)) r << kRails4[i];
    return r.isEmpty() ? "-" : r.join(" ");
}

bool RailSequence::nonStandard() const
{
    uint8_t m = 0;
    for (const auto &s : steps) {
        if (s.op == AOP_SEQ_RAILS_ON) m |= s.rail_mask;
        if (s.op == AOP_SEQ_RAILS_OFF) m &= uint8_t(~s.rail_mask);
        if (m && !(m & (1 << AOP_RAIL_P5))) return true;
    }
    return false;
}

QString RailSequence::describe() const
{
    QStringList l;
    for (int i = 0; i < steps.size(); i++) {
        const auto &s = steps[i];
        QString t = QString("%1. %2").arg(i + 1).arg(opName(s.op));
        if (s.op == AOP_SEQ_RAILS_ON || s.op == AOP_SEQ_RAILS_OFF) t += " " + maskText(s.rail_mask);
        if (s.op == AOP_SEQ_RAILS_ON) t += QObject::tr(" - within %1 ms%2").arg(s.ms).arg(s.limit ? QObject::tr(", max %1 mA").arg(s.limit) : QString());
        if (s.op == AOP_SEQ_WAIT) t += QString(" %1 ms").arg(s.ms);
        if (s.op == AOP_SEQ_WAIT_ISA) t += QObject::tr(" up to %1 ms (%2 on timeout)").arg(s.ms).arg(s.limit ? QObject::tr("abort") : QObject::tr("continue"));
        l << t;
    }
    return l.join('\n');
}

QVector<RailSequence> RailSequence::load()
{
    QVector<RailSequence> out;
    const QJsonArray a = QJsonDocument::fromJson(QSettings().value("sequences/json").toByteArray()).array();
    for (const auto &v : a) {
        const QJsonObject o = v.toObject();
        RailSequence s;
        s.name = o["name"].toString();
        for (const auto &x : o["steps"].toArray()) {
            const QJsonObject p = x.toObject();
            s.steps << st(uint8_t(p["op"].toInt()), uint8_t(p["mask"].toInt()), uint16_t(p["ms"].toInt()), uint16_t(p["limit"].toInt()));
        }
        if (!s.name.isEmpty() && !s.steps.isEmpty()) out << s;
    }
    if (out.isEmpty()) {   // built-in presets (Claude's suggestions - TO CHECK with the user)
        out << RailSequence{QObject::tr("ATX standard"),
                            {st(AOP_SEQ_RAILS_ON, 0x0F, 500), st(AOP_SEQ_WAIT_ISA, 0, 3000, 0), st(AOP_SEQ_WAIT, 0, 100), st(AOP_SEQ_RELEASE_PG)}};
        out << RailSequence{QObject::tr("Slow safe (one rail at a time)"),
                            {st(AOP_SEQ_RAILS_ON, 0x02, 1000, 8000), st(AOP_SEQ_WAIT, 0, 500), st(AOP_SEQ_RAILS_ON, 0x04, 1000, 8000),
                             st(AOP_SEQ_WAIT, 0, 500), st(AOP_SEQ_RAILS_ON, 0x01, 1000, 4000), st(AOP_SEQ_WAIT, 0, 500),
                             st(AOP_SEQ_RAILS_ON, 0x08, 1000), st(AOP_SEQ_WAIT_ISA, 0, 3000, 0), st(AOP_SEQ_WAIT, 0, 200), st(AOP_SEQ_RELEASE_PG)}};
        out << RailSequence{QObject::tr("+5 V only (logic test, PG held)"), {st(AOP_SEQ_RAILS_ON, 0x02, 1000, 5000)}};
    }
    return out;
}

void RailSequence::save(const QVector<RailSequence> &list)
{
    QJsonArray a;
    for (const auto &s : list) {
        QJsonArray steps;
        for (const auto &x : s.steps) steps.append(QJsonObject{{"op", x.op}, {"mask", x.rail_mask}, {"ms", x.ms}, {"limit", x.limit}});
        a.append(QJsonObject{{"name", s.name}, {"steps", steps}});
    }
    QSettings().setValue("sequences/json", QJsonDocument(a).toJson(QJsonDocument::Compact));
}

SequenceEditor::SequenceEditor(const RailSequence &seq, QWidget *parent) : QDialog(parent)
{
    setWindowTitle(tr("Rail sequence"));
    resize(760, 460);
    auto *v = new QVBoxLayout(this);
    auto *h = new QHBoxLayout;
    h->addWidget(new QLabel(tr("Name")));
    name_ = new QLineEdit(seq.name);
    h->addWidget(name_, 1);
    v->addLayout(h);
    t_ = new QTableWidget(0, 7);
    t_->setHorizontalHeaderLabels({tr("Step"), "+12", "+5", "+3.3", "-12/-5", tr("ms (ramp / wait / timeout)"), tr("limit (mA / abort)")});
    t_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    v->addWidget(t_, 1);
    for (const auto &s : seq.steps) addRow(s);
    auto *b = new QHBoxLayout;
    auto *add = new QPushButton(tr("Add step"));
    auto *del = new QPushButton(tr("Remove step"));
    auto *up = new QPushButton(tr("Up"));
    auto *dn = new QPushButton(tr("Down"));
    connect(add, &QPushButton::clicked, this, [this] { addRow(st(AOP_SEQ_WAIT, 0, 500)); });
    connect(del, &QPushButton::clicked, this, [this] { if (t_->currentRow() >= 0) t_->removeRow(t_->currentRow()); });
    auto move = [this](int d) {
        const RailSequence r = result();
        const int i = t_->currentRow(), j = i + d;
        if (i < 0 || j < 0 || j >= r.steps.size()) return;
        auto steps = r.steps;
        std::swap(steps[i], steps[j]);
        t_->setRowCount(0);
        for (const auto &s : steps) addRow(s);
        t_->selectRow(j);
    };
    connect(up, &QPushButton::clicked, this, [move] { move(-1); });
    connect(dn, &QPushButton::clicked, this, [move] { move(1); });
    for (auto *x : {add, del, up, dn}) b->addWidget(x);
    b->addStretch(1);
    v->addLayout(b);
    auto *note = new QLabel(tr("Max %1 steps. The sense firmware checks every step: rails on without +5 V need ARM (or "
                               "expert override); a rail that is not in regulation (+/-10 %) within its ms, or whose current "
                               "exceeds the limit during the ramp, aborts everything. Hardware trips stay active.")
                                .arg(AOP_SEQ_MAX_STEPS));
    note->setWordWrap(true);
    v->addWidget(note);
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
    v->addWidget(bb);
}

void SequenceEditor::addRow(const aop_seq_step_t &s)
{
    const int r = t_->rowCount();
    if (r >= AOP_SEQ_MAX_STEPS) return;
    t_->insertRow(r);
    auto *op = new QComboBox;
    for (int o = AOP_SEQ_RAILS_ON; o <= AOP_SEQ_WAIT_ISA; o++) op->addItem(RailSequence::opName(o), o);
    op->setCurrentIndex(op->findData(int(s.op)));
    t_->setCellWidget(r, 0, op);
    for (int i = 0; i < 4; i++) {
        auto *c = new QCheckBox;
        c->setChecked(s.rail_mask & (1 << i));
        t_->setCellWidget(r, 1 + i, c);
    }
    auto *ms = new QSpinBox;
    ms->setRange(0, 60000);
    ms->setValue(s.ms);
    t_->setCellWidget(r, 5, ms);
    auto *lim = new QSpinBox;
    lim->setRange(0, 15000);
    lim->setValue(s.limit);
    t_->setCellWidget(r, 6, lim);
}

RailSequence SequenceEditor::result() const
{
    RailSequence s;
    s.name = name_->text().trimmed();
    for (int r = 0; r < t_->rowCount(); r++) {
        aop_seq_step_t x{};
        x.op = uint8_t(static_cast<QComboBox *>(t_->cellWidget(r, 0))->currentData().toInt());
        for (int i = 0; i < 4; i++) if (static_cast<QCheckBox *>(t_->cellWidget(r, 1 + i))->isChecked()) x.rail_mask |= uint8_t(1 << i);
        x.ms = uint16_t(static_cast<QSpinBox *>(t_->cellWidget(r, 5))->value());
        x.limit = uint16_t(static_cast<QSpinBox *>(t_->cellWidget(r, 6))->value());
        s.steps << x;
    }
    return s;
}
