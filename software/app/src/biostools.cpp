#include "biostools.h"
#include "adaptors.h"
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDragEnterEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLineEdit>
#include <QLabel>
#include <QMessageBox>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTableWidget>
#include <QToolButton>
#include <QMenu>
#include <QVBoxLayout>
#include <cstring>

namespace {
const int kChunk = 1008;
const qint64 kMaxFile = 16 * 1024 * 1024;
QString biosFilter() { return QObject::tr("BIOS files (*.bin *.rom *.bios *.awd *.ami);;All files (*)"); }
QTableWidgetItem *cell(const QString &t, bool good = true)
{
    auto *i = new QTableWidgetItem(t);
    if (!good) i->setForeground(QColor(0xFF, 0xB0, 0x40));
    return i;
}
QTableWidget *table(const QStringList &heads)
{
    auto *t = new QTableWidget(0, int(heads.size()));
    t->setHorizontalHeaderLabels(heads);
    t->verticalHeader()->setVisible(false);
    t->verticalHeader()->setDefaultSectionSize(24);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    return t;
}
QStringList dropped(const QMimeData *m)
{
    QStringList l;
    for (const QUrl &u : m->urls()) if (u.isLocalFile() && QFileInfo(u.toLocalFile()).isFile()) l << u.toLocalFile();
    return l;
}
QByteArray readFile(const QString &fn, QString *err)
{
    QFile f(fn);
    if (!f.open(QIODevice::ReadOnly)) { *err = f.errorString(); return {}; }
    if (f.size() > kMaxFile) { *err = QObject::tr("This file is too large for a BIOS."); return {}; }
    const QByteArray d = f.readAll();
    if (d.isEmpty()) *err = QObject::tr("This file is empty.");
    return d;
}
}

// ================================================================ BIOS tools
BiosTools::BiosTools(QWidget *parent) : QWidget(parent)
{
    setAcceptDrops(true);
    auto *v = new QVBoxLayout(this);
    auto *hint = new QLabel(tr("Open one BIOS to see its details and checksums, or two to compare them. You can drop files here."));
    hint->setObjectName("muted");
    hint->setWordWrap(true);
    v->addWidget(hint);
    auto *g = new QGridLayout;
    g->setColumnStretch(1, 1);
    for (int s = 0; s < 2; s++) {
        g->addWidget(new QLabel(s ? tr("<b>B</b>") : tr("<b>A</b>")), s, 0);
        name_[s] = new QLabel;
        name_[s]->setMinimumWidth(60);
        g->addWidget(name_[s], s, 1);
        auto *open = new QPushButton(tr("Open file..."));
        connect(open, &QPushButton::clicked, this, [this, s] {
            QSettings st;
            const QString fn = QFileDialog::getOpenFileName(this, tr("BIOS file"), st.value("bios/dir").toString(), biosFilter());
            if (fn.isEmpty()) return;
            st.setValue("bios/dir", QFileInfo(fn).path());
            load(s, fn);
        });
        g->addWidget(open, s, 2);
        chip_[s] = new QPushButton(tr("Read from the PC"));
        auto *m = new QMenu(chip_[s]);
        m->addAction(tr("What the card saw on the bus while the PC started"), this, [this, s] {
            QString what;
            const QByteArray d = fromBus ? fromBus(&what) : QByteArray();
            if (d.isEmpty()) say(what.isEmpty() ? tr("Nothing has been seen on the bus yet.") : what, true);
            else { set(s, what, d); say(tr("Taken from the bus: %1").arg(what)); }
        });
        m->addSection(tr("The BIOS chip itself, through the ROM cable (PC off)"));
        for (int kb : {8, 16, 32, 64, 128, 256}) m->addAction(tr("%1 KB chip").arg(kb), this, [this, s, kb] { AdaptorBox::first(this, AdaptorBox::forChip(kb * 1024), [this, s, kb] { readChip(s, kb); }); });
        m->addAction(tr("Which adaptor fits my chip?"), this, [this] { AdaptorBox::show(this, AdaptorBox::Dip28); });
        chip_[s]->setMenu(m);
        g->addWidget(chip_[s], s, 3);
        save_[s] = new QPushButton(tr("Save as..."));
        connect(save_[s], &QPushButton::clicked, this, [this, s] { save(s); });
        g->addWidget(save_[s], s, 4);
        clear_[s] = new QPushButton(tr("Clear"));
        connect(clear_[s], &QPushButton::clicked, this, [this, s] { set(s, {}, {}); });
        g->addWidget(clear_[s], s, 5);
    }
    v->addLayout(g);
    msg_ = new QLabel;
    msg_->setWordWrap(true);
    msg_->hide();
    v->addWidget(msg_);
    bar_ = new QProgressBar;
    bar_->hide();
    v->addWidget(bar_);
    result_ = new QLabel;
    result_->setObjectName("result");
    result_->setWordWrap(true);
    v->addWidget(result_);
    facts_ = table({QString(), "A", "B"});
    facts_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    for (int c : {1, 2}) facts_->horizontalHeader()->setSectionResizeMode(c, QHeaderView::Stretch);
    facts_->setMinimumHeight(180);
    v->addWidget(facts_, 3);
    ranges_ = table({tr("Differences from"), tr("to"), tr("Bytes")});
    ranges_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    ranges_->setMinimumHeight(90);
    connect(ranges_, &QTableWidget::currentCellChanged, this, [this](int r) { showRange(r); });
    v->addWidget(ranges_, 1);
    hex_ = new QPlainTextEdit;
    hex_->setReadOnly(true);
    hex_->setLineWrapMode(QPlainTextEdit::NoWrap);
    QFont f("Consolas", 9);
    f.setStyleHint(QFont::Monospace);
    hex_->setFont(f);
    hex_->setMinimumHeight(110);
    v->addWidget(hex_, 2);
    wait_.setSingleShot(true);
    connect(&wait_, &QTimer::timeout, this, [this] {
        if (phase_ == 2 && ++tries_ < 4) { ask(); return; }
        chipEnd(phase_ == 1 ? tr("The card's BIOS module does not answer.") : tr("The card stopped answering."));
    });
    refresh();
}

void BiosTools::setLink(Link *l) { if (!l && phase_) chipEnd(tr("The connection to the card has ended.")); link_ = l; }
void BiosTools::say(const QString &t, bool bad)
{
    msg_->setText(t);
    msg_->setVisible(!t.isEmpty());
    msg_->setStyleSheet(bad ? "color:#FFB040;" : "color:#4CC36A;");
}
void BiosTools::dragEnterEvent(QDragEnterEvent *e) { if (!dropped(e->mimeData()).isEmpty()) e->acceptProposedAction(); }
void BiosTools::dropEvent(QDropEvent *e)
{
    const QStringList l = dropped(e->mimeData());
    if (l.size() >= 2) { if (load(0, l[0])) load(1, l[1]); }
    else if (l.size() == 1) load(f_[0].empty() ? 0 : 1, l[0]);
    e->acceptProposedAction();
}

bool BiosTools::load(int side, const QString &fn)
{
    QString err;
    const QByteArray d = readFile(fn, &err);
    if (d.isEmpty()) { say(tr("%1: %2").arg(QFileInfo(fn).fileName(), err), true); return false; }
    say({});
    set(side, QFileInfo(fn).fileName(), d);
    return true;
}

void BiosTools::set(int side, const QString &name, const QByteArray &data) { f_[side].name = name; f_[side].data = data; refresh(); }

void BiosTools::save(int side)
{
    QSettings st;
    const QString fn = QFileDialog::getSaveFileName(this, tr("Save BIOS"), st.value("bios/dir").toString() + "/" + QFileInfo(f_[side].name).completeBaseName() + ".bin", biosFilter());
    if (fn.isEmpty()) return;
    QFile f(fn);
    const bool ok = f.open(QIODevice::WriteOnly) && f.write(f_[side].data) == f_[side].data.size() && f.flush();
    say(ok ? tr("Saved: %1").arg(QDir::toNativeSeparators(fn)) : tr("Not saved: %1").arg(f.errorString()), !ok);
}

QString BiosTools::result() const { return result_->text(); }

void BiosTools::refresh()
{
    for (int s = 0; s < 2; s++) {
        name_[s]->setText(f_[s].empty() ? tr("nothing open") : f_[s].name.toHtmlEscaped());
        name_[s]->setEnabled(!f_[s].empty());
        save_[s]->setEnabled(!f_[s].empty());
        clear_[s]->setEnabled(!f_[s].empty());
    }
    facts_->setRowCount(0);
    const QVector<std::pair<QString, QString>> fa[2] = {f_[0].facts(), f_[1].facts()};
    QStringList keys;
    for (const auto &l : fa) for (const auto &p : l) if (!keys.contains(p.first)) keys << p.first;
    for (const QString &k : std::as_const(keys)) {
        const int r = facts_->rowCount();
        facts_->insertRow(r);
        facts_->setItem(r, 0, cell(k));
        QString val[2];
        for (int s = 0; s < 2; s++) for (const auto &p : fa[s]) if (p.first == k) val[s] = p.second;
        const bool same = fa[0].isEmpty() || fa[1].isEmpty() || val[0] == val[1];
        for (int s = 0; s < 2; s++) facts_->setItem(r, 1 + s, cell(val[s], same && !val[s].startsWith("BAD") && k != tr("Careful")));
    }
    ranges_->setRowCount(0);
    hex_->clear();
    const bool both = !f_[0].empty() && !f_[1].empty();
    ranges_->setVisible(both);
    hex_->setVisible(both);
    result_->setVisible(both);
    if (!both) return;
    d_ = compareBios(f_[0], f_[1]);
    if (d_.ranges.isEmpty()) { result_->setText(tr("<b>A and B are identical.</b>")); ranges_->hide(); hex_->hide(); return; }
    QString t = tr("<b>%1 bytes are different</b> in %2 places, %3 are the same.").arg(d_.differ).arg(d_.ranges.size()).arg(d_.same);
    if (d_.onlyOne) t += " " + tr("The sizes differ: %1 bytes are only in the longer one. They are lined up at the %2.").arg(d_.onlyOne).arg(d_.offA || d_.offB ? tr("end, where a system BIOS starts") : tr("beginning"));
    result_->setText(t);
    const int n = int(std::min<qsizetype>(d_.ranges.size(), 5000));
    ranges_->setRowCount(n);
    for (int i = 0; i < n; i++) {
        const auto &r = d_.ranges[i];
        ranges_->setItem(i, 0, cell(QString("%1").arg(r.from, 5, 16, QChar('0')).toUpper()));
        ranges_->setItem(i, 1, cell(QString("%1").arg(r.to, 5, 16, QChar('0')).toUpper()));
        ranges_->setItem(i, 2, cell(QString::number(r.to - r.from + 1)));
    }
    ranges_->setCurrentCell(0, 0);
}

void BiosTools::showRange(int row)
{
    if (row < 0 || row >= d_.ranges.size()) { hex_->clear(); return; }
    const auto &r = d_.ranges[row];
    const int from = std::max(0, (r.from & ~15) - 16), to = std::min({d_.span, (r.to | 15) + 17, from + 16 * 256});
    const int off[2] = {d_.offA, d_.offB};
    QStringList out;
    for (int o = from; o < to; o += 16) {
        bool diff = false;
        QString line[2];
        for (int s = 0; s < 2; s++) {
            QString h, a;
            for (int i = o; i < o + 16; i++) {
                const int k = i - off[s], kk = i - off[1 - s];
                const bool have = k >= 0 && k < f_[s].data.size(), other = kk >= 0 && kk < f_[1 - s].data.size();
                const uchar c = have ? uchar(f_[s].data[k]) : 0;
                const bool d = have != other || (have && f_[s].data[k] != f_[1 - s].data[kk]);
                diff |= d;
                h += (have ? QString("%1").arg(c, 2, 16, QChar('0')).toUpper() : QString("--")) + (d ? '*' : ' ');
                a += have && c >= 32 && c < 127 ? QChar(c) : QChar('.');
            }
            line[s] = h + ' ' + a;
        }
        const QString at = QString("%1").arg(o, 5, 16, QChar('0')).toUpper();
        out << at + (diff ? "  A  " : "     ") + line[0];
        if (diff) out << QString(5, ' ') + "  B  " + line[1];
    }
    hex_->setPlainText(out.join('\n'));
}

// ---- the chip through the ROM cable: the module reads it into its own memory, then the image comes over in pieces
void BiosTools::readChip(int side, int kb)
{
    if (phase_) { say(tr("Still reading a chip."), true); return; }
    if (!link_) { say(tr("Connect the card first (top left)."), true); return; }
    side_ = side; size_ = kb * 1024; phase_ = 1; tries_ = 0;
    got_.clear();
    aop_romemu_cmd_t c{};
    c.op = AOP_RE_DUMP; c.sector_log2 = 12; c.size = uint32_t(size_);
    link_->send(AOP_NODE_BIOS, AOP_ROMEMU_CMD, &c, sizeof c);
    seq_ = link_->lastSeq();
    say(tr("The card is reading the chip..."));
    bar_->setRange(0, size_);
    bar_->setValue(0);
    bar_->show();
    wait_.start(20000);
}

void BiosTools::ask()
{
    if (!link_) return;
    const aop_romemu_read_t r{uint32_t(got_.size()), uint32_t(std::min<qsizetype>(kChunk, size_ - got_.size()))};
    wait_.start(1000);
    link_->send(AOP_NODE_BIOS, AOP_ROMEMU_READ, &r, sizeof r);
}

void BiosTools::chipEnd(const QString &err)
{
    wait_.stop();
    phase_ = 0;
    bar_->hide();
    if (err.isEmpty()) {
        set(side_, tr("chip %1 KB, %2").arg(size_ / 1024).arg(QDateTime::currentDateTime().toString("yyyy-MM-dd hh.mm")), got_);
        say(tr("Chip read. Save it before you close the program."));
    } else say(err, true);
    emit read(side_, err.isEmpty());
}

void BiosTools::onFrame(const Frame &f)
{
    if (!phase_ || f.hdr.src != AOP_NODE_BIOS) return;
    if (f.hdr.type == AOP_ROMEMU_STATUS && f.payload.size() >= int(sizeof(aop_romemu_status_t))) {
        aop_romemu_status_t s;
        std::memcpy(&s, f.payload.constData(), sizeof s);
        if (phase_ == 1 ? f.hdr.seq != seq_ : !s.err) return;            // an answer to somebody else's question
        if (s.err) {
            chipEnd(s.err == AOP_RX_PC_ON ? tr("The BIOS socket has power. Switch the test PC off first.")
                  : s.err == AOP_RX_UNSTABLE ? tr("Two reads of the chip were not the same. Check the cable, the adaptor and which way round the chip is.")
                  : s.err == AOP_RX_BUSY ? tr("The BIOS module is busy (it is standing in for the chip or a floppy drive).")
                  : tr("The card could not read the chip (error %1).").arg(s.err));
            return;
        }
        if (phase_ == 1) {
            if (s.size != uint32_t(size_)) { chipEnd(tr("The card read a different size than asked for.")); return; }
            crc_ = s.crc32;
            phase_ = 2;
            ask();
        }
    } else if (f.hdr.type == AOP_ROMEMU_DATA && phase_ == 2 && f.payload.size() > 4) {
        uint32_t o;
        std::memcpy(&o, f.payload.constData(), 4);
        if (o != uint32_t(got_.size()) || f.payload.size() - 4 > size_ - got_.size()) return;   // an answer to a repeated question
        got_ += f.payload.mid(4);
        tries_ = 0;
        bar_->setValue(int(got_.size()));
        if (got_.size() < size_) { ask(); return; }
        chipEnd(aop_crc32(reinterpret_cast<const uint8_t *>(got_.constData()), size_t(got_.size()), 0) == crc_ ? QString() : tr("The copy does not match what the card read. Try again."));
    }
}

// ================================================================ stand-in for the BIOS chip
namespace {
// What the flash ID command answers. Claude's picks, TO CHECK: the usual 128 KB chip of each kind.
const struct { const char *name; uint8_t mfr, dev, sector; } kKind[] = {
    {QT_TRANSLATE_NOOP("RomEmu", "ordinary ROM or EPROM (the PC can't write to it)"), 0, 0, 12}, {QT_TRANSLATE_NOOP("RomEmu", "flash chip 39SF / 29F (as SST39SF010A)"), 0xBF, 0xB5, 12},
    {QT_TRANSLATE_NOOP("RomEmu", "flash chip 29C / 29EE (as AT29C010A)"), 0x1F, 0xD5, 12}, {QT_TRANSLATE_NOOP("RomEmu", "flash chip 28F (as 28F010)"), 0x89, 0xB4, 12}};
}

QByteArray RomEmu::fit(const QByteArray &d, int chip)
{
    if (d.isEmpty() || d.size() > chip || chip % d.size()) return {};
    QByteArray r;
    while (r.size() < chip) r += d;
    return r;
}

RomEmu::RomEmu(QWidget *parent) : QWidget(parent)
{
    setAcceptDrops(true);
    auto *v = new QVBoxLayout(this);
    auto *hint = new QLabel(tr("The card takes the place of the BIOS chip through the ROM cable, so you can try another BIOS without a programmer. The real chip stays as it is."));
    hint->setObjectName("muted");
    hint->setWordWrap(true);
    v->addWidget(hint);
    state_ = new QLabel;
    state_->setWordWrap(true);
    v->addWidget(state_);
    auto *g = new QGridLayout;
    g->setColumnStretch(1, 1);
    file_ = new QLabel;
    auto *open = new QPushButton(tr("Open file..."));
    connect(open, &QPushButton::clicked, this, [this] {
        const QString fn = QFileDialog::getOpenFileName(this, tr("BIOS file"), QSettings().value("bios/dir").toString(), biosFilter());
        if (!fn.isEmpty()) { QSettings().setValue("bios/dir", QFileInfo(fn).path()); load(fn); }
    });
    g->addWidget(new QLabel(tr("BIOS")), 0, 0);
    g->addWidget(file_, 0, 1);
    g->addWidget(open, 0, 2);
    chip_ = new QComboBox;
    for (int kb : {8, 16, 32, 64, 128, 256}) chip_->addItem(tr("%1 KB").arg(kb), kb * 1024);
    chip_->setToolTip(tr("The size of the chip in the socket. A smaller BIOS is repeated until it is full."));
    connect(chip_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { show(); });
    g->addWidget(new QLabel(tr("Chip in the socket")), 1, 0);
    g->addWidget(chip_, 1, 1, 1, 2);
    kind_ = new QComboBox;
    for (const auto &k : kKind) kind_->addItem(tr(k.name));
    g->addWidget(new QLabel(tr("Behaves like")), 2, 0);
    g->addWidget(kind_, 2, 1, 1, 2);
    v->addLayout(g);
    auto_ = new QCheckBox(tr("Keep this BIOS in the card and use it every time"));
    report_ = new QCheckBox(tr("Show me when the PC writes to the chip"));
    v->addWidget(auto_);
    v->addWidget(report_);
    auto *b = new QHBoxLayout;
    use_ = new QPushButton(tr("Use this BIOS"));
    use_->setObjectName("primary");
    real_ = new QPushButton(tr("Back to the real chip"));
    connect(use_, &QPushButton::clicked, this, [this] { AdaptorBox::first(this, AdaptorBox::forChip(chip_->currentData().toInt()), [this] { use(); }); });
    connect(real_, &QPushButton::clicked, this, &RomEmu::realChip);
    b->addWidget(use_);
    b->addWidget(real_);
    b->addStretch(1);
    v->addLayout(b);
    bar_ = new QProgressBar;
    bar_->hide();
    v->addWidget(bar_);
    msg_ = new QLabel;
    msg_->setWordWrap(true);
    v->addWidget(msg_);
    log_ = new QPlainTextEdit;
    log_->setReadOnly(true);
    log_->setMaximumBlockCount(2000);
    log_->setMinimumHeight(60);
    QFont f("Consolas", 9);
    f.setStyleHint(QFont::Monospace);
    log_->setFont(f);
    log_->hide();
    connect(report_, &QCheckBox::toggled, log_, &QWidget::setVisible);
    v->addWidget(log_, 1);
    v->addStretch(0);
    wait_.setSingleShot(true);
    connect(&wait_, &QTimer::timeout, this, [this] {
        if (phase_ == 3 && ++tries_ < 4) { chunk(); return; }
        end(tr("The card's BIOS module does not answer."));
    });
    setLink(nullptr);
}

void RomEmu::dragEnterEvent(QDragEnterEvent *e) { if (dropped(e->mimeData()).size() == 1) e->acceptProposedAction(); }
void RomEmu::dropEvent(QDropEvent *e) { load(dropped(e->mimeData()).value(0)); e->acceptProposedAction(); }
void RomEmu::say(const QString &t, bool bad) { msg_->setStyleSheet(bad ? "color:#FFB040;" : "color:#4CC36A;"); msg_->setText(t); }

void RomEmu::setLink(Link *l)
{
    if (!l && phase_) end(tr("The connection to the card has ended."));
    link_ = l;
    have_ = false;
    show();
}

bool RomEmu::load(const QString &fn)
{
    QString err;
    const QByteArray d = readFile(fn, &err);
    if (err.isEmpty() && (d.size() > int(AOP_ROMEMU_MAX) || (d.size() & (d.size() - 1)))) err = tr("the size must be 8, 16, 32, 64, 128 or 256 KB");
    if (!err.isEmpty()) { say(tr("%1: %2").arg(QFileInfo(fn).fileName(), err), true); return false; }
    name_ = QFileInfo(fn).fileName();
    data_ = d;
    say({}, false);
    chip_->setCurrentIndex(std::max(0, chip_->findData(std::max(8192, int(d.size())))));
    show();
    return true;
}

void RomEmu::show()
{
    BiosFile b;
    b.data = data_;
    file_->setText(data_.isEmpty() ? tr("nothing open") : tr("%1 (%2 KB%3)").arg(name_).arg(data_.size() / 1024.0).arg(b.maker().isEmpty() ? QString() : ", " + b.maker()));
    const bool fits = !fit(data_, chip_->currentData().toInt()).isEmpty();
    use_->setEnabled(link_ && have_ && !phase_ && fits);
    use_->setToolTip(!data_.isEmpty() && !fits ? tr("This BIOS is larger than the chip") : QString());
    real_->setEnabled(link_ && have_ && !phase_ && (st_.state == AOP_RS_ON || st_.state == AOP_RS_WAIT || st_.saved));
    state_->setText(!link_ ? tr("Not connected.") : !have_ ? tr("The card's BIOS module does not answer.")
                  : st_.state == AOP_RS_ON ? tr("<b style='color:#4CC36A'>The PC runs from the card's BIOS.</b> Written by the PC: %1 times, %2 bytes changed").arg(st_.writes).arg(st_.changed)
                  : st_.state == AOP_RS_WAIT ? tr("<b>Ready.</b> The PC gets the card's BIOS when you switch it on.") : tr("The PC uses its real BIOS chip."));
}

void RomEmu::send(uint8_t op)
{
    aop_romemu_cmd_t c{};
    c.op = op;
    if (op == AOP_RE_CONFIG) {
        const auto &k = kKind[kind_->currentIndex()];
        c.kind = uint8_t(kind_->currentIndex()); c.mfr = k.mfr; c.dev = k.dev; c.sector_log2 = k.sector;
        c.flags = uint8_t((auto_->isChecked() ? AOP_RF_AUTO : 0) | (report_->isChecked() ? AOP_RF_REPORT : 0));
        c.size = uint32_t(image_.size());
    }
    c.crc32 = crc_;
    wait_.start(op == AOP_RE_SAVE ? 30000 : 3000);
    link_->send(AOP_NODE_BIOS, AOP_ROMEMU_CMD, &c, sizeof c);
    seq_ = link_->lastSeq();
}

void RomEmu::chunk()
{
    QByteArray p(4, 0);
    const uint32_t o = uint32_t(off_);
    std::memcpy(p.data(), &o, 4);
    p += image_.mid(off_, kChunk);
    len_ = int(p.size()) - 4;
    wait_.start(1000);
    link_->send(AOP_NODE_BIOS, AOP_ROMEMU_DATA, p.constData(), uint16_t(p.size()));
    seq_ = link_->lastSeq();
}

void RomEmu::use()
{
    if (!link_ || phase_ || !have_) return;
    image_ = fit(data_, chip_->currentData().toInt());
    if (image_.isEmpty()) return;
    crc_ = aop_crc32(reinterpret_cast<const uint8_t *>(image_.constData()), size_t(image_.size()), 0);
    off_ = tries_ = 0;
    bar_->setRange(0, int(image_.size()));
    bar_->setValue(0);
    bar_->show();
    say(tr("Loading..."), false);
    phase_ = 10;                                       // is the PC off now?
    send(AOP_RE_STATUS);
    show();
}

void RomEmu::realChip()
{
    if (!link_ || phase_ || !have_) return;
    phase_ = 11;
    send(AOP_RE_STATUS);
}

void RomEmu::end(const QString &err)
{
    wait_.stop();
    const int was = phase_;
    phase_ = 0;
    bar_->hide();
    if (!err.isEmpty()) say(err, true);
    else say(was == 9 ? (st_.saved && (st_.flags & AOP_RF_AUTO) ? tr("The PC uses its real chip until the card is switched off. The card keeps the other BIOS and uses it again after that, unless you load one without \"Keep\".") : tr("The PC uses its real chip again."))
                      : tr("%1 is ready. Switch the test PC on.").arg(name_), false);
    emit note(msg_->text());
    show();
    emit done(err.isEmpty());
}

void RomEmu::onFrame(const Frame &f)
{
    if (f.hdr.type == AOP_ROMEMU_WRITES) {
        QStringList l;
        for (int i = 0; i + 4 <= f.payload.size(); i += 4) {
            uint32_t w;
            std::memcpy(&w, f.payload.constData() + i, 4);
            l << QString("%1=%2").arg(w & 0xFFFFF, 5, 16, QChar('0')).arg(w >> 24, 2, 16, QChar('0')).toUpper();
        }
        log_->appendPlainText(l.join(' '));
        return;
    }
    if (f.hdr.type == AOP_ACK && phase_ == 3 && f.hdr.seq == seq_) {
        off_ += len_;
        tries_ = 0;
        bar_->setValue(off_);
        if (off_ < image_.size()) chunk(); else { phase_ = 4; send(AOP_RE_STATUS); }
        return;
    }
    if (f.hdr.type != AOP_ROMEMU_STATUS || f.payload.size() < int(sizeof st_)) return;
    std::memcpy(&st_, f.payload.constData(), sizeof st_);
    have_ = true;
    if (phase_ && f.hdr.seq == seq_) {
        if (st_.err) {
            end(st_.err == AOP_RX_BUSY ? tr("The BIOS module is busy (it is a floppy drive now, or reading a chip).") : st_.err == AOP_RX_CRC ? tr("The BIOS did not arrive whole. Try again.")
              : st_.err == AOP_RX_FLASH ? tr("The card could not store the BIOS.") : tr("The card refused (error %1).").arg(st_.err));
            return;
        }
        switch (phase_) {
        case 10: case 11:
            if (st_.socket_mv > 1000) { end(tr("Switch the test PC off first: its BIOS must not change while it runs.")); return; }
            phase_ = phase_ == 10 ? 1 : 9;
            send(AOP_RE_DISARM);
            return;
        case 1: phase_ = 2; send(AOP_RE_CONFIG); return;
        case 2: phase_ = 3; chunk(); return;
        case 4:
            if (st_.crc32 != crc_) { end(tr("The BIOS did not arrive whole. Try again.")); return; }
            if (auto_->isChecked()) { phase_ = 5; send(AOP_RE_SAVE); } else { phase_ = 6; send(AOP_RE_ARM); }
            return;
        case 5: phase_ = 6; send(AOP_RE_ARM); return;
        case 6: case 9: end({}); return;
        default: break;
        }
    }
    show();
}

// ================================================================ Video BIOS
QString VideoBios::folder()
{
    const QString d = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/video-bios";
    QDir().mkpath(d);
    return d;
}

QString VideoBios::problem(const QByteArray &d)
{
    BiosFile b;
    b.data = d;
    if (!b.optionLen()) return tr("not a video BIOS (it must start with 55 AA)");
    if (d.size() != int(AOP_GFX_BIOS_SIZE) || b.optionLen() != d.size()) return tr("must be exactly 32 KB");
    if (b.sum8()) return tr("bad checksum: a PC would ignore it");
    return {};
}

VideoBios::VideoBios(QWidget *parent) : QWidget(parent)
{
    setAcceptDrops(true);
    auto *v = new QVBoxLayout(this);
    state_ = new QLabel;
    state_->setWordWrap(true);
    v->addWidget(state_);
    card_ = new QWidget;
    {
        auto *cv = new QVBoxLayout(card_);
        cv->setContentsMargins(0, 0, 0, 0);
        in_ = table({QString(), tr("Video BIOS in the card"), tr("State")});
        in_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        for (int c : {0, 2}) in_->horizontalHeader()->setSectionResizeMode(c, QHeaderView::ResizeToContents);
        in_->setMinimumHeight(110);
        cv->addWidget(in_, 1);
        auto *cb = new QHBoxLayout;
        use_ = new QPushButton(tr("Use this one"));
        use_->setObjectName("primary");
        use_->setToolTip(tr("From the test PC's next start on. If the PC does not start with it, the card goes back to the one before."));
        ren_ = new QPushButton(tr("Rename..."));
        del_ = new QPushButton(tr("Delete"));
        connect(use_, &QPushButton::clicked, this, [this] { use(cardRow()); });
        connect(ren_, &QPushButton::clicked, this, [this] {
            const int p = cardRow();
            bool ok = false;
            const QString n = QInputDialog::getText(this, tr("Rename"), tr("Name in the card's menu (at most 24 plain letters):"), QLineEdit::Normal, cardName(p), &ok);
            if (ok && !nameFor(n).isEmpty()) rename(p, n);
        });
        connect(del_, &QPushButton::clicked, this, [this] {
            const int p = cardRow();
            if (QMessageBox::question(this, tr("Delete"), tr("Delete %1 from the card?").arg(cardName(p))) == QMessageBox::Yes) removeFromCard(p);
        });
        for (auto *x : {use_, ren_, del_}) cb->addWidget(x);
        cb->addStretch(1);
        cv->addLayout(cb);
        connect(in_, &QTableWidget::itemSelectionChanged, this, &VideoBios::showState);
    }
    v->addWidget(card_, 1);
    auto *h = new QHBoxLayout;
    h->addWidget(new QLabel(tr("Graphics card to imitate")));
    model_ = new QComboBox;
    model_->addItem(tr("Tseng ET4000"));
    model_->addItem(tr("Cirrus Logic (not written yet)"));
    model_->setItemData(1, 0, Qt::UserRole - 1);        // can't be picked
    h->addWidget(model_, 1);
    v->addLayout(h);
    list_ = table({tr("Video BIOS on this computer"), tr("Made"), tr("State")});
    list_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int c : {1, 2}) list_->horizontalHeader()->setSectionResizeMode(c, QHeaderView::ResizeToContents);
    list_->setMinimumHeight(110);
    v->addWidget(list_, 1);
    about_ = new QLabel;
    about_->setObjectName("muted");
    about_->setWordWrap(true);
    v->addWidget(about_);
    auto *b = new QHBoxLayout;
    auto *add = new QPushButton(tr("Add file..."));
    remove_ = new QPushButton(tr("Remove"));
    connect(add, &QPushButton::clicked, this, [this] { addFiles(QFileDialog::getOpenFileNames(this, tr("Video BIOS"), QSettings().value("bios/dir").toString(), biosFilter())); });
    connect(remove_, &QPushButton::clicked, this, [this] {
        QString n;
        current(&n);
        const QString p = folder() + "/" + n;
        if (n.isEmpty() || !QFile::exists(p)) return;
        if (QMessageBox::question(this, tr("Remove"), tr("Remove %1 from the list? The file is deleted from this program's folder, not from where you added it.").arg(n)) != QMessageBox::Yes) return;
        QFile::remove(p);
        refresh();
    });
    b->addWidget(add);
    b->addWidget(remove_);
    b->addStretch(1);
    v->addLayout(b);
    toLbl_ = new QLabel(tr("Into place"));
    to_ = new QComboBox;
    to_->addItem(tr("a free one"), -1);
    b->addWidget(toLbl_);
    b->addWidget(to_);
    restart_ = new QCheckBox(tr("Restart the test PC afterwards"));
    restart_->setChecked(true);
    restart_->setToolTip(tr("A PC only looks for a video BIOS when it starts. The card presses reset if its reset lead is on the motherboard."));
    v->addWidget(restart_);
    auto *b2 = new QHBoxLayout;
    load_ = new QPushButton(tr("Load into the card"));
    load_->setObjectName("primary");
    connect(load_, &QPushButton::clicked, this, [this] { startAt(haveL_ ? to_->currentData().toInt() : 0); });
    off_ = new QPushButton(tr("Use the PC's own graphics card"));
    connect(off_, &QPushButton::clicked, this, [this] {
        if (!link_) return;
        const aop_gfx_cmd_t c{AOP_GX_OFF, 0, 0};
        link_->send(AOP_NODE_ISA, AOP_GFX_CMD, &c, sizeof c);
    });
    b2->addWidget(load_);
    b2->addWidget(off_);
    b2->addStretch(1);
    v->addLayout(b2);
    bar_ = new QProgressBar;
    bar_->setRange(0, int(AOP_GFX_BIOS_SIZE));
    bar_->hide();
    v->addWidget(bar_);
    msg_ = new QLabel;
    msg_->setWordWrap(true);
    v->addWidget(msg_);
    connect(list_, &QTableWidget::itemSelectionChanged, this, &VideoBios::showState);
    wait_.setSingleShot(true);
    connect(&wait_, &QTimer::timeout, this, [this] { end(tr("The card does not answer.")); });
    refresh();
}

void VideoBios::dragEnterEvent(QDragEnterEvent *e) { if (!dropped(e->mimeData()).isEmpty()) e->acceptProposedAction(); }
void VideoBios::dropEvent(QDropEvent *e) { addFiles(dropped(e->mimeData())); e->acceptProposedAction(); }

void VideoBios::addFiles(const QStringList &files)
{
    QStringList bad;
    QString last;
    for (const QString &fn : files) {
        QString err;
        const QByteArray d = readFile(fn, &err);
        if (err.isEmpty()) err = problem(d);
        if (!err.isEmpty()) { bad << tr("%1: %2").arg(QFileInfo(fn).fileName(), err); continue; }
        QString n = QFileInfo(fn).fileName();
        for (int i = 2; QFile::exists(folder() + "/" + n); i++) {
            QFile o(folder() + "/" + n);
            if (o.open(QIODevice::ReadOnly) && o.readAll() == d) break;
            n = QFileInfo(fn).completeBaseName() + QString(" (%1).bin").arg(i);
        }
        QFile o(folder() + "/" + n);
        if (o.open(QIODevice::WriteOnly) && o.write(d) == d.size()) last = n; else bad << tr("%1: %2").arg(n, o.errorString());
    }
    refresh();
    if (!last.isEmpty()) select(last);
    msg_->setStyleSheet("color:#FFB040;");
    msg_->setText(bad.join('\n'));
}

QStringList VideoBios::names() const { QStringList l; for (int r = 0; r < list_->rowCount(); r++) l << list_->item(r, 0)->text(); return l; }
void VideoBios::select(const QString &name) { list_->selectRow(int(names().indexOf(name))); }

void VideoBios::refresh()
{
    const QString was = list_->currentRow() >= 0 && list_->item(list_->currentRow(), 0) ? list_->item(list_->currentRow(), 0)->text() : QSettings().value("vbios/last").toString();
    list_->setRowCount(0);
    for (const QString &d : {QCoreApplication::applicationDirPath() + "/video-bios", folder()})
        for (const QFileInfo &f : QDir(d).entryInfoList({"*.bin", "*.rom"}, QDir::Files, QDir::Name)) {
            const int r = list_->rowCount();
            list_->insertRow(r);
            auto *i = cell(f.fileName());
            i->setData(Qt::UserRole, f.filePath());
            list_->setItem(r, 0, i);
            list_->setItem(r, 1, cell({}));
            list_->setItem(r, 2, cell({}));
        }
    select(was);
    if (list_->currentRow() < 0 && list_->rowCount()) list_->selectRow(0);
    showState();
}

QByteArray VideoBios::current(QString *name) const
{
    const int r = list_->currentRow();
    if (r < 0 || !list_->item(r, 0)) return {};
    if (name) *name = list_->item(r, 0)->text();
    QString err;
    return readFile(list_->item(r, 0)->data(Qt::UserRole).toString(), &err);
}

void VideoBios::showState()
{
    QString onCard;
    for (int r = 0; r < list_->rowCount(); r++) {
        BiosFile b;
        QString err;
        b.data = readFile(list_->item(r, 0)->data(Qt::UserRole).toString(), &err);
        const QString p = problem(b.data);
        bool here = !haveL_ && haveSt_ && st_.size && p.isEmpty() && b.crc32() == st_.crc32;
        for (int i = 0; haveL_ && i < int(AOP_VBIOS_PLACES); i++) here = here || (!cardName(i).isEmpty() && l_.slot[i].crc32 == b.crc32() && p.isEmpty());
        if (here) onCard = list_->item(r, 0)->text();
        list_->item(r, 1)->setText(b.date());
        list_->item(r, 2)->setText(!p.isEmpty() ? p : here ? tr("in the card") : tr("ready"));
        list_->item(r, 2)->setForeground(!p.isEmpty() ? QColor(0xFF, 0xB0, 0x40) : here ? QColor(0x4C, 0xC3, 0x6A) : QColor(0xC9, 0xCD, 0xD2));
    }
    if (haveL_) {
        onCard = cardName(l_.chosen);
        const int was = cardRow();
        const QSignalBlocker quiet(in_);
        in_->setRowCount(0);
        const int pick = to_->currentData().toInt();
        to_->clear();
        to_->addItem(tr("a free one"), -1);
        for (int i = 0; i < int(AOP_VBIOS_PLACES); i++) {
            const QString n = cardName(i);
            to_->addItem(n.isEmpty() ? QString::number(i + 1) : tr("%1, replace %2").arg(i + 1).arg(n), i);
            if (n.isEmpty()) continue;
            const int r = in_->rowCount();
            in_->insertRow(r);
            auto *no = cell(QString::number(i + 1));
            no->setData(Qt::UserRole, i);
            in_->setItem(r, 0, no);
            in_->setItem(r, 1, cell(n));
            QStringList t;
            if (i == l_.loaded) t << tr("in use");
            if (i == l_.chosen && i != l_.loaded) t << tr("from the next start");
            if (!i) t << tr("to fall back to");
            in_->setItem(r, 2, cell(t.join(", ")));
            if (i == l_.loaded || i == l_.chosen) in_->item(r, 2)->setForeground(QColor(0x4C, 0xC3, 0x6A));
            if (i == was || (was < 0 && i == l_.chosen)) in_->selectRow(r);
        }
        to_->setCurrentIndex(std::max(0, to_->findData(pick)));
    }
    card_->setVisible(haveL_);
    toLbl_->setVisible(haveL_);
    to_->setVisible(haveL_);
    const int row = cardRow();
    use_->setEnabled(link_ && haveL_ && !phase_ && row >= 0 && (row != l_.chosen || (l_.loaded != 0xFF && l_.loaded != row)));
    ren_->setEnabled(link_ && haveL_ && !phase_ && row >= 0);
    del_->setEnabled(link_ && haveL_ && !phase_ && row > 0 && row != l_.chosen && row != l_.loaded);
    state_->setText(!link_ ? tr("No card connected.") : !haveSt_ ? tr("This card does not answer about graphics.")
                  : !st_.size ? tr("The card holds no video BIOS yet.")
                  : tr("In the card: <b>%1</b>. %2").arg(onCard.isEmpty() ? tr("a video BIOS that is not in this list") : onCard.toHtmlEscaped(),
                        st_.state == AOP_GXS_RUNNING ? tr("The card is the PC's graphics card now.") : st_.flags & AOP_GXF_ON ? tr("The card takes over when the PC starts.") : tr("The PC uses its own graphics card.")));
    BiosFile sel;
    sel.data = current(&sel.name);
    about_->setText(sel.empty() ? tr("Add a 32 KB video BIOS made for the ET4000 that the card imitates.") : tr("%1: maker %2, CRC32 %3").arg(sel.name, sel.maker().isEmpty() ? tr("not found") : sel.maker(), QString("%1").arg(sel.crc32(), 8, 16, QChar('0')).toUpper()));
    load_->setEnabled(link_ && haveSt_ && !phase_ && !sel.empty() && problem(sel.data).isEmpty());
    off_->setEnabled(link_ && haveSt_ && !phase_ && (st_.flags & AOP_GXF_ON));
    remove_->setEnabled(!sel.empty() && QFile::exists(folder() + "/" + sel.name));
}

void VideoBios::setLink(Link *l)
{
    if (!l && phase_) end(tr("The connection to the card has ended."));
    link_ = l;
    haveSt_ = false;
    haveL_ = false;
    if (l) { const aop_gfx_cmd_t c{AOP_GX_STATUS, 0, 0}; l->send(AOP_NODE_ISA, AOP_GFX_CMD, &c, sizeof c); l->send(AOP_NODE_ISA, AOP_VBIOS_CMD); }
    showState();
}

QString VideoBios::nameFor(const QString &file)
{
    QString n = file;
    if (n.endsWith(".bin", Qt::CaseInsensitive) || n.endsWith(".rom", Qt::CaseInsensitive)) n.chop(4);
    n.replace('_', ' ');
    for (QChar &c : n) if (c < QChar(32) || c > QChar(126)) c = '?';
    return n.simplified().left(24).trimmed();
}

QString VideoBios::cardName(int p) const { return p < 0 || p >= int(AOP_VBIOS_PLACES) ? QString() : QString::fromLatin1(l_.slot[p].name, int(qstrnlen(l_.slot[p].name, sizeof l_.slot[p].name))); }
int VideoBios::cardRow() const { const int r = in_->currentRow(); return r < 0 || !in_->item(r, 0) ? -1 : in_->item(r, 0)->data(Qt::UserRole).toInt(); }

void VideoBios::vb(uint8_t op, int place, const QString &name)
{
    aop_vbios_cmd_t c{};
    c.op = op; c.slot = uint8_t(place);
    const QByteArray n = nameFor(name).toLatin1();
    std::memcpy(c.name, n.constData(), size_t(std::min<qsizetype>(n.size(), sizeof c.name)));
    link_->send(AOP_NODE_ISA, AOP_VBIOS_CMD, &c, sizeof c);
    seq_ = link_->lastSeq();
    wait_.start(5000);
}

void VideoBios::use(int p)
{
    if (!link_ || phase_ || !haveL_ || cardName(p).isEmpty()) return;
    name_ = cardName(p); place_ = p;
    msg_->setStyleSheet({});
    msg_->setText(tr("Choosing %1...").arg(name_));
    phase_ = 6;
    vb(AOP_VB_CHOOSE, p);
    showState();
}
void VideoBios::rename(int p, const QString &n) { if (link_ && !phase_ && haveL_ && !cardName(p).isEmpty()) { phase_ = 7; msg_->setText(tr("Renamed.")); vb(AOP_VB_NAME, p, n); showState(); } }
void VideoBios::removeFromCard(int p) { if (link_ && !phase_ && haveL_ && !cardName(p).isEmpty()) { phase_ = 7; msg_->setText(tr("Deleted from the card.")); vb(AOP_VB_DELETE, p); showState(); } }

void VideoBios::start() { startAt(haveL_ ? -1 : 0); }

void VideoBios::startAt(int place)
{
    QString n;
    image_ = current(&n);
    if (!link_ || phase_ || !problem(image_).isEmpty()) return;
    QSettings().setValue("vbios/last", n);
    name_ = nameFor(n);
    place_ = 0;
    if (haveL_) {
        const uint32_t crc = aop_crc32(reinterpret_cast<const uint8_t *>(image_.constData()), size_t(image_.size()), 0);
        if (place < 0) for (int i = 0; i < int(AOP_VBIOS_PLACES); i++) if (!cardName(i).isEmpty() && l_.slot[i].crc32 == crc) { use(i); return; }   // it is in there already
        if (cardName(0).isEmpty()) place = 0;          // the one to fall back to has to be there first
        for (int i = 0; i < int(AOP_VBIOS_PLACES) && place < 0; i++) if (cardName(i).isEmpty()) place = i;
        if (place < 0) {
            msg_->setStyleSheet("color:#FFB040;");
            msg_->setText(tr("The card is full. Choose the place to replace, or delete one."));
            emit done(false);
            return;
        }
        place_ = place;
    }
    aop_fw_begin_t b{};
    b.target = 2; b.reserved[0] = uint8_t(place_); b.size = uint32_t(image_.size());
    b.crc32 = aop_crc32(reinterpret_cast<const uint8_t *>(image_.constData()), size_t(image_.size()), 0);
    phase_ = 1; off0_ = 0;
    msg_->setStyleSheet({});
    msg_->setText(tr("Loading %1...").arg(n));
    bar_->setValue(0);
    bar_->show();
    showState();
    wait_.start(3000);
    link_->send(AOP_NODE_ISA, AOP_FW_BEGIN, &b, sizeof b);
}

void VideoBios::finish()                               // stored and chosen: the graphics card starts again with it, or not
{
    phase_ = 4;
    const aop_gfx_cmd_t c{uint8_t(restart_->isChecked() ? AOP_GX_ON : AOP_GX_STATUS), uint8_t(st_.flags & AOP_GXF_BUS8), 0};
    link_->send(AOP_NODE_ISA, AOP_GFX_CMD, &c, sizeof c);
    seq_ = link_->lastSeq();
    wait_.start(8000);
}

void VideoBios::next()
{
    if (off0_ < image_.size()) {
        QByteArray p(4, 0);
        const uint32_t o = uint32_t(off0_);
        std::memcpy(p.data(), &o, 4);
        p += image_.mid(off0_, kChunk);
        off0_ += int(p.size()) - 4;
        phase_ = 2;
        bar_->setValue(off0_);
        link_->send(AOP_NODE_ISA, AOP_FW_CHUNK, p.constData(), uint16_t(p.size()));
        wait_.start(3000);
    } else {
        phase_ = 3;
        link_->send(AOP_NODE_ISA, AOP_FW_END);
        wait_.start(10000);                            // the card erases and writes its flash now
    }
}

void VideoBios::end(const QString &err)
{
    wait_.stop();
    phase_ = 0;
    bar_->hide();
    msg_->setStyleSheet(err.isEmpty() ? "color:#4CC36A;" : "color:#FFB040;");
    if (!err.isEmpty()) msg_->setText(err);
    emit note(msg_->text());
    emit done(err.isEmpty());
    showState();
}

void VideoBios::onFrame(const Frame &f)
{
    if (f.hdr.type == AOP_GFX_STATUS && f.payload.size() >= int(sizeof st_)) {
        std::memcpy(&st_, f.payload.constData(), sizeof st_);
        haveSt_ = true;
        if (phase_ == 4 && f.hdr.seq == seq_) {
            if (haveL_) link_->send(AOP_NODE_ISA, AOP_VBIOS_CMD);     // which one is loaded now
            msg_->setText(!restart_->isChecked() ? tr("%1 is used from the next time the PC is switched on.").arg(name_)
                        : st_.err == AOP_GXE_OK && st_.state == AOP_GXS_RUNNING ? tr("%1 is loaded, and the PC is restarting. If its screen does not change, press the PC's own reset button.").arg(name_)
                        : tr("%1 is chosen. Switch the test PC on to use it.").arg(name_));
            const bool trouble = st_.err != AOP_GXE_OK && st_.err != AOP_GXE_NO_DESIGN;
            end(trouble ? tr("Loaded, but the card could not start as a graphics card (error %1).").arg(st_.err) : QString());
            return;
        }
        showState();
    } else if (f.hdr.type == AOP_FW_STATUS && phase_ && phase_ < 4 && f.payload.size() >= int(sizeof(aop_fw_status_t))) {
        aop_fw_status_t s;
        std::memcpy(&s, f.payload.constData(), sizeof s);
        if (s.status != AOP_FWS_OK) { end(tr("The card did not take it (error %1). The one it had before may be gone: load again.").arg(s.status)); return; }
        if (phase_ < 3) { next(); return; }
        if (haveL_) { phase_ = 5; vb(AOP_VB_NAME, place_, name_); } else finish();
    } else if (f.hdr.type == AOP_VBIOS_LIST && f.payload.size() >= int(sizeof l_)) {
        std::memcpy(&l_, f.payload.constData(), sizeof l_);
        haveL_ = true;
        if (phase_ >= 5 && f.hdr.seq == seq_) {
            if (l_.err) { end(l_.err == 2 ? tr("That one can't be deleted: it is in use, or it is the one to fall back to.") : tr("The card has no video BIOS in that place.")); return; }
            if (phase_ == 5) { phase_ = 6; vb(AOP_VB_CHOOSE, place_); }
            else if (phase_ == 6) finish();
            else { end({}); return; }
        }
        showState();
    }
}
