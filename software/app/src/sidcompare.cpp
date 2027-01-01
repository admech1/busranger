#include "sidcompare.h"
#include "sidpanel.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QHideEvent>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTabBar>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#ifdef Q_OS_WIN
#include <windows.h>
#include <mmsystem.h>
#endif

namespace {
const QColor kA(0x4B, 0x9B, 0xF0), kB(0xF0, 0x7A, 0x45);
std::vector<float> toFloat(const std::vector<qint16> &p) { std::vector<float> f; f.reserve(p.size()); for (qint16 v : p) f.push_back(v / 32767.f); return f; }
std::vector<qint16> toInt(const std::vector<float> &p) { std::vector<qint16> r; r.reserve(p.size()); for (float v : p) r.push_back(qint16(std::lround(std::max(-1.f, std::min(1.f, v)) * 32767))); return r; }
QString hzText(double x) { return x >= 1000 ? QString("%1 kHz").arg(x / 1000, 0, 'f', 1) : QString("%1 Hz").arg(std::floor(x / 10 + .5) * 10); }
QString dbText(double x) { return QString("%1 dB").arg(x, 0, 'f', 1); }
bool goodId(const QString &id) { static const QRegularExpression r("^c[A-Za-z0-9_]{1,40}$"); return r.match(id).hasMatch(); }
QString newId() { return "c" + QString::number(QDateTime::currentMSecsSinceEpoch(), 36) + QString::number(QRandomGenerator::global()->bounded(1679616), 36); }
}

// ================================================================ the chips
QString SidCatalog::folder() { return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/sid-chips"; }

SidCatalog::SidCatalog(QObject *parent) : QObject(parent) { pool_.setMaxThreadCount(2); demos_ = QSettings().value("sid/demos", true).toBool(); }
SidCatalog::~SidCatalog() { stop_ = true; pool_.clear(); pool_.waitForDone(); }

bool SidCatalog::sameFilter(const SidChip &a, const SidChip &b)
{
    const auto kind = [](const SidChip &c) { return (c.caps == "470p" && c.type == "6581") || (c.caps == "22n" && c.type != "6581") ? QString("c64") : c.caps; };
    return kind(a) != "?" && kind(a) == kind(b);
}

std::shared_ptr<SidChip> SidCatalog::find(const QString &id) const { for (const auto &c : chips_) if (c->id == id) return c; return {}; }

void SidCatalog::work(const std::shared_ptr<SidChip> &c, std::function<bool(SidChip &)> job)
{
    jobs_++;
    auto copy = std::make_shared<SidChip>(*c);               // the thread has its own
    pool_.start([this, c, copy, job] {
        const bool ok = job(*copy);
        QMetaObject::invokeMethod(this, [this, c, copy, ok] {
            jobs_--;
            if (ok) { c->pcm = std::move(copy->pcm); c->an = std::move(copy->an); c->ready = true; }
            else chips_.erase(std::remove(chips_.begin(), chips_.end(), c), chips_.end());
            emit changed();
        }, Qt::QueuedConnection);
    });
}

void SidCatalog::load()
{
    if (loaded_) return;
    loaded_ = true;
    const QDir d(folder());
    for (const auto &f : d.entryList({"c*.json"}, QDir::Files, QDir::Time | QDir::Reversed)) {
        const QString id = f.chopped(5);
        QFile j(d.filePath(f));
        if (!goodId(id) || !j.open(QIODevice::ReadOnly)) continue;
        const auto o = QJsonDocument::fromJson(j.readAll()).object();
        auto c = std::make_shared<SidChip>();
        c->id = id; c->name = o["name"].toString(id); c->type = o["type"].toString("6581"); c->marking = o["marking"].toString(); c->date = o["date"].toString(); c->notes = o["notes"].toString(); c->caps = o["caps"].toString("?");
        chips_.push_back(c);
        work(c, [path = d.filePath(id + ".wav")](SidChip &x) {
            QFile w(path);
            std::vector<float> pcm; int rate = 0; QString err;
            if (!w.open(QIODevice::ReadOnly) || !SidRun::readWav(w.readAll(), &pcm, &rate, &err) || rate != SidRun::Rate || pcm.size() != size_t(SidRun::run().samples)) return false;
            for (float &v : pcm) v *= 32768 / 32767.f;       // exactly what was saved
            x.pcm = toInt(pcm);
            x.an = SidRun::analyse(pcm);
            return true;
        });
    }
    if (demos_) addDemos();
    emit changed();
}

void SidCatalog::addDemos()
{
    int seed = 1;
    for (const auto &d : SidRun::demos()) {
        auto c = std::make_shared<SidChip>();
        c->id = d.id; c->name = QCoreApplication::translate("SidRun", d.name); c->type = d.type; c->marking = d.marking; c->date = d.date; c->caps = "c64"; c->demo = true;
        chips_.push_back(c);
        work(c, [this, m = d.m, s = seed++](SidChip &x) {
            const auto pcm = SidRun::simulate(m, s, &stop_);
            if (pcm.empty()) return false;
            x.pcm = toInt(pcm);
            x.an = SidRun::analyse(pcm);
            return true;
        });
    }
}

void SidCatalog::showDemos(bool on)
{
    if (on == demos_) return;
    demos_ = on;
    QSettings().setValue("sid/demos", on);
    if (!loaded_) return;
    if (on) addDemos(); else chips_.erase(std::remove_if(chips_.begin(), chips_.end(), [](const auto &c) { return c->demo; }), chips_.end());
    emit changed();
}

bool SidCatalog::saveInfo(const SidChip &c, QString *err)
{
    QSaveFile f(folder() + "/" + c.id + ".json");
    const QJsonObject o{{"name", c.name}, {"type", c.type}, {"marking", c.marking}, {"date", c.date}, {"notes", c.notes}, {"caps", c.caps}};
    if (f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(o).toJson()) > 0 && f.commit()) return true;
    *err = tr("The chip could not be saved: %1").arg(f.errorString());
    return false;
}

QString SidCatalog::add(SidChip c, const std::vector<float> &pcm, QString *err)
{
    load();
    if (pcm.size() != size_t(SidRun::run().samples)) { *err = tr("The recording has the wrong length."); return {}; }
    c.id = newId();
    c.demo = c.ready = false;
    c.pcm = toInt(pcm);
    QDir().mkpath(folder());
    QSaveFile w(folder() + "/" + c.id + ".wav");
    const QByteArray data = SidRun::wav(c.pcm, 0, c.pcm.size());
    if (!w.open(QIODevice::WriteOnly) || w.write(data) != data.size() || !w.commit()) { *err = tr("The chip could not be saved: %1").arg(w.errorString()); return {}; }
    if (!saveInfo(c, err)) { QFile::remove(folder() + "/" + c.id + ".wav"); return {}; }
    auto p = std::make_shared<SidChip>(std::move(c));
    chips_.insert(std::find_if(chips_.begin(), chips_.end(), [](const auto &x) { return x->demo; }), p);
    work(p, [](SidChip &x) { x.an = SidRun::analyse(toFloat(x.pcm)); return true; });
    emit changed();
    return p->id;
}

bool SidCatalog::change(const SidChip &c, QString *err)
{
    const auto p = find(c.id);
    if (!p || p->demo || !saveInfo(c, err)) return false;
    p->name = c.name; p->type = c.type; p->marking = c.marking; p->date = c.date; p->notes = c.notes; p->caps = c.caps;
    emit changed();
    return true;
}

bool SidCatalog::remove(const QString &id, QString *err)
{
    const auto p = find(id);
    if (!p || p->demo || !goodId(id)) return false;
    QFile j(folder() + "/" + id + ".json"), w(folder() + "/" + id + ".wav");
    if ((j.exists() && !j.remove()) || (w.exists() && !w.remove())) { *err = tr("The chip could not be deleted: %1").arg(j.error() != QFile::NoError ? j.errorString() : w.errorString()); return false; }
    chips_.erase(std::remove(chips_.begin(), chips_.end(), p), chips_.end());
    emit changed();
    return true;
}

int SidCatalog::importBackup(const QByteArray &json, QString *err)
{
    const auto o = QJsonDocument::fromJson(json).object();
    if (o["app"].toString() != "sid-chip-compare" || !o["chips"].isArray()) { *err = tr("That is not a backup file of SID chip compare."); return 0; }
    int n = 0, bad = 0;
    for (const auto &v : o["chips"].toArray()) {
        const auto x = v.toObject();
        const QByteArray raw = QByteArray::fromBase64(x["pcm"].toString().toLatin1());
        if (raw.size() != qsizetype(SidRun::run().samples) * 2) { bad++; continue; }
        std::vector<float> pcm;
        for (qsizetype i = 0; i < raw.size(); i += 2) pcm.push_back(qFromLittleEndian<qint16>(raw.constData() + i) / 32767.f);
        SidChip c;
        c.name = x["name"].toString().left(60); c.type = x["model"].toString("6581").left(20); c.marking = x["marking"].toString().left(30); c.date = x["date"].toString().left(12); c.notes = x["notes"].toString().left(2000); c.caps = "c64";
        if (add(c, pcm, err).isEmpty()) return n;
        n++;
    }
    if (bad) *err = tr("%1 chips in the file could not be read.").arg(bad);
    else if (!n) *err = tr("There are no chips in that file.");
    return n;
}

// ================================================================ the picture: two lines over each other
class SidChart : public QWidget {
public:
    struct Axis { double lo = 0, hi = 1; bool log = false; QVector<QPair<double, QString>> marks; };
    SidChart() { setMinimumHeight(210); }
    void set(const QVector<QPointF> &a, const QVector<QPointF> &b, const Axis &x, const Axis &y) { l_[0] = a; l_[1] = b; x_ = x; y_ = y; update(); }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QFont f = font();
        f.setPixelSize(11);
        p.setFont(f);
        const QRectF r(62, 10, width() - 76, height() - 36);
        const auto pos = [](const Axis &a, double v) { return a.log ? std::log(std::max(v, a.lo) / a.lo) / std::log(a.hi / a.lo) : (v - a.lo) / (a.hi - a.lo); };
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0x14, 0x16, 0x1A));
        p.drawRoundedRect(rect(), 4, 4);
        if (l_[0].isEmpty()) return;
        for (const auto &[v, t] : y_.marks) { const double y = r.bottom() - pos(y_, v) * r.height(); p.setPen(QColor(0x2E, 0x33, 0x3A)); p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y)); p.setPen(QColor(0x9A, 0xA2, 0xAE)); p.drawText(QRectF(0, y - 8, 56, 16), Qt::AlignRight | Qt::AlignVCenter, t); }
        for (const auto &[v, t] : x_.marks) { const double x = r.left() + pos(x_, v) * r.width(); p.setPen(QColor(0x9A, 0xA2, 0xAE)); p.drawText(QRectF(std::max(0.0, std::min(x - 40, width() - 82.0)), r.bottom() + 6, 80, 16), Qt::AlignCenter, t); }
        p.setClipRect(r.adjusted(-2, -2, 2, 2));
        p.setBrush(Qt::NoBrush);
        for (int i = 1; i >= 0; i--) {
            QPainterPath path;
            for (int k = 0; k < l_[i].size(); k++) { const QPointF q(r.left() + pos(x_, l_[i][k].x()) * r.width(), r.bottom() - pos(y_, l_[i][k].y()) * r.height()); k ? path.lineTo(q) : path.moveTo(q); }
            p.setPen(QPen(i ? kB : kA, 2));
            p.drawPath(path);
        }
    }
private:
    QVector<QPointF> l_[2];
    Axis x_, y_;
};

// ================================================================ the page
SidBox::SidBox(QWidget *parent) : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    tabs_ = new QTabBar;
    tabs_->addTab(tr("Test a chip"));
    tabs_->addTab(tr("Compare chips"));
    tabs_->addTab(tr("My chips"));
    tabs_->setExpanding(false);
    tabs_->setDrawBase(false);
    v->addWidget(tabs_);
    cat_ = new SidCatalog(this);
    page_[0] = panel_ = new SidPanel;
    page_[1] = new QWidget;
    page_[2] = new QWidget;
    buildCompare(page_[1]);
    buildChips(page_[2]);
    for (auto *p : page_) v->addWidget(p, 1);
    page_[1]->hide();
    page_[2]->hide();
    connect(tabs_, &QTabBar::currentChanged, this, &SidBox::showTab);
    connect(panel_, &SidPanel::runningChanged, this, [this](bool on) { tabs_->setTabEnabled(1, !on); tabs_->setTabEnabled(2, !on); });   // a hidden test page switches the chip off
    connect(panel_, &SidPanel::recorded, this, [this](const std::vector<float> &pcm, const QString &type, const QString &caps) {
        SidChip c;
        c.type = type;
        c.caps = caps;
        QTimer::singleShot(0, this, [this, c, pcm] { save(c, pcm); });
    });
    connect(cat_, &SidCatalog::changed, this, &SidBox::fill);
    tick_.setInterval(100);
    connect(&tick_, &QTimer::timeout, this, [this] {
        const auto &t = SidRun::run().tests[test_];
        const double len = sel_ < 0 ? t.t1 - t.t0 : t.parts[sel_].t1 - t.parts[sel_].t0, at = offset_ + since_.elapsed() / 1000.0;
        if (at >= len) stopSound(); else time_->setText(tr("%1 of %2 s").arg(at, 0, 'f', 1).arg(len, 0, 'f', 1));
    });
    refresh();
}

SidBox::~SidBox() { stopSound(); disconnect(cat_, nullptr, this, nullptr); }
void SidBox::hideEvent(QHideEvent *e) { if (!e->spontaneous()) stopSound(); QWidget::hideEvent(e); }

void SidBox::showTab(int tab)
{
    tabs_->setCurrentIndex(tab);
    for (int i = 0; i < 3; i++) page_[i]->setVisible(i == tab);
    if (tab != 1) stopSound();
    if (tab) cat_->load();
}

void SidBox::buildCompare(QWidget *w)
{
    auto *v = new QVBoxLayout(w);
    auto *g = new QHBoxLayout;
    for (int i = 0; i < 2; i++) {
        auto *n = new QLabel(i ? "B" : "A");
        n->setStyleSheet(QString("color:%1;font-weight:bold;font-size:16px").arg((i ? kB : kA).name()));
        chip_[i] = new QComboBox;
        chip_[i]->setObjectName(i ? "sidB" : "sidA");
        chip_[i]->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        chip_[i]->setMinimumContentsLength(12);
        g->addWidget(n);
        g->addWidget(chip_[i], 1);
        connect(chip_[i], &QComboBox::currentIndexChanged, this, [this] { if (!filling_) refresh(); });
        if (i) continue;
        auto *swap = new QPushButton(tr("Swap"));
        g->addWidget(swap);
        connect(swap, &QPushButton::clicked, this, [this] { compare(chip_[1]->currentData().toString(), chip_[0]->currentData().toString()); });
    }
    v->addLayout(g);
    word_ = new QLabel;
    word_->setStyleSheet("font-size:20px;font-weight:bold");
    word_->setWordWrap(true);
    v->addWidget(word_);
    more_ = new QLabel;
    more_->setWordWrap(true);
    v->addWidget(more_);
    capWarn_ = new QLabel(tr("These two were recorded with different or unknown filter capacitors. The filter then sounds different even with the same chip, so everything that uses the filter is left out."));
    capWarn_->setObjectName("notice");
    capWarn_->setWordWrap(true);
    v->addWidget(capWarn_);
    v->addWidget(new QLabel("<b>" + tr("What you should hear") + "</b>"));
    hear_ = new QListWidget;
    hear_->setWordWrap(true);
    hear_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    hear_->setFixedHeight(112);
    v->addWidget(hear_);
    connect(hear_, &QListWidget::itemClicked, this, [this](QListWidgetItem *i) { if (i->data(Qt::UserRole).isValid()) { choose(i->data(Qt::UserRole).toInt(), i->data(Qt::UserRole + 1).toInt()); play(0); } });
    auto *h = new QHBoxLayout;
    play_[0] = new QPushButton(tr("Hear A"));
    play_[1] = new QPushButton(tr("Hear B"));
    stop_ = new QPushButton(tr("Stop"));
    for (int i = 0; i < 2; i++) { play_[i]->setCheckable(true); h->addWidget(play_[i]); connect(play_[i], &QPushButton::clicked, this, [this, i] { play(i); }); }
    play_[0]->setToolTip(tr("While one chip plays, the other button goes on at the same place"));
    play_[1]->setToolTip(play_[0]->toolTip());
    h->addWidget(stop_);
    connect(stop_, &QPushButton::clicked, this, &SidBox::stopSound);
    part_ = new QComboBox;
    part_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    part_->setMinimumContentsLength(12);
    h->addWidget(part_, 1);
    connect(part_, &QComboBox::activated, this, [this](int i) { choose(test_, i - 1); });
    time_ = new QLabel;
    h->addWidget(time_);
    v->addLayout(h);
    match_ = new QCheckBox(tr("Play both equally loud"));
    match_->setChecked(true);
    v->addWidget(match_);
    connect(match_, &QCheckBox::toggled, this, &SidBox::stopSound);
    sounds_ = new QTableWidget(int(SidRun::run().tests.size()), 3);
    sounds_->setHorizontalHeaderLabels({tr("Sound"), tr("Difference"), ""});
    for (int i = 0; i < sounds_->rowCount(); i++) {
        for (int c = 0; c < 3; c++) sounds_->setItem(i, c, new QTableWidgetItem);
        sounds_->item(i, 0)->setText(SidRun::run().tests[i].name);
        sounds_->item(i, 0)->setToolTip(SidRun::run().tests[i].hear);
    }
    connect(sounds_, &QTableWidget::cellClicked, this, [this](int r, int) { choose(r, -1); });
    v->addWidget(sounds_);
    chartText_ = new QLabel;
    chartText_->setWordWrap(true);
    v->addWidget(chartText_);
    chart_ = new SidChart;
    v->addWidget(chart_);
    v->addWidget(new QLabel("<b>" + tr("Measurements") + "</b>"));
    numbers_ = new QTableWidget(0, 3);
    numbers_->setHorizontalHeaderLabels({"", "A", "B"});
    v->addWidget(numbers_);
    for (auto *t : {sounds_, numbers_}) {
        t->verticalHeader()->hide();
        t->verticalHeader()->setDefaultSectionSize(24);
        t->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
        t->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        t->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
        t->setEditTriggers(QAbstractItemView::NoEditTriggers);
        t->setSelectionBehavior(QAbstractItemView::SelectRows);
        t->setSelectionMode(QAbstractItemView::SingleSelection);
        t->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    }
    numbers_->setSelectionMode(QAbstractItemView::NoSelection);
    sounds_->setFixedHeight(sounds_->rowCount() * 24 + 30);
    auto *how = new QLabel(tr("Both recordings are split into 36 bands like the ear's own and compared moment by moment. Under 1.5 dB is called hard to hear, under 3 slight, under 6 clear. These limits are a starting guess. The demo chips are simulated and say nothing about any real chip."));
    how->setObjectName("muted");
    how->setWordWrap(true);
    v->addWidget(how);
    v->addStretch(1);
}

void SidBox::buildChips(QWidget *w)
{
    auto *v = new QVBoxLayout(w);
    auto *t = new QLabel(tr("Every chip plays the same 33 second list of sounds. Record a chip with the test on the first tab, or bring in a WAV recording that was made elsewhere with the same list."));
    t->setWordWrap(true);
    v->addWidget(t);
    list_ = new QTableWidget(0, 9);
    list_->setHorizontalHeaderLabels({tr("Name"), tr("Type"), tr("Marking"), tr("Date code"), tr("Dead voices"), tr("Filter half way up"), tr("Drums"), tr("Hiss"), tr("Against chip A")});
    list_->verticalHeader()->hide();
    list_->verticalHeader()->setDefaultSectionSize(24);
    list_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    list_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    list_->setSelectionBehavior(QAbstractItemView::SelectRows);
    list_->setSelectionMode(QAbstractItemView::SingleSelection);
    list_->setMinimumHeight(260);
    v->addWidget(list_, 1);
    none_ = new QLabel(tr("No chips yet."));
    v->addWidget(none_);
    auto *h = new QHBoxLayout, *h2 = new QHBoxLayout;
    const auto button = [this](QHBoxLayout *to, const QString &text, auto fn) { auto *b = new QPushButton(text); to->addWidget(b); connect(b, &QPushButton::clicked, this, fn); return b; };
    button(h, tr("Import a recording..."), [this] {
        const QString f = QFileDialog::getOpenFileName(this, tr("Import a recording"), {}, tr("WAV recording or backup of SID chip compare (*.wav *.json)"));
        QString err;
        if (!f.isEmpty() && !importFile(f, &err) && !err.isEmpty()) QMessageBox::warning(this, tr("Import a recording"), err);
    });
    edit_ = button(h, tr("Edit..."), [this] {
        const auto p = picked();
        if (!p) return;
        SidChip c = *p;
        QString err;
        if ((ask ? ask(c) : edit(c, false)) && !cat_->change(c, &err)) QMessageBox::warning(this, tr("Edit chip"), err);
    });
    delete_ = button(h, tr("Delete..."), [this] {
        const auto p = picked();
        if (!p || QMessageBox::question(this, tr("Delete chip"), tr("Delete %1 and its recording?").arg(p->name), QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
        QString err;
        if (!cat_->remove(p->id, &err)) QMessageBox::warning(this, tr("Delete chip"), err);
    });
    h->addStretch(1);
    v->addLayout(h);
    const auto store = [this](const QString &title, const QString &name, const QString &kind, const QByteArray &data) {
        const QString f = QFileDialog::getSaveFileName(this, title, name, kind);
        if (f.isEmpty()) return;
        QSaveFile s(f);
        if (!s.open(QIODevice::WriteOnly) || s.write(data) != data.size() || !s.commit()) QMessageBox::warning(this, title, s.errorString());
    };
    wav_ = button(h2, tr("Save as WAV..."), [this, store] {
        const auto p = picked();
        if (p && p->ready) store(tr("Save as WAV"), QString(p->name).remove(QRegularExpression("[^\\w -]")) + ".wav", tr("WAV recording (*.wav)"), SidRun::wav(p->pcm, 0, p->pcm.size()));
    });
    button(h2, tr("Save the register list..."), [store] { store(tr("Save the register list"), "sid-test-run.csv", tr("Table (*.csv)"), SidRun::csv()); })->setToolTip(tr("Timed writes to the SID's registers for a PAL clock, to play the test run on a C64 or another tester"));
    h2->addStretch(1);
    v->addLayout(h2);
    demos_ = new QCheckBox(tr("Show the six simulated demo chips"));
    demos_->setChecked(cat_->demosShown());
    v->addWidget(demos_);
    connect(demos_, &QCheckBox::toggled, cat_, &SidCatalog::showDemos);
    connect(list_, &QTableWidget::itemSelectionChanged, this, [this] { const auto p = picked(); edit_->setEnabled(p && !p->demo); delete_->setEnabled(p && !p->demo); wav_->setEnabled(p && p->ready); });
}

std::shared_ptr<SidChip> SidBox::picked() const { const auto l = list_->selectedItems(); return l.isEmpty() ? nullptr : cat_->find(list_->item(l[0]->row(), 0)->data(Qt::UserRole).toString()); }

void SidBox::fill()
{
    const QString was[2] = {chip_[0]->currentData().toString(), chip_[1]->currentData().toString()};
    const auto p = picked();
    filling_ = true;
    for (int i = 0; i < 2; i++) {
        chip_[i]->clear();
        for (const auto &c : cat_->chips()) chip_[i]->addItem(c->name, c->id);
        const int at = chip_[i]->findData(was[i]);
        chip_[i]->setCurrentIndex(at >= 0 ? at : std::min(i, chip_[i]->count() - 1));
    }
    filling_ = false;
    refresh();
    if (p) for (int r = 0; r < list_->rowCount(); r++) if (list_->item(r, 0)->data(Qt::UserRole).toString() == p->id) list_->selectRow(r);
}

void SidBox::compare(const QString &a, const QString &b)
{
    filling_ = true;
    chip_[0]->setCurrentIndex(chip_[0]->findData(a));
    chip_[1]->setCurrentIndex(chip_[1]->findData(b));
    filling_ = false;
    refresh();
}

QString SidBox::summary() const
{
    QString t = word_->text() + "\n" + more_->text() + "\n";
    for (int i = 0; i < hear_->count(); i++) t += hear_->item(i)->text() + "\n";
    return t;
}

void SidBox::refresh()
{
    stopSound();
    const auto a = cat_->find(chip_[0]->currentData().toString()), b = cat_->find(chip_[1]->currentData().toString());
    have_ = a && b && a->ready && b->ready;
    filter_ = !a || !b || SidCatalog::sameFilter(*a, *b);
    capWarn_->setVisible(have_ && !filter_ && a != b);
    if (a == b) filter_ = true;
    hear_->clear();
    numbers_->setRowCount(0);
    for (auto *q : {static_cast<QWidget *>(play_[0]), static_cast<QWidget *>(play_[1]), static_cast<QWidget *>(part_), static_cast<QWidget *>(match_), static_cast<QWidget *>(sounds_)}) q->setEnabled(have_);
    if (have_) {
        diff_ = SidRun::compare(a->an, b->an, filter_);
        const double s = diff_.overall;
        word_->setText(a == b ? tr("Same chip") : s < 1.5 ? tr("Hard to tell apart") : s < 3 ? tr("Slightly different") : s < 6 ? tr("Clearly different") : tr("Obviously different"));
        more_->setText(a == b ? tr("Choose another chip to compare.") : diff_.score[size_t(diff_.top)] < 1.5 ? tr("No sound stands out.") : tr("Most of all in: %1").arg(SidRun::run().tests[diff_.top].name));
        const auto f = a == b ? QVector<SidRun::Finding>() : SidRun::findings(a->an, b->an, diff_, filter_);
        for (const auto &x : f) { auto *i = new QListWidgetItem(QString::fromUtf8("\xE2\x96\xB6 ") + x.text, hear_); i->setData(Qt::UserRole, x.test); i->setData(Qt::UserRole + 1, x.part); i->setToolTip(tr("Click to hear it")); }
        if (f.isEmpty() && a != b) new QListWidgetItem(tr("Nothing stands out."), hear_);
        const auto &m = a->an.m, &n = b->an.m;
        const auto row = [this](const QString &t, const QString &x, const QString &y) { const int r = numbers_->rowCount(); numbers_->insertRow(r); int c = 0; for (const auto &s : {t, x, y}) numbers_->setItem(r, c++, new QTableWidgetItem(s)); };
        const auto voices = [](const SidRun::Measured &q) { const auto d = SidRun::dead(q); return d.isEmpty() ? tr("None") : d.join(", "); };
        row(tr("Dead voices"), voices(m), voices(n));
        for (const auto &[t, reg] : {std::pair{tr("Filter one quarter up"), 512}, {tr("Filter half way up"), 1024}, {tr("Filter fully open"), 2047}}) row(t, hzText(cutAt(m, reg)), hzText(cutAt(n, reg)));
        row(tr("Resonance peak"), dbText(m.res), dbText(n.res));
        const auto &parts = SidRun::run().tests[SidRun::test("combined")].parts;
        for (int i = 0; i < 4; i++) row(parts[i].label, dbText(m.comb[size_t(i)]), dbText(n.comb[size_t(i)]));
        row(tr("Sampled drums"), dbText(m.digi), dbText(n.digi));
        row(tr("Hiss"), dbText(m.hiss), dbText(n.hiss));
        row(tr("Recorded level"), dbText(m.saw), dbText(n.saw));
    } else {
        word_->setText(cat_->busy() ? tr("Preparing...") : tr("No chips yet"));
        more_->setText(cat_->busy() ? QString() : tr("Record a chip on the first tab, or import a recording under My chips."));
    }
    numbers_->setFixedHeight(numbers_->rowCount() * 24 + 30);
    for (int i = 0; i < sounds_->rowCount(); i++) {
        const double s = have_ ? diff_.score[size_t(i)] : 0;
        sounds_->item(i, 1)->setText(have_ ? SidRun::word(s) : QString());
        sounds_->item(i, 2)->setText(have_ && s >= 0 ? dbText(s) : QString());
        const QColor c = s < 1.5 ? QColor(0x8A, 0x90, 0x99) : s < 3 ? QColor(0xC9, 0xCE, 0xD6) : s < 6 ? QColor(0xFF, 0xC9, 0x4D) : QColor(0xFF, 0x7A, 0x6B);
        sounds_->item(i, 1)->setForeground(c);
        sounds_->item(i, 2)->setForeground(c);
    }
    if (have_ && a != b) choose(diff_.top, -1); else choose(test_, sel_);
    list_->setRowCount(0);
    for (const auto &c : cat_->chips()) {
        const int r = list_->rowCount();
        list_->insertRow(r);
        const auto &m = c->an.m;
        const bool same = a && SidCatalog::sameFilter(*a, *c);
        const QString against = c == a ? tr("this is A") : c->ready && a && a->ready ? dbText(SidRun::compare(a->an, c->an, same).overall) + (same ? QString() : " " + tr("without filter")) : QString();
        int k = 0;
        for (const QString &t : {c->name, c->type, c->marking, c->date, !c->ready ? tr("Preparing...") : SidRun::dead(m).isEmpty() ? tr("None") : SidRun::dead(m).join(", "), c->ready ? hzText(cutAt(m, 1024)) : QString(), c->ready ? dbText(m.digi) : QString(), c->ready ? dbText(m.hiss) : QString(), against}) list_->setItem(r, k++, new QTableWidgetItem(t));
        list_->item(r, 0)->setData(Qt::UserRole, c->id);
        if (!c->notes.isEmpty()) list_->item(r, 0)->setToolTip(c->notes);
    }
    none_->setVisible(cat_->chips().empty());
    for (auto *x : {edit_, delete_, wav_}) x->setEnabled(false);
}

void SidBox::choose(int test, int part)
{
    stopSound();
    test_ = test;
    const auto &t = SidRun::run().tests[test];
    sel_ = part < t.parts.size() ? part : -1;
    part_->clear();
    part_->addItem(t.parts.size() > 1 ? tr("%1, whole sound").arg(t.name) : t.name);
    if (t.parts.size() > 1) for (const auto &p : t.parts) part_->addItem(p.label);
    part_->setCurrentIndex(t.parts.size() > 1 ? sel_ + 1 : 0);
    if (t.parts.size() == 1) sel_ = -1;
    sounds_->selectRow(test);
    draw();
}

void SidBox::draw()
{
    const auto a = cat_->find(chip_[0]->currentData().toString()), b = cat_->find(chip_[1]->currentData().toString());
    if (!have_ || !a || !b) { chart_->set({}, {}, {}, {}); chartText_->clear(); return; }
    const auto &t = SidRun::run().tests[test_];
    const QByteArray id = t.id;
    const int pick = std::max(0, sel_);
    const auto &p = t.parts[pick];
    const double gain = diff_.gain;
    QVector<QPointF> l[2];
    SidChart::Axis x, y;
    QString title;
    if (id == "sweep") {
        title = tr("<b>Filter opening.</b> The highest pitch each filter setting lets through. Higher is brighter.");
        for (const auto &c : a->an.m.cut) l[0] << QPointF(c.reg, c.hz);
        for (const auto &c : b->an.m.cut) l[1] << QPointF(c.reg, c.hz);
        x = {0, 2047, false, {{0, "0"}, {512, "512"}, {1024, "1024"}, {1536, "1536"}, {2047, "2047"}}};
        y = {80, 20000, true, {{100, "100 Hz"}, {1000, "1 kHz"}, {10000, "10 kHz"}}};
    } else if ((id == "voices" || id == "waves" || id == "combined") && !(id == "waves" && pick == 3)) {
        title = tr("<b>Wave shape: %1.</b> Three cycles from the middle of the note.").arg(p.label);
        const int n = int(std::floor(3 * SidRun::Rate / 220.0 + .5)), i0 = int((p.t0 + p.t1) / 2 * SidRun::Rate);
        double best = -1e99, top = .02;
        int o = 0;
        for (int k = -201; k <= 201; k++) { double q = 0; for (int i = 0; i < n; i += 2) q += double(a->pcm[size_t(i0 + i)]) * b->pcm[size_t(i0 + i + k)]; if (q > best) { best = q; o = k; } }
        for (int i = 0; i < n; i++) {
            const double ms = i * 1000.0 / SidRun::Rate, va = a->pcm[size_t(i0 + i)] / 32767.0, vb = b->pcm[size_t(i0 + i + o)] / 32767.0 * std::pow(10, gain / 20);
            l[0] << QPointF(ms, va);
            l[1] << QPointF(ms, vb);
            top = std::max({top, std::abs(va), std::abs(vb)});
        }
        x = {0, n * 1000.0 / SidRun::Rate, false, {{0, "0"}, {4, "4 ms"}, {8, "8 ms"}, {12, "12 ms"}}};
        y = {-top * 1.1, top * 1.1, false, {{0, "0"}}};
    } else {
        title = tr("<b>Tone balance.</b> Average level at each pitch, as the ear weighs it.");
        const int f0 = SidRun::frameAt(sel_ < 0 ? t.t0 : p.t0) + 2, f1 = std::min({a->an.frames, b->an.frames, SidRun::frameAt(sel_ < 0 ? t.t1 : p.t1) - 2});
        double top = -200;
        for (int i = 0; i < 2; i++) for (int k = 0; k < SidRun::Bands; k++) {
            double q = 0;
            for (int f = f0; f < f1; f++) q += std::pow(10, (i ? b : a)->an.lev[size_t(f) * SidRun::Bands + size_t(k)] / 10);
            l[i] << QPointF(SidRun::bandHz(k), 10 * std::log10(q / std::max(1, f1 - f0) + 1e-12) + (i ? gain : 0));
            top = std::max(top, l[i].last().y());
        }
        top = std::ceil(top / 10) * 10;
        for (auto &s : l) for (auto &q : s) q.setY(std::max(q.y(), top - 60));
        x = {45, 15000, true, {{100, "100 Hz"}, {1000, "1 kHz"}, {10000, "10 kHz"}}};
        y = {top - 60, top, false, {{top - 60, dbText(top - 60)}, {top - 40, dbText(top - 40)}, {top - 20, dbText(top - 20)}, {top, dbText(top)}}};
    }
    chart_->set(l[0], l[1], x, y);
    chartText_->setText(title + QString("<br><span style='color:%1'><b>A</b> %2</span> &nbsp; <span style='color:%3'><b>B</b> %4</span>").arg(kA.name(), a->name.toHtmlEscaped(), kB.name(), b->name.toHtmlEscaped()));
}

// ================================================================ listening
void SidBox::stopSound()
{
    tick_.stop();
    side_ = -1;
    offset_ = 0;
#ifdef Q_OS_WIN
    if (!sound_.isEmpty()) PlaySoundW(nullptr, nullptr, 0);
#endif
    if (player_) { player_->disconnect(this); player_->kill(); player_->waitForFinished(500); player_->deleteLater(); player_ = nullptr; }
    sound_.clear();
    for (auto *b : play_) b->setChecked(false);
    stop_->setEnabled(false);
    time_->clear();
}

void SidBox::play(int side)
{
    const auto c = cat_->find(chip_[side]->currentData().toString());
    const double at = side_ >= 0 ? offset_ + since_.elapsed() / 1000.0 : 0;   // the other chip goes on at the same place
    const bool again = side == side_;
    stopSound();
    if (!have_ || !c) return;
    const auto &t = SidRun::run().tests[test_];
    const double t0 = sel_ < 0 ? t.t0 : t.parts[sel_].t0, t1 = sel_ < 0 ? t.t1 : t.parts[sel_].t1;
    offset_ = again || at > t1 - t0 - .1 ? 0 : at;
    const double g = !match_->isChecked() ? 1 : std::min(1.0, std::pow(10, (side ? diff_.gain : -diff_.gain) / 20));   // the louder one is turned down, so nothing clips
    sound_ = SidRun::wav(c->pcm, size_t((t0 + offset_) * SidRun::Rate), size_t((t1 - t0 - offset_) * SidRun::Rate), g);
#ifdef Q_OS_WIN
    if (!PlaySoundW(reinterpret_cast<LPCWSTR>(sound_.constData()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT)) { stopSound(); time_->setText(tr("Windows can't play sound.")); return; }
#else
    QString prog;
    for (const char *p : {"pw-play", "paplay", "aplay"}) if (prog = QStandardPaths::findExecutable(p); !prog.isEmpty()) break;
    if (prog.isEmpty()) { stopSound(); time_->setText(tr("No program for playing sound found (aplay).")); return; }
    player_ = new QProcess(this);
    player_->start(prog, prog.endsWith("aplay") && !prog.endsWith("paplay") ? QStringList{"-q", "-"} : prog.endsWith("pw-play") ? QStringList{"-"} : QStringList{});
    player_->write(sound_);
    player_->closeWriteChannel();
#endif
    side_ = side;
    since_.start();
    tick_.start();
    play_[side]->setChecked(true);
    stop_->setEnabled(true);
}

// ================================================================ new chips
bool SidBox::edit(SidChip &c, bool fresh)
{
    QDialog d(this);
    d.setWindowTitle(fresh ? tr("Save the recorded chip") : tr("Edit chip"));
    auto *f = new QFormLayout(&d);
    auto *name = new QLineEdit(c.name), *marking = new QLineEdit(c.marking), *date = new QLineEdit(c.date);
    name->setMaxLength(60); marking->setMaxLength(30); date->setMaxLength(12);
    auto *type = new QComboBox, *caps = new QComboBox;
    type->addItems({"6581", "8580", "6582", tr("Clone or other")});
    if (type->findText(c.type) < 0) type->addItem(c.type);
    type->setCurrentText(c.type);
    for (const auto &[t, k] : {std::pair{tr("470 pF"), "470p"}, {tr("22 nF"), "22n"}, {tr("As in the C64 for this type"), "c64"}, {tr("Not known"), "?"}}) caps->addItem(t, k);
    caps->setCurrentIndex(caps->findData(c.caps) < 0 ? caps->count() - 1 : caps->findData(c.caps));
    auto *notes = new QPlainTextEdit(c.notes);
    notes->setMaximumHeight(80);
    f->addRow(tr("Name"), name);
    f->addRow(tr("Type"), type);
    f->addRow(tr("Marking"), marking);
    f->addRow(tr("Date code"), date);
    f->addRow(tr("Filter capacitors"), caps);
    f->addRow(tr("Notes"), notes);
    auto *b = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    f->addRow(b);
    connect(b, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    connect(b, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    const auto ok = [&] { b->button(QDialogButtonBox::Save)->setEnabled(!name->text().trimmed().isEmpty()); };
    connect(name, &QLineEdit::textChanged, &d, ok);
    ok();
    if (d.exec() != QDialog::Accepted) return false;
    c.name = name->text().trimmed(); c.type = type->currentText(); c.marking = marking->text().trimmed(); c.date = date->text().trimmed(); c.caps = caps->currentData().toString(); c.notes = notes->toPlainText().left(2000);
    return true;
}

void SidBox::save(SidChip c, const std::vector<float> &pcm)
{
    if (!(ask ? ask(c) : edit(c, true))) return;
    QString err;
    const QString id = cat_->add(c, pcm, &err);
    if (id.isEmpty()) { QMessageBox::warning(this, tr("Save the recorded chip"), err); return; }
    const QString a = chip_[0]->currentData().toString() == id ? chip_[1]->currentData().toString() : chip_[0]->currentData().toString();
    showTab(1);
    compare(a, id);
}

bool SidBox::importFile(const QString &path, QString *err)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) { *err = f.errorString(); return false; }
    if (f.size() > 2000000000) { *err = tr("That file is too large."); return false; }
    const QByteArray data = f.readAll();
    if (path.endsWith(".json", Qt::CaseInsensitive)) return cat_->importBackup(data, err) > 0 && err->isEmpty();
    std::vector<float> x;
    int rate = 0;
    if (!SidRun::readWav(data, &x, &rate, err)) return false;
    const auto r = SidRun::align(SidRun::resample(x, rate));
    if (!r.error.isEmpty()) { *err = r.error; return false; }
    if (r.clipped) QMessageBox::information(this, tr("Import a recording"), tr("The recording is clipped, it was made too loud. Record it again at a lower level for a fair comparison."));
    SidChip c;
    c.name = QFileInfo(path).completeBaseName().left(60);
    c.type = "6581";
    c.caps = "?";
    save(c, r.pcm);
    return true;
}
