#include "diskpanels.h"
#include "softlib.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QRadioButton>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace {
struct Own { const char *file, *name, *note; };       // comes with the app
const Own kOwn[] = {
    {"BRDISK.COM", QT_TRANSLATE_NOOP("SoftLib", "BRDISK: disk check"), QT_TRANSLATE_NOOP("SoftLib", "Looks for the card's hard disk driver and reads from every hard disk. BRDISK A reads a whole floppy. Never writes.")},
    {"TESTBUS.COM", QT_TRANSLATE_NOOP("SoftLib", "TESTBUS: POST codes, COM1, memory"), QT_TRANSLATE_NOOP("SoftLib", "Sends POST codes A0 to AF, writes to COM1 and tests 16 KB of memory. For the Test loop panel.")},
    {"BUSWALK.COM", QT_TRANSLATE_NOOP("SoftLib", "BUSWALK: address and data lines"), QT_TRANSLATE_NOOP("SoftLib", "Uses data lines 0 to 7 and address lines 0 to 19 one by one. Look at them in Fast capture.")},
    {"IRQWALK.COM", QT_TRANSLATE_NOOP("SoftLib", "IRQWALK: interrupt lines"), QT_TRANSLATE_NOOP("SoftLib", "Raises IRQ 3, 4, 5 and 7 one after the other through the PC's serial and printer ports.")},
    {"BEEPS.COM", QT_TRANSLATE_NOOP("SoftLib", "BEEPS: speaker"), QT_TRANSLATE_NOOP("SoftLib", "Three tones: 440, 1000 and 2000 Hz.")},
    {"SBTEST.COM", QT_TRANSLATE_NOOP("SoftLib", "SBTEST: Sound Blaster 16"), QT_TRANSLATE_NOOP("SoftLib", "Tests interrupts, DMA and the sound of a Sound Blaster 16 with a cable from LINE OUT to LINE IN.")},
    {"HDDROM.BIN", QT_TRANSLATE_NOOP("SoftLib", "Driver of the card's hard disk"), QT_TRANSLATE_NOOP("SoftLib", "Already in the card and starts by itself, so DOS needs nothing from a disk.")}};

bool isImage(const QString &f)
{
    static const QStringList x{"img", "ima", "vfd", "flp", "dsk"};
    uint32_t n; int c, h, t;
    return x.contains(QFileInfo(f).suffix().toLower()) && (DiskServer::floppySize(QFileInfo(f).size()) || HddServer::sizeOf(f, &n, &c, &h, &t));
}
bool isDos(const QString &f) { const QString n = QFileInfo(f).fileName().toUpper(); return n == "KERNEL.SYS" || n == "COMMAND.COM"; }

bool copyTree(const QString &from, const QString &to)
{
    const QFileInfo i(from);
    if (i.isSymLink()) return true;
    if (!i.isDir()) return QFile::copy(from, to) && QFile::setPermissions(to, QFile::permissions(to) | QFile::WriteUser);
    if (!QDir().mkpath(to)) return false;
    for (const auto &x : QDir(from).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden)) if (!copyTree(x.filePath(), to + "/" + x.fileName())) return false;
    return true;
}

qint64 sizeOf(const QString &f)
{
    if (!QFileInfo(f).isDir()) return QFileInfo(f).size();
    qint64 n = 0;
    for (QDirIterator i(f, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories); i.hasNext();) { i.next(); n += i.fileInfo().size(); }
    return n;
}

QString sizeText(qint64 n) { return n < 10240 ? SoftLib::tr("%L1 bytes").arg(n) : n < 10 << 20 ? SoftLib::tr("%L1 KB").arg((n + 1023) / 1024) : SoftLib::tr("%L1 MB").arg((n + (1 << 20) - 1) >> 20); }
}

QString SoftLib::folder() { return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/test-software"; }
QString SoftLib::disks() { return QStandardPaths::isTestModeEnabled() || QCoreApplication::applicationName().endsWith("-test") ? folder() + "/disks" : QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/BUSRANGER test disks"; }

SoftLib::SoftLib(FloppyPanel *f, HddPanel *h, QWidget *parent) : QWidget(parent), floppy_(f), hdd_(h)
{
    setAcceptDrops(true);
    auto *v = new QVBoxLayout(this);
    auto *hint = new QLabel(tr("Programs, drivers and disk images for testing. Tick what the test PC needs, then put it on the card's floppy or hard disk. Add your own with the button, or drop files here."));
    hint->setObjectName("muted");
    hint->setWordWrap(true);
    v->addWidget(hint);
    list_ = new QTreeWidget;
    list_->setRootIsDecorated(false);
    list_->setHeaderLabels({tr("Name"), tr("What it does"), tr("Kind"), tr("Size")});
    list_->setWordWrap(true);
    list_->setMinimumHeight(230);
    list_->header()->setStretchLastSection(false);
    list_->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    list_->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    list_->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    list_->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    v->addWidget(list_, 1);
    note_ = new QLabel;                               // the chosen line in full, the column may be narrow
    note_->setObjectName("muted");
    note_->setWordWrap(true);
    v->addWidget(note_);
    auto *b = new QHBoxLayout;
    auto *addF = new QPushButton(tr("Add files...")), *addD = new QPushButton(tr("Add a folder..."));
    addF->setToolTip(tr("A copy is kept in the app. Unpack ZIP files first."));
    text_ = new QPushButton(tr("Describe..."));
    del_ = new QPushButton(tr("Remove"));
    save_ = new QPushButton(tr("Save a copy..."));
    connect(addF, &QPushButton::clicked, this, [this] { addAndTell(QFileDialog::getOpenFileNames(this, tr("Add to the test software"), QSettings().value("disks/folder").toString())); });
    connect(addD, &QPushButton::clicked, this, [this] { const QString d = QFileDialog::getExistingDirectory(this, tr("Add to the test software"), QSettings().value("disks/folder").toString()); if (!d.isEmpty()) addAndTell({d}); });
    connect(del_, &QPushButton::clicked, this, [this] {
        const Item *i = current();
        if (i && i->own && QMessageBox::question(this, tr("Remove"), tr("Remove %1 from the library? Its copy is deleted. The files you added it from stay.").arg(i->name)) == QMessageBox::Yes) remove(QString(i->id));
    });
    connect(text_, &QPushButton::clicked, this, [this] {
        const Item *i = current();
        if (!i || !i->own) return;
        const QString id = i->id;
        QDialog d(this);
        d.setWindowTitle(tr("Describe"));
        auto *g = new QFormLayout(&d);
        auto *n = new QLineEdit(i->name), *t = new QLineEdit(i->note);
        t->setMinimumWidth(380);
        g->addRow(tr("Name"), n);
        g->addRow(tr("What it does"), t);
        auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept);
        connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
        g->addRow(bb);
        if (d.exec() == QDialog::Accepted) describe(id, n->text().trimmed(), t->text().trimmed());
    });
    connect(save_, &QPushButton::clicked, this, [this] {
        const Item *i = current();
        if (!i || i->files.isEmpty()) return;
        const QString to = QFileDialog::getExistingDirectory(this, tr("Save a copy in"), QSettings().value("disks/folder").toString());
        if (to.isEmpty()) return;
        for (const QString &x : i->files) {
            const QString t = to + "/" + QFileInfo(x).fileName();
            if (QFileInfo::exists(t)) { say(tr("Not saved: %1 is there already.").arg(QDir::toNativeSeparators(t)), true); return; }
            if (!copyTree(x, t)) { say(tr("Not saved: %1").arg(QDir::toNativeSeparators(t)), true); return; }
        }
        say(tr("Saved in %1").arg(QDir::toNativeSeparators(to)), false);
    });
    for (auto *x : {addF, addD}) b->addWidget(x);
    b->addStretch(1);
    v->addLayout(b);
    auto *b2 = new QHBoxLayout;
    for (auto *x : {text_, save_, del_}) b2->addWidget(x);
    b2->addStretch(1);
    v->addLayout(b2);

    auto *box = new QGroupBox(tr("For the test PC"));
    auto *g = new QVBoxLayout(box);
    auto *r = new QHBoxLayout;
    toFloppy_ = new QRadioButton(tr("Floppy, drive A"));
    toHard_ = new QRadioButton(tr("Hard disk"));
    toFloppy_->setChecked(true);
    size_ = new QComboBox;
    size_->addItem(tr("Smallest that fits"), 0);
    size_->addItem(tr("360 KB, 5.25 inch"), 360);
    size_->addItem(tr("720 KB, 3.5 inch"), 720);
    size_->addItem(tr("1.2 MB, 5.25 inch"), 1200);
    size_->addItem(tr("1.44 MB, 3.5 inch"), 1440);
    size_->setToolTip(tr("Choose the kind of drive A that is set in the test PC's BIOS setup"));
    r->addWidget(toFloppy_);
    r->addWidget(size_);
    r->addSpacing(16);
    r->addWidget(toHard_);
    r->addStretch(1);
    g->addLayout(r);
    start_ = new QCheckBox(tr("The PC starts from this disk (FreeDOS)"));
    g->addWidget(start_);
    what_ = new QLabel;
    what_->setWordWrap(true);
    g->addWidget(what_);
    auto *k = new QHBoxLayout;
    give_ = new QPushButton(tr("Make the disk and put it in"));
    give_->setObjectName("primary");
    auto *open = new QPushButton(tr("Open the folder of made disks"));
    connect(open, &QPushButton::clicked, this, [] { QDir().mkpath(disks()); QDesktopServices::openUrl(QUrl::fromLocalFile(disks())); });
    connect(give_, &QPushButton::clicked, this, [this] { QString e; if (!give(&e)) say(e, true); });
    k->addWidget(give_);
    k->addWidget(open);
    k->addStretch(1);
    g->addLayout(k);
    v->addWidget(box);
    msg_ = new QLabel;
    msg_->setWordWrap(true);
    v->addWidget(msg_);
    connect(list_, &QTreeWidget::itemChanged, this, [this] { if (!busy_) refresh(); });
    connect(list_, &QTreeWidget::currentItemChanged, this, [this] { if (!busy_) refresh(); });
    connect(toFloppy_, &QRadioButton::toggled, this, &SoftLib::refresh);
    load();
}

void SoftLib::say(const QString &t, bool bad) { msg_->setText(QString("<span style='color:%1'>%2</span>").arg(bad ? "#FF7A6B" : "#4CC36A", t.toHtmlEscaped())); }
bool SoftLib::hasDos() const
{
    const Item *i = item("freedos");
    int n = 0;
    if (i) for (const QString &f : i->files) n += isDos(f);
    return n == 2;
}
const SoftLib::Item *SoftLib::item(const QString &id) const { for (const auto &i : items_) if (i.id == id) return &i; return nullptr; }
const SoftLib::Item *SoftLib::current() const { return list_->currentItem() ? item(list_->currentItem()->data(0, Qt::UserRole).toString()) : nullptr; }

// ---- the user's part: one folder for each entry, names and notes in library.json
void SoftLib::load()
{
    items_.clear();
    for (const auto &o : kOwn) {
        const QString f = QString(":/library/") + o.file;
        const bool there = QFile::exists(f), bin = f.endsWith(".BIN");
        if (there || bin) items_ << Item{o.file, tr(o.name), tr(o.note) + (bin && there ? ' ' + tr("This is a copy to keep or look at.") : QString()), bin ? Driver : Program, there ? QStringList{f} : QStringList(), there ? QFileInfo(f).size() : 0, false};
    }
    QFile j(folder() + "/library.json");
    const QJsonArray a = j.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(j.readAll()).array() : QJsonArray();
    for (const auto &x : a) {
        const QJsonObject o = x.toObject();
        const QString id = o["id"].toString();
        if (id.isEmpty() || id.contains('/') || id.contains('\\') || id.startsWith('.')) continue;
        Item i{id, o["name"].toString(), o["note"].toString(), Kind(std::clamp(o["kind"].toInt(), 0, int(Files))), {}, 0, true};
        for (const auto &f : QDir(folder() + "/" + id).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden)) { i.files << f.filePath(); i.size += sizeOf(f.filePath()); }
        if (!i.files.isEmpty()) items_ << i;
    }
    fill();
}

void SoftLib::save() const
{
    QJsonArray a;
    for (const auto &i : items_) if (i.own) a << QJsonObject{{"id", i.id}, {"name", i.name}, {"note", i.note}, {"kind", int(i.kind)}};
    QDir().mkpath(folder());
    QSaveFile f(folder() + "/library.json");
    if (f.open(QIODevice::WriteOnly)) { f.write(QJsonDocument(a).toJson()); f.commit(); }
}

void SoftLib::fill()
{
    const QStringList on = ticked();
    const QString cur = list_->currentItem() ? list_->currentItem()->data(0, Qt::UserRole).toString() : QString();
    const QString kinds[] = {tr("program"), tr("driver"), tr("disk image"), "DOS", tr("folder")};
    busy_ = true;
    list_->clear();
    for (const auto &i : items_) {
        auto *t = new QTreeWidgetItem(list_, {i.name, i.note, kinds[i.kind], i.files.isEmpty() ? QString() : sizeText(i.size)});
        t->setData(0, Qt::UserRole, i.id);
        t->setToolTip(0, i.own ? tr("Added by you") : tr("Comes with the app"));
        t->setToolTip(1, i.note);
        t->setTextAlignment(3, Qt::AlignRight | Qt::AlignVCenter);
        if (i.files.isEmpty() || i.kind == Dos) t->setFlags(t->flags() & ~Qt::ItemIsUserCheckable);
        else t->setCheckState(0, on.contains(i.id) ? Qt::Checked : Qt::Unchecked);
        if (i.id == cur) list_->setCurrentItem(t);
    }
    busy_ = false;
    refresh();
}

QStringList SoftLib::ticked() const
{
    QStringList l;
    for (int i = 0; i < list_->topLevelItemCount(); i++) if (auto *t = list_->topLevelItem(i); t->checkState(0) == Qt::Checked) l << t->data(0, Qt::UserRole).toString();
    return l;
}

void SoftLib::tick(const QStringList &ids)
{
    busy_ = true;
    for (int i = 0; i < list_->topLevelItemCount(); i++) if (auto *t = list_->topLevelItem(i); t->flags() & Qt::ItemIsUserCheckable) t->setCheckState(0, ids.contains(t->data(0, Qt::UserRole).toString()) ? Qt::Checked : Qt::Unchecked);
    busy_ = false;
    refresh();
}

void SoftLib::setTarget(bool hard, bool start) { (hard ? toHard_ : toFloppy_)->setChecked(true); start_->setChecked(start && start_->isEnabled()); refresh(); }

void SoftLib::refresh()
{
    const Item *c = current();
    note_->setText(c ? c->note.toHtmlEscaped() : QString());
    note_->setVisible(c && !c->note.isEmpty());
    text_->setEnabled(c && c->own);
    del_->setEnabled(c && c->own);
    save_->setEnabled(c && !c->files.isEmpty());
    const QStringList on = ticked();
    const Item *image = nullptr;
    qint64 n = 0;
    for (const QString &id : on) if (const Item *i = item(id)) { n += i->size; if (i->kind == Disk) image = i; }
    const bool dos = hasDos();
    for (QWidget *w : {static_cast<QWidget *>(toFloppy_), static_cast<QWidget *>(toHard_)}) w->setEnabled(!image);
    size_->setEnabled(!image && toFloppy_->isChecked());
    start_->setEnabled(dos && !image);
    start_->setToolTip(dos ? QString() : tr("Add FreeDOS's KERNEL.SYS and COMMAND.COM first (from freedos.org)"));
    if (!dos) start_->setChecked(false);
    give_->setText(image ? tr("Put a copy of it in") : tr("Make the disk and put it in"));
    give_->setEnabled(image ? on.size() == 1 : !on.isEmpty() || start_->isChecked());
    what_->setText(image ? (on.size() > 1 ? tr("A disk image goes to the PC on its own. Untick the others.")
                                          : DiskServer::floppySize(image->size) ? tr("Goes into drive A. The PC writes only to the copy.") : tr("Becomes the PC's hard disk. The PC writes only to the copy."))
                         : on.isEmpty() ? tr("Nothing ticked yet.")
                                        : tr("Ticked: %1, together %2.").arg(on.size()).arg(sizeText(n)) + " " + (dos ? QString() : tr("The PC needs its own DOS to run them. For a disk that starts the PC, add FreeDOS's KERNEL.SYS and COMMAND.COM from freedos.org to the list once.")));
}

// ================================================================ adding and removing
void SoftLib::addAndTell(const QStringList &l)
{
    if (l.isEmpty()) return;
    QSettings().setValue("disks/folder", QFileInfo(l[0]).absolutePath());
    QString e;
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    const bool ok = add(l, &e);
    QGuiApplication::restoreOverrideCursor();
    if (ok) say(tr("Added."), false); else say(e, true);
}

bool SoftLib::add(const QStringList &files, QString *err)
{
    QStringList bad;
    const QString root = QFileInfo(folder()).absoluteFilePath();
    for (const QString &f : files) {
        const QFileInfo i(f);
        const QString name = i.fileName(), ext = i.suffix().toLower();
        if (!i.exists() || name.isEmpty()) { bad << tr("%1 is not there").arg(QDir::toNativeSeparators(f)); continue; }
        if (root == i.absoluteFilePath() || root.startsWith(i.absoluteFilePath() + "/")) { bad << tr("%1 holds this library itself").arg(name); continue; }
        if (ext == "zip") { bad << tr("%1: unpack it first, then add the folder").arg(name); continue; }
        if (sizeOf(f) > (qint64(520) << 20)) { bad << tr("%1 is larger than 520 MB").arg(name); continue; }
        const bool dos = !i.isDir() && isDos(f);
        QString id = dos ? "freedos" : QString::number(QDateTime::currentMSecsSinceEpoch(), 36);
        if (!dos) for (int k = 2; QFileInfo::exists(folder() + "/" + id); k++) id = QString::number(QDateTime::currentMSecsSinceEpoch() + k, 36);
        const QString dir = folder() + "/" + id, to = dir + "/" + (dos ? name.toUpper() : name);
        const QString part = folder() + "/part";
        QDir(part).removeRecursively();
        QFile::remove(part);
        if (!QDir().mkpath(dir) || !copyTree(f, part)) { bad << tr("%1 could not be copied").arg(name); QDir().rmdir(dir); continue; }
        if (dos) QFile::remove(to);
        if (!QFile::rename(part, to)) { bad << tr("%1 could not be copied").arg(name); continue; }
        if (dos) { if (!item(id)) items_ << Item{id, "FreeDOS", tr("Makes the disks start the PC. Needs KERNEL.SYS and COMMAND.COM."), Dos, {to}, 0, true}; }
        else items_ << Item{id, i.isDir() ? name : i.completeBaseName(), QString(), i.isDir() ? Files : isImage(to) ? Disk : ext == "sys" ? Driver : Program, {to}, 0, true};
        save();
    }
    save();
    load();
    if (err) *err = bad.join("\n");
    return bad.isEmpty();
}

bool SoftLib::remove(const QString &id)
{
    const Item *i = item(id);
    if (!i || !i->own) return false;
    QDir(folder() + "/" + id).removeRecursively();
    items_.removeIf([&](const Item &x) { return x.id == id; });
    save();
    fill();
    return true;
}

void SoftLib::describe(const QString &id, const QString &name, const QString &note)
{
    for (auto &i : items_) if (i.id == id && i.own) { if (!name.isEmpty()) i.name = name; i.note = note; }
    save();
    fill();
}

// ================================================================ to the test PC
bool SoftLib::give(QString *err)
{
    const QStringList on = ticked();
    const Item *image = nullptr;
    for (const QString &id : on) if (const Item *i = item(id); i && i->kind == Disk) image = i;
    if (on.isEmpty() && !start_->isChecked()) { *err = tr("Nothing ticked yet."); return false; }
    if (image && on.size() > 1) { *err = tr("A disk image goes to the PC on its own. Untick the others."); return false; }
    if (!QDir().mkpath(disks())) { *err = tr("This folder can't be made: %1").arg(QDir::toNativeSeparators(disks())); return false; }
    const auto fresh = [](const QString &base) { QString f = disks() + "/" + base + ".img"; for (int k = 2; QFileInfo::exists(f); k++) f = disks() + "/" + base + QString(" (%1).img").arg(k); return f; };
    bool hard = toHard_->isChecked();
    QString file;
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    if (image) {
        hard = !DiskServer::floppySize(image->size);
        file = fresh(QFileInfo(image->files[0]).completeBaseName());
        if (!QFile::copy(image->files[0], file)) { QFile::remove(file); file.clear(); *err = tr("The copy could not be written."); }
        else QFile::setPermissions(file, QFile::permissions(file) | QFile::WriteUser);
    } else {
        QTemporaryDir tmp;                            // everything side by side, under the names it gets on the disk
        QStringList from;
        QString text = "BUSRANGER test disk\r\n\r\n";
        bool ok = tmp.isValid(), start = false;
        const bool boot = start_->isChecked() && hasDos();
        const auto put = [&](const QString &src, const QString &as) {
            const QString t = tmp.path() + "/" + as;
            for (const QString &x : std::as_const(from)) if (!QFileInfo(x).fileName().compare(as, Qt::CaseInsensitive)) { *err = tr("Two of them have the same name: %1").arg(as); ok = false; return; }
            if (ok && !copyTree(src, t)) { ok = false; *err = tr("The copy could not be written."); }
            from << t;
        };
        if (boot) for (const char *n : {"KERNEL.SYS", "COMMAND.COM"}) for (const QString &f : item("freedos")->files) if (QFileInfo(f).fileName() == n) put(f, n);   // the kernel first: it has to be in one piece
        for (const QString &id : on) {
            const Item *i = item(id);
            for (const QString &f : i->files) {
                const QString n = QFileInfo(f).fileName();
                put(f, n);
                if (!n.compare("AUTOEXEC.BAT", Qt::CaseInsensitive)) start = true;
                text += n.toUpper() + (QFileInfo(f).isDir() ? "\\" : "") + "\r\n  " + i->name + "\r\n";
                if (!i->note.isEmpty()) text += "  " + i->note + "\r\n";
            }
            if (i->kind == Driver && i->files[0].endsWith(".sys", Qt::CaseInsensitive)) text += "  DEVICE=" + QFileInfo(i->files[0]).fileName().toUpper() + "\r\n";
        }
        const auto write = [&](const QString &n, const QString &t) { QFile f(tmp.path() + "/" + n); if (f.open(QIODevice::WriteOnly)) { f.write(t.toLatin1()); from << f.fileName(); } };
        if (ok) {
            write("TESTDISK.TXT", text);
            if (boot && !start) write("AUTOEXEC.BAT", "@ECHO OFF\r\nPROMPT $P$G\r\nECHO BUSRANGER test disk. TYPE TESTDISK.TXT tells what is on it.\r\nDIR /W\r\n");
            const QString base = tr("Test disk") + QDateTime::currentDateTime().toString(" yyyy-MM-dd hh.mm");
            QVector<uint32_t> sizes{size_->currentData().toUInt()};
            if (hard) sizes = {0}; else if (!sizes[0]) sizes = {360, 720, 1200, 1440};
            file = fresh(base);
            ok = false;
            QString e;
            for (uint32_t s : std::as_const(sizes)) if (!ok) ok = makeImage(file, hard, s, "BUSRANGER", from, false, &e);
            if (!ok) { file.clear(); *err = hard ? tr("The disk was not made: %1").arg(e) : tr("It does not fit on this floppy. Take the hard disk or a larger floppy, or tick less. (%1)").arg(e); }
        }
    }
    QGuiApplication::restoreOverrideCursor();
    if (file.isEmpty()) return false;
    if (hard) hdd_->open(file); else floppy_->insert(0, file);
    const bool in = QFileInfo(hard ? hdd_->box()->file() : floppy_->box()->file()) == QFileInfo(file);
    if (!in) { *err = tr("The disk is made but not put in, because the PC is using the one there now: %1").arg(QDir::toNativeSeparators(file)); return false; }
    say(hard ? tr("In the Hard disk panel now: %1. Press \"Give it to the PC\" there if the PC doesn't have it yet, then start the PC.").arg(QFileInfo(file).fileName())
             : tr("In drive A now: %1. Press \"Give drives to the PC\" in the Floppy disks panel if the PC doesn't have them yet.").arg(QFileInfo(file).fileName()), false);
    emit given(hard);
    return true;
}

void SoftLib::dragEnterEvent(QDragEnterEvent *e) { if (e->mimeData()->hasUrls()) e->acceptProposedAction(); }
void SoftLib::dropEvent(QDropEvent *e)
{
    QStringList l;
    for (const QUrl &u : e->mimeData()->urls()) if (u.isLocalFile()) l << u.toLocalFile();
    e->acceptProposedAction();
    addAndTell(l);
}
