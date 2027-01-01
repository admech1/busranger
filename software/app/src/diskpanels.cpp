#include "diskpanels.h"
#include "floppylines.h"
#include "folderdisk.h"
#include "floppyrec.h"
#include "floppytest.h"
#include "lamp.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QDrag>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>
#include <memory>

namespace {
std::filesystem::path fsPath(const QString &s) { return std::filesystem::path(s.toStdU16String()); }
QString sizeText(quint64 b) { return b < 1024 ? QObject::tr("%1 bytes").arg(b) : b < 10 * 1048576 ? QObject::tr("%1 KB").arg(QLocale().toString(double(b) / 1024, 'f', 0)) : QObject::tr("%1 MB").arg(double(b) / 1048576, 0, 'f', 1); }
struct Wait { Wait() { QApplication::setOverrideCursor(Qt::WaitCursor); } ~Wait() { QApplication::restoreOverrideCursor(); } };
const char *imageFilter() { return QT_TRANSLATE_NOOP("QObject", "Disk images (*.img *.ima *.flp *.dsk *.vfd *.hdd *.hdi);;All files (*)"); }
bool isImageName(const QString &f) { return QStringList{"img", "ima", "flp", "dsk", "vfd", "hdd", "hdi"}.contains(QFileInfo(f).suffix().toLower()); }
QString lastDir() { return QSettings().value("disks/folder", QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).toString(); }
void keepDir(const QString &f) { QSettings().setValue("disks/folder", QFileInfo(f).absolutePath()); }
}

// ================================================================ file list
FileTree::FileTree(QWidget *parent) : QTreeWidget(parent)
{
    setHeaderLabels({tr("Name"), tr("Size"), tr("Changed")});
    header()->setStretchLastSection(false);
    header()->setSectionResizeMode(0, QHeaderView::Stretch);
    header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setDragEnabled(true);
    setAcceptDrops(true);
    setDragDropMode(QAbstractItemView::DragDrop);
    setDefaultDropAction(Qt::CopyAction);
    setMinimumHeight(90);
}

void FileTree::startDrag(Qt::DropActions)
{
    const QStringList f = takeOut ? takeOut() : QStringList();
    if (f.isEmpty()) return;
    auto *m = new QMimeData;
    QList<QUrl> u;
    for (const QString &x : f) u << QUrl::fromLocalFile(x);
    m->setUrls(u);
    auto *d = new QDrag(this);
    d->setMimeData(m);
    d->exec(Qt::CopyAction);
}
void FileTree::dragEnterEvent(QDragEnterEvent *e) { if (e->mimeData()->hasUrls() && e->source() != this) e->acceptProposedAction(); }
void FileTree::dragMoveEvent(QDragMoveEvent *e) { if (e->mimeData()->hasUrls() && e->source() != this) e->acceptProposedAction(); }
void FileTree::dropEvent(QDropEvent *e)
{
    if (e->source() == this) return;
    QStringList f;
    for (const QUrl &u : e->mimeData()->urls()) if (u.isLocalFile()) f << u.toLocalFile();
    e->setDropAction(Qt::CopyAction);
    e->accept();
    if (!f.isEmpty()) emit filesDropped(f, itemAt(e->position().toPoint()));
}
void FileTree::paintEvent(QPaintEvent *e)
{
    QTreeWidget::paintEvent(e);
    if (topLevelItemCount() || hint.isEmpty()) return;
    QPainter p(viewport());
    p.setPen(QColor(0x8A, 0x90, 0x99));
    p.drawText(viewport()->rect().adjusted(20, 10, -20, -10), Qt::AlignCenter | Qt::TextWordWrap, hint);
}

// ================================================================ contents of an image
ImageBox::ImageBox(QWidget *parent) : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    tree_ = new FileTree;
    v->addWidget(tree_, 1);
    auto *h = new QHBoxLayout;
    add_ = new QPushButton(tr("Put files in"));
    auto *menu = new QMenu(add_);
    menu->addAction(tr("Files..."), this, [this] {
        const QStringList f = QFileDialog::getOpenFileNames(this, tr("Put files on the disk"), lastDir());
        if (!f.isEmpty()) { keepDir(f[0]); addFiles(f, folderOf(tree_->currentItem())); }
    });
    menu->addAction(tr("A folder with everything in it..."), this, [this] {
        const QString f = QFileDialog::getExistingDirectory(this, tr("Put a folder on the disk"), lastDir());
        if (!f.isEmpty()) addFiles({f}, folderOf(tree_->currentItem()));
    });
    menu->addAction(tr("New empty folder..."), this, [this] {
        bool ok = false;
        const QString n = QInputDialog::getText(this, tr("New folder"), tr("Name:"), QLineEdit::Normal, {}, &ok).trimmed();
        const uint32_t at = folderOf(tree_->currentItem());
        if (ok && !n.isEmpty()) change([&](FatImage &i, std::string &e) { uint32_t made; return i.makeFolder(at, n.toStdString(), longNames->isChecked(), made, e); });
    });
    menu->addSeparator();
    menu->addAction(tr("Make this disk start the PC (FreeDOS)"), this, [this] {
        if (makeBootable() && !quiet) QMessageBox::information(this, tr("Start disk"), tr("Done. A PC can start FreeDOS from this disk. COMMAND.COM has to be on it as well."));
    });
    add_->setMenu(menu);
    out_ = new QPushButton(tr("Take out..."));
    out_->setToolTip(tr("Copy the selected files to this computer (or drag them to a folder). With nothing selected: everything on the disk."));
    connect(out_, &QPushButton::clicked, this, [this] {
        const QString to = QFileDialog::getExistingDirectory(this, tr("Copy the files to"), lastDir());
        if (to.isEmpty()) return;
        Wait w;
        FatImage im;
        std::string e;
        if (!im.open(fsPath(file_), false, e)) { fail(QString::fromStdString(e)); return; }
        std::vector<FatEntry> all;
        if (selected().isEmpty()) im.list(FatImage::Root, all, e);
        else for (const FatEntry *x : selected()) all.push_back(*x);
        for (const FatEntry &x : all) if (!im.extractTree(x, fsPath(to), e)) { fail(QString::fromStdString(e)); return; }
    });
    del_ = new QPushButton(tr("Delete"));
    connect(del_, &QPushButton::clicked, this, [this] {
        const auto s = selected();
        if (s.isEmpty() || QMessageBox::question(this, tr("Delete"), s.size() == 1 ? tr("Delete %1 from the disk image?").arg(QString::fromStdString(s[0]->name)) : tr("Delete %1 files from the disk image?").arg(s.size())) != QMessageBox::Yes) return;
        // Folder of each entry: the parent item's
        QVector<QPair<uint32_t, FatEntry>> l;
        for (QTreeWidgetItem *i : tree_->selectedItems()) if (const FatEntry *x = entry(i)) if (!i->parent() || !i->parent()->isSelected()) l.append({i->parent() ? entry(i->parent())->cluster : FatImage::Root, *x});
        change([&](FatImage &im, std::string &e) { for (const auto &x : l) if (!im.remove(x.first, x.second, e)) return false; return true; });
    });
    for (auto *b : {add_, out_, del_}) h->addWidget(b);
    room_ = new QLabel;
    room_->setObjectName("muted");
    h->addStretch(1);
    h->addWidget(room_);
    v->addLayout(h);
    longNames = new QCheckBox(tr("Keep long file names (Windows 95 and later)"));
    longNames->setToolTip(tr("DOS sees short names either way"));
    longNames->setChecked(QSettings().value("disks/longNames", false).toBool());
    connect(longNames, &QCheckBox::toggled, this, [](bool on) { QSettings().setValue("disks/longNames", on); });
    v->addWidget(longNames);
    connect(tree_, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem *i) {
        if (i->childCount() != 1 || i->child(0)->data(0, Qt::UserRole).isValid()) return;      // filled already
        const FatEntry *e = entry(i);
        delete i->takeChild(0);
        if (e) fill(i, e->cluster);
    });
    connect(tree_, &QTreeWidget::itemSelectionChanged, this, [this] { del_->setEnabled(!ro_ && !tree_->selectedItems().isEmpty()); });
    connect(tree_, &FileTree::filesDropped, this, [this](const QStringList &f, QTreeWidgetItem *on) {
        if (file_.isEmpty()) { if (f.size() == 1 && isImageName(f[0])) emit imageDropped(f[0]); else fail(tr("Open or make a disk image first.")); return; }
        addFiles(f, folderOf(on));
    });
    tree_->takeOut = [this]() -> QStringList {
        static std::vector<std::unique_ptr<QTemporaryDir>> kept;                                  // the receiver may copy later: until the app ends
        kept.push_back(std::make_unique<QTemporaryDir>());
        FatImage im;
        std::string e;
        QStringList l;
        Wait w;
        if (!im.open(fsPath(file_), false, e)) return {};
        for (const FatEntry *x : selected()) {
            if (!im.extractTree(*x, fsPath(kept.back()->path()), e)) { fail(QString::fromStdString(e)); return {}; }
            l << kept.back()->path() + "/" + QString::fromStdString(FatImage::safeName(x->name));
        }
        return l;
    };
    setImage({});
}

const FatEntry *ImageBox::entry(QTreeWidgetItem *i) const
{
    const QVariant v = i ? i->data(0, Qt::UserRole) : QVariant();
    return v.isValid() && v.toUInt() < ents_.size() ? &ents_[v.toUInt()] : nullptr;
}
uint32_t ImageBox::folderOf(QTreeWidgetItem *i) const
{
    for (; i; i = i->parent()) if (const FatEntry *e = entry(i)) if (e->dir) return e->cluster;
    return FatImage::Root;
}
QVector<const FatEntry *> ImageBox::selected() const
{
    QVector<const FatEntry *> l;
    for (QTreeWidgetItem *i : tree_->selectedItems()) if (const FatEntry *e = entry(i)) if (!i->parent() || !i->parent()->isSelected()) l << e;
    return l;
}
bool ImageBox::makeBootable() { return change([](FatImage &im, std::string &e) { return im.makeBootable(e); }); }

QStringList ImageBox::names() const
{
    QStringList l;
    for (int i = 0; i < tree_->topLevelItemCount(); i++) l << tree_->topLevelItem(i)->text(0);
    return l;
}

void ImageBox::fail(const QString &t)
{
    error = t;
    if (!quiet) QMessageBox::warning(this, tr("Disk image"), t);
}

void ImageBox::setImage(const QString &file, bool readOnly) { file_ = file; ro_ = readOnly; reload(); }

void ImageBox::reload()
{
    tree_->clear();
    ents_.clear();
    room_->clear();
    const bool any = !file_.isEmpty();
    bool good = false;
    tree_->hint = tr("No disk. Make a new one, open an image file, or drop one here.");
    if (any) {
        FatImage im;
        std::string e;
        good = im.open(fsPath(file_), false, e);
        if (!good) tree_->hint = tr("The files on this image can't be shown here (%1). The test PC can still use it if it understands the format.").arg(QString::fromStdString(e));
        else {
            tree_->hint = ro_ ? tr("This disk is empty.") : tr("This disk is empty. Drop files here.");
            fill(nullptr, FatImage::Root);
            const quint64 all = im.totalBytes(), fr = im.freeBytes();
            room_->setText(tr("%1 free of %2").arg(sizeText(fr), sizeText(all)));
        }
    }
    add_->setEnabled(good && !ro_);
    longNames->setEnabled(good && !ro_);
    out_->setEnabled(good && tree_->topLevelItemCount());
    del_->setEnabled(false);
    tree_->viewport()->update();
}

void ImageBox::fill(QTreeWidgetItem *at, uint32_t folder)
{
    FatImage im;
    std::string e;
    std::vector<FatEntry> l;
    if (!im.open(fsPath(file_), false, e) || !im.list(folder, l, e)) return;
    std::sort(l.begin(), l.end(), [](const FatEntry &a, const FatEntry &b) { return a.dir != b.dir ? a.dir : a.name < b.name; });
    for (const FatEntry &x : l) {
        auto *i = new QTreeWidgetItem;
        i->setText(0, QString::fromStdString(x.name));
        if (x.name != x.dosName) i->setToolTip(0, tr("DOS name: %1").arg(QString::fromStdString(x.dosName)));
        i->setText(1, x.dir ? tr("folder") : sizeText(x.size));
        i->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
        i->setText(2, x.date ? QString("%1-%2-%3 %4:%5").arg(1980 + (x.date >> 9)).arg(x.date >> 5 & 15, 2, 10, QChar('0')).arg(x.date & 31, 2, 10, QChar('0')).arg(x.time >> 11, 2, 10, QChar('0')).arg(x.time >> 5 & 63, 2, 10, QChar('0')) : QString());
        i->setData(0, Qt::UserRole, uint(ents_.size()));
        ents_.push_back(x);
        if (x.dir) new QTreeWidgetItem(i, {QString()});                                           // filled when it is opened
        if (at) at->addChild(i); else tree_->addTopLevelItem(i);
    }
}

bool ImageBox::change(const std::function<bool(FatImage &, std::string &)> &what)
{
    error.clear();
    if (file_.isEmpty() || ro_) { fail(file_.isEmpty() ? tr("Open or make a disk image first.") : tr("This disk is write protected.")); return false; }
    if (!before()) { fail(busyText.isEmpty() ? tr("The test PC is writing to this disk right now. Try again in a moment.") : busyText); return false; }
    std::string e;
    bool ok;
    {
        Wait w;
        FatImage im;
        ok = im.open(fsPath(file_), true, e) && what(im, e);
    }
    after();
    reload();
    if (!ok) fail(QString::fromStdString(e));
    return ok;
}

bool ImageBox::addFiles(const QStringList &files, uint32_t folder)
{
    return change([&](FatImage &im, std::string &e) {
        bool kernel = false;
        for (const QString &f : files) {
            const QString n = QFileInfo(QDir::cleanPath(f)).fileName();
            if (!im.addTree(folder, fsPath(QDir::cleanPath(f)), n.toStdString(), longNames->isChecked(), e)) return false;
            kernel = kernel || (folder == FatImage::Root && !n.compare("KERNEL.SYS", Qt::CaseInsensitive));
        }
        return !kernel || !im.plainStart() || im.makeBootable(e);    // FreeDOS was put on it: it can start from now on
    });
}

bool ImageBox::takeOut(const QStringList &names, const QString &to)
{
    FatImage im;
    std::string e;
    std::vector<FatEntry> l;
    if (!im.open(fsPath(file_), false, e) || !im.list(FatImage::Root, l, e)) { fail(QString::fromStdString(e)); return false; }
    int n = 0;
    for (const FatEntry &x : l) if (names.contains(QString::fromStdString(x.name))) { if (!im.extractTree(x, fsPath(to), e)) { fail(QString::fromStdString(e)); return false; } n++; }
    return n == names.size();
}

// ================================================================ new images
bool makeImage(const QString &file, bool hard, uint32_t want, const QString &label, const QStringList &from, bool longNames, QString *err)
{
    static const QVector<uint32_t> fd{360, 720, 1200, 1440, 2880}, hd{20, 40, 80, 120, 250, 504};
    QVector<uint32_t> sizes = want ? QVector<uint32_t>{want} : hard ? hd : fd;
    // Written beside the target first: an existing file is replaced only by a finished image
    const QString part = file + ".part";
    std::string e;
    bool ok = false;
    for (uint32_t s : std::as_const(sizes)) {
        FatFormat f;
        if (hard) f = FatFormat::disk(s); else if (!FatFormat::floppy(s, f)) { e = "size not known"; break; }
        f.label = label.toStdString();
        FatImage im;
        ok = FatImage::create(fsPath(part), f, e) && im.open(fsPath(part), true, e);
        for (const QString &x : from) {
            if (!ok) break;
            ok = im.addTree(FatImage::Root, fsPath(x), QFileInfo(x).fileName().toStdString(), longNames, e);
        }
        for (const QString &x : from) if (ok && !QFileInfo(x).fileName().compare("KERNEL.SYS", Qt::CaseInsensitive)) ok = im.makeBootable(e);
        im.close();
        if (ok) break;
    }
    if (ok) {
        QFile::remove(file);
        ok = QFile::rename(part, file);
        if (!ok) e = "the file cannot be replaced";
    }
    if (!ok) { QFile::remove(part); if (err) *err = QString::fromStdString(e); }
    return ok;
}

QString newImageDialog(QWidget *parent, bool hard)
{
    QDialog d(parent);
    d.setWindowTitle(hard ? QObject::tr("New hard disk image") : QObject::tr("New floppy image"));
    auto *f = new QFormLayout(&d);
    auto *sz = new QComboBox;
    sz->addItem(QObject::tr("Smallest that fits"), 0);
    if (hard) for (int m : {20, 40, 80, 120, 250, 504}) sz->addItem(QObject::tr("%1 MB").arg(m), m);
    else {
        const QPair<int, const char *> l[] = {{360, "360 KB, 5.25 inch"}, {720, "720 KB, 3.5 inch"}, {1200, "1.2 MB, 5.25 inch"}, {1440, "1.44 MB, 3.5 inch"}, {2880, "2.88 MB, 3.5 inch"}, {320, "320 KB, 5.25 inch"}, {180, "180 KB, 5.25 inch"}, {160, "160 KB, 5.25 inch"}};
        for (const auto &x : l) sz->addItem(QObject::tr(x.second), x.first);
    }
    sz->setCurrentIndex(sz->findData(hard ? 120 : 1440));
    f->addRow(QObject::tr("Size"), sz);
    auto *lab = new QLineEdit;
    lab->setMaxLength(11);
    lab->setPlaceholderText(QObject::tr("optional, up to 11 characters"));
    f->addRow(QObject::tr("Name"), lab);
    auto *src = new QLineEdit;
    src->setPlaceholderText(QObject::tr("empty disk"));
    auto *pick = new QPushButton(QObject::tr("Folder..."));
    auto *h = new QHBoxLayout;
    h->addWidget(src, 1);
    h->addWidget(pick);
    f->addRow(QObject::tr("Fill with files from"), h);
    QObject::connect(pick, &QPushButton::clicked, &d, [&] { const QString x = QFileDialog::getExistingDirectory(&d, QObject::tr("Files for the new disk"), lastDir()); if (!x.isEmpty()) src->setText(QDir::toNativeSeparators(x)); });
    auto *lng = new QCheckBox(QObject::tr("Keep long file names (Windows 95 and later)"));
    f->addRow(lng);
    if (hard) {
        auto *n = new QLabel(QObject::tr("The image has one FAT16 drive on it. To start a PC from it, DOS still has to be put on it with SYS or FORMAT /S."));
        n->setWordWrap(true);
        n->setObjectName("muted");
        f->addRow(n);
    }
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    f->addRow(bb);
    QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    QString made;
    QObject::connect(bb, &QDialogButtonBox::accepted, &d, [&] {
        QStringList from;
        if (!src->text().trimmed().isEmpty()) {
            const QDir dir(QDir::fromNativeSeparators(src->text().trimmed()));
            if (!dir.exists()) { QMessageBox::warning(&d, d.windowTitle(), QObject::tr("This folder does not exist.")); return; }
            for (const QFileInfo &x : dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) from << x.absoluteFilePath();
        }
        QString fn = QFileDialog::getSaveFileName(&d, QObject::tr("Save the image as"), lastDir() + (hard ? "/hard disk.img" : "/floppy.img"), QObject::tr("Disk images (*.img *.ima)"));
        if (fn.isEmpty()) return;
        if (QFileInfo(fn).suffix().isEmpty()) {
            fn += ".img";
            if (QFile::exists(fn) && QMessageBox::question(&d, d.windowTitle(), QObject::tr("%1 exists already. Replace it?").arg(QFileInfo(fn).fileName())) != QMessageBox::Yes) return;
        }
        keepDir(fn);
        QString err;
        bool ok;
        { Wait w; ok = makeImage(fn, hard, sz->currentData().toUInt(), lab->text().trimmed(), from, lng->isChecked(), &err); }
        if (!ok) { QMessageBox::warning(&d, d.windowTitle(), QObject::tr("The image was not made: %1").arg(err)); return; }
        made = fn;
        d.accept();
    });
    return d.exec() == QDialog::Accepted ? made : QString();
}

// ================================================================ floppy panel
FloppyPanel::FloppyPanel(DiskServer *s, QWidget *parent) : QWidget(parent), srv_(s)
{
    auto *v = new QVBoxLayout(this);
    auto *top = new QHBoxLayout;
    state_ = new QLabel;
    state_->setWordWrap(true);
    run_ = new QPushButton;
    run_->setObjectName("primary");
    connect(run_, &QPushButton::clicked, this, [this] {
        if (!srv_->running() && !QSettings().value("floppy/told").toBool()) {
            if (QMessageBox::question(this, tr("Floppy drives for the test PC"),
                    tr("The card then answers as the PC's floppy controller, with drives A and B.\n\n"
                       "A floppy controller already in the PC has to be switched off first (jumper or BIOS setup), or both answer at once.\n\n"
                       "In the PC's BIOS setup, set drive A to the size of the disk you use.\n\nReady?")) != QMessageBox::Yes) return;
            QSettings().setValue("floppy/told", true);
        }
        srv_->setRunning(!srv_->running());
    });
    top->addWidget(state_, 1);
    top->addWidget(run_);
    v->addLayout(top);
    auto *dr = new QHBoxLayout;
    for (int u = 0; u < 2; u++) {
        auto *t = new QPushButton;
        t->setObjectName("drive");
        t->setCheckable(true);
        t->setAutoExclusive(true);
        t->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        t->setMinimumHeight(52);
        auto *in = new QHBoxLayout(t);
        in->setContentsMargins(6, 0, 8, 0);
        in->addStretch(1);
        auto *l = new Lamp;
        l->setAttribute(Qt::WA_TransparentForMouseEvents);
        in->addWidget(l);
        connect(t, &QPushButton::clicked, this, [this, u] { select(u); });
        side_[u] = {t, l};
        dr->addWidget(t);
    }
    side_[0].tile->setChecked(true);
    v->addLayout(dr);
    auto *b = new QHBoxLayout;
    auto *nw = new QPushButton(tr("New disk...")), *op = new QPushButton(tr("Open image..."));
    eject_ = new QPushButton(tr("Eject"));
    ro_ = new QCheckBox(tr("Write protect"));
    connect(nw, &QPushButton::clicked, this, [this] { const QString f = newImageDialog(this, false); if (!f.isEmpty()) insert(cur_, f); });
    connect(op, &QPushButton::clicked, this, [this] {
        const QString f = QFileDialog::getOpenFileName(this, tr("Disk for drive %1").arg(cur_ ? "B" : "A"), lastDir(), QObject::tr(imageFilter()));
        if (!f.isEmpty()) { keepDir(f); insert(cur_, f); }
    });
    connect(eject_, &QPushButton::clicked, this, [this] { srv_->eject(cur_); });
    connect(ro_, &QCheckBox::clicked, this, [this](bool on) { srv_->setProtected(cur_, on); });
    for (QWidget *w : {static_cast<QWidget *>(nw), static_cast<QWidget *>(op), static_cast<QWidget *>(eject_), static_cast<QWidget *>(ro_)}) b->addWidget(w);
    b->addStretch(1);
    auto *set = new QToolButton;
    set->setText(tr("Settings"));
    set->setPopupMode(QToolButton::InstantPopup);
    auto *m = new QMenu(set);
    const auto opt = [&](const QString &t, uint8_t bit, bool inverted) {
        QAction *a = m->addAction(t);
        a->setCheckable(true);
        a->setChecked(bool(srv_->options() & bit) != inverted);
        connect(a, &QAction::toggled, this, [this, bit, inverted](bool on) { srv_->setOptions(uint8_t(on != inverted ? srv_->options() | bit : srv_->options() & ~bit)); });
    };
    opt(tr("A hard disk card in the PC answers at 3F7 too"), AOP_SO_DIR3F7, true);
    opt(tr("Second controller address (370 instead of 3F0)"), AOP_SO_FDC370, false);
    opt(tr("Fast transfer (try only if the PC is quick enough)"), AOP_SO_FASTDMA, false);
    set->setMenu(m);
    b->addWidget(set);
    v->addLayout(b);
    info_ = new QLabel;
    info_->setObjectName("muted");
    v->addWidget(info_);
    box_ = new ImageBox;
    v->addWidget(box_, 1);
    connect(box_, &ImageBox::imageDropped, this, [this](const QString &f) { insert(cur_, f); });
    box_->before = [this] { return srv_->take(cur_); };
    box_->after = [this] { srv_->giveBack(cur_); };
    connect(srv_, &DiskServer::stateChanged, this, &FloppyPanel::refresh);
    connect(srv_, &DiskServer::statusChanged, this, &FloppyPanel::refresh);
    connect(srv_, &DiskServer::drivesChanged, this, [this] { select(cur_); });
    connect(srv_, &DiskServer::activity, this, [this](int u, bool w) { side_[u & 1].lamp->flash(w ? QColor(0xFF, 0x60, 0x60) : QColor(0x4C, 0xC3, 0x6A)); });
    connect(srv_, &DiskServer::written, this, [this](int u) { if (u == cur_) box_->reload(); });
    select(0);
}

void FloppyPanel::insert(int u, const QString &f)
{
    QString err;
    if (!srv_->insert(u, f, &err)) { box_->error = err; if (!box_->quiet) QMessageBox::warning(this, tr("Floppy disk"), err); }
    select(u);
}

void FloppyPanel::select(int u)
{
    cur_ = u;
    side_[u].tile->setChecked(true);
    box_->setImage(srv_->file(u), srv_->isProtected(u));
    refresh();
}

void FloppyPanel::refresh()
{
    for (int u = 0; u < 2; u++) {
        const QString f = srv_->file(u);
        side_[u].tile->setText(tr("Drive %1\n%2").arg(u ? "B" : "A", f.isEmpty() ? tr("no disk") : side_[u].tile->fontMetrics().elidedText(QFileInfo(f).fileName(), Qt::ElideMiddle, 220)));
        side_[u].tile->setToolTip(QDir::toNativeSeparators(f));
    }
    const bool any = !srv_->file(cur_).isEmpty();
    eject_->setEnabled(any);
    ro_->setEnabled(any);
    ro_->setChecked(any && srv_->isProtected(cur_));
    info_->setText(srv_->geometry(cur_));
    info_->setVisible(any);
    const QString err = srv_->lastError().isEmpty() ? QString() : " " + tr("Not started: %1.").arg(srv_->lastError());
    switch (srv_->state()) {
    case DiskServer::NoLink: state_->setText(tr("Not connected to the card. Images can be made and changed.")); break;
    case DiskServer::NoAnswer: state_->setText(tr("This card does not know floppy drives (needs a rev 15 or later card).")); break;
    case DiskServer::NoDesign: state_->setText(tr("The test PC is off, or the card has no FPGA design loaded.") + err); break;
    case DiskServer::Armed: state_->setText(tr("<b>Ready.</b> The test PC gets these drives when you switch it on.")); break;
    case DiskServer::Off: state_->setText(tr("The test PC does not see these drives yet.") + err); break;
    case DiskServer::On: {
        const auto &s = srv_->status();
        state_->setText(tr("<b style='color:#4CC36A'>The test PC has these drives.</b> %1 sectors read, %2 written%3").arg(s.reads).arg(s.writes).arg(s.errors ? tr(", %1 errors").arg(s.errors) : QString()));
        break;
    }
    }
    run_->setText(srv_->running() ? tr("Take drives away") : tr("Give drives to the PC"));
    run_->setEnabled(srv_->running() || srv_->state() == DiskServer::Off || srv_->state() == DiskServer::NoDesign);
}

// ================================================================ hard disk images
HddPanel::HddPanel(HddServer *srv, QWidget *parent) : QWidget(parent), srv_(srv), folder_(new FolderDisk(srv, this))
{
    auto *v = new QVBoxLayout(this);
    auto *top = new QHBoxLayout;
    lamp_ = new Lamp;
    state_ = new QLabel;
    state_->setWordWrap(true);
    run_ = new QPushButton;
    run_->setObjectName("primary");
    connect(run_, &QPushButton::clicked, this, [this] {
        const bool on = srv_->state() == HddServer::On || srv_->state() == HddServer::Armed;
        if (!on && !QSettings().value("hdd/told").toBool()) {
            if (QMessageBox::question(this, tr("Hard disk for the test PC"),
                    tr("The card shows the test PC this image as a hard disk, with its own small BIOS. The PC finds it the next time it starts.\n\n"
                       "Nothing has to be set in the PC's BIOS setup. If the PC has hard disks of its own, they move up one letter, unless you choose otherwise in Settings.\n\n"
                       "Keep this app open and connected while the PC uses the disk.\n\nReady?")) != QMessageBox::Yes) return;
            QSettings().setValue("hdd/told", true);
        }
        srv_->setRunning(!on);
    });
    restart_ = new QPushButton(tr("Restart the PC"));
    connect(restart_, &QPushButton::clicked, this, [this] {
        if (srv_->inUse() && !box_->quiet && QMessageBox::question(this, tr("Restart the PC"), tr("Programs on the test PC lose what they have not saved.\n\nRestart it now?")) != QMessageBox::Yes) return;
        emit restartWanted();
    });
    top->addWidget(lamp_);
    top->addWidget(state_, 1);
    top->addWidget(restart_);
    top->addWidget(run_);
    v->addLayout(top);
    auto *b = new QHBoxLayout;
    auto *nw = new QPushButton(tr("New hard disk...")), *op = new QPushButton(tr("Open image..."));
    auto *fo = new QPushButton(tr("Use a folder..."));
    fo->setToolTip(tr("The test PC gets a folder of this computer as a hard disk. What it saves goes into a separate folder."));
    connect(fo, &QPushButton::clicked, this, [this] {
        const QString f = QFileDialog::getExistingDirectory(this, tr("Folder for the test PC"), folder_->folder().isEmpty() ? lastDir() : folder_->folder());
        if (!f.isEmpty()) useFolder(f);
    });
    show_ = new QPushButton(tr("Open the folder"));
    connect(show_, &QPushButton::clicked, this, [this] { QDesktopServices::openUrl(QUrl::fromLocalFile(folder_->folder())); });
    saved_ = new QPushButton(tr("Open the saved files"));
    saved_->setToolTip(tr("What the test PC saved on this disk"));
    connect(saved_, &QPushButton::clicked, this, [this] { QDesktopServices::openUrl(QUrl::fromLocalFile(folder_->saves())); });
    connect(folder_, &FolderDisk::note, srv_, &HddServer::note);
    connect(folder_, &FolderDisk::changed, this, &HddPanel::refresh);
    close_ = new QPushButton(tr("Close image"));
    ro_ = new QCheckBox(tr("Write protect"));
    connect(nw, &QPushButton::clicked, this, [this] { const QString f = newImageDialog(this, true); if (!f.isEmpty()) open(f); });
    connect(op, &QPushButton::clicked, this, [this] {
        const QString f = QFileDialog::getOpenFileName(this, tr("Hard disk image"), lastDir(), QObject::tr(imageFilter()));
        if (!f.isEmpty()) { keepDir(f); open(f); }
    });
    connect(close_, &QPushButton::clicked, this, [this] { open({}); });
    connect(ro_, &QCheckBox::clicked, this, [this](bool on) { if (!srv_->setReadOnly(on)) busy(); refresh(); box_->setImage(srv_->file(), srv_->readOnly() || FolderDisk::isCopy(srv_->file())); });
    for (QWidget *x : {static_cast<QWidget *>(nw), static_cast<QWidget *>(op), static_cast<QWidget *>(fo)}) b->addWidget(x);
    b->addStretch(1);
    auto *set = new QToolButton;
    set->setText(tr("Settings"));
    set->setPopupMode(QToolButton::InstantPopup);
    auto *m = new QMenu(set);
    const auto group = [&](const QString &title, const QVector<QPair<QString, int>> &items, std::function<int()> now, std::function<bool(int)> put) {
        auto *sm = m->addMenu(title);
        for (const auto &i : items) {
            QAction *a = sm->addAction(i.first);
            a->setCheckable(true);
            connect(sm, &QMenu::aboutToShow, a, [a, now, k = i.second] { a->setChecked(now() == k); });
            connect(a, &QAction::triggered, this, [this, put, k = i.second] { if (!put(k)) busy(); });
        }
    };
    group(tr("Drive letter"), {{tr("C (the PC's own hard disks move up)"), 0}, {tr("After the PC's own hard disks"), 1}}, [this] { return int(srv_->behind()); }, [this](int k) { return srv_->setBehind(k); });
    group(tr("Address of the card's ports"), {{"300", 0}, {"320", 1}, {"340", 2}, {"360", 3}}, [this] { return srv_->port(); }, [this](int k) { return srv_->setAddress(k, srv_->romSeg()); });
    group(tr("Address of the card's BIOS"), {{"C800", 0xC800}, {"CC00", 0xCC00}, {"D000", 0xD000}, {"D800", 0xD800}, {"DC00", 0xDC00}}, [this] { return int(srv_->romSeg()); }, [this](int k) { return srv_->setAddress(srv_->port(), uint16_t(k)); });
    set->setMenu(m);
    b->addWidget(set);
    v->addLayout(b);
    info_ = new QLabel;
    info_->setObjectName("muted");
    info_->setWordWrap(true);
    v->addWidget(info_);
    auto *own = new QHBoxLayout;                      // what goes with the disk that is open
    for (QWidget *x : {static_cast<QWidget *>(show_), static_cast<QWidget *>(saved_), static_cast<QWidget *>(close_), static_cast<QWidget *>(ro_)}) own->addWidget(x);
    own->addStretch(1);
    v->addLayout(own);
    box_ = new ImageBox;
    box_->busyText = tr("The test PC is using this hard disk and keeps parts of it in memory. Switch the PC off first, then change the files.");
    box_->before = [this] { return srv_->take(); };
    box_->after = [this] { srv_->giveBack(); };
    v->addWidget(box_, 1);
    connect(box_, &ImageBox::imageDropped, this, &HddPanel::open);
    connect(srv_, &HddServer::changed, this, [this] { if (srv_->file() != box_->file()) box_->setImage(srv_->file(), srv_->readOnly() || FolderDisk::isCopy(srv_->file())); refresh(); });
    connect(srv_, &HddServer::written, box_, &ImageBox::reload);
    connect(srv_, &HddServer::activity, this, [this](bool w) { lamp_->flash(w ? QColor(0xFF, 0x60, 0x60) : QColor(0x4C, 0xC3, 0x6A)); });
    refresh();
    box_->setImage({}, false);
}

void HddPanel::busy()
{
    if (box_->quiet) return;
    QMessageBox::information(this, tr("Hard disk in use"), tr("The test PC is using this hard disk. Switch the PC off first."));
}

bool HddPanel::useFolder(const QString &f)
{
    QString err;
    if (folder_->use(f, &err)) return true;
    if (!box_->quiet) QMessageBox::warning(this, tr("Folder for the test PC"), err);
    return false;
}

void HddPanel::open(const QString &f)
{
    QString err;
    if (!srv_->open(f, &err)) { if (!box_->quiet) QMessageBox::warning(this, tr("Hard disk image"), err); return; }
    if (!FolderDisk::isCopy(f)) folder_->stop();
    box_->setImage(srv_->file(), srv_->readOnly() || FolderDisk::isCopy(srv_->file()));
    refresh();
}

void HddPanel::refresh()
{
    const bool any = !srv_->file().isEmpty();
    const auto &s = srv_->status();
    const QString err = srv_->lastError().isEmpty() ? QString() : " " + tr("Problem: %1.").arg(srv_->lastError());
    switch (srv_->state()) {
    case HddServer::NoLink: state_->setText(tr("Not connected to the card. Images can be made and changed.")); break;
    case HddServer::NoAnswer: state_->setText(tr("This card does not know hard disks (needs a rev 21 card with new software).")); break;
    case HddServer::Off: state_->setText((any ? tr("The test PC does not have this disk yet.") : tr("Make or open an image first.")) + err); break;
    case HddServer::Armed: state_->setText(tr("<b>Ready.</b> The test PC gets this disk when you switch it on.") + err); break;
    case HddServer::On:
        state_->setText(srv_->inUse() ? tr("<b style='color:#4CC36A'>The test PC is using this disk.</b> %1 sectors read, %2 written%3").arg(s.reads).arg(s.writes).arg(s.errors ? tr(", %1 errors").arg(s.errors) : QString()) + err
                                      : tr("<b>Ready.</b> The test PC finds this disk the next time it starts.") + err);
        break;
    }
    const bool on = srv_->state() == HddServer::On || srv_->state() == HddServer::Armed;
    const bool fold = !folder_->folder().isEmpty(), old = fold && folder_->waiting() && srv_->inUse();
    restart_->setVisible(srv_->state() == HddServer::On && (!srv_->inUse() || old));
    run_->setText(on ? tr("Take it away") : tr("Give it to the PC"));
    run_->setEnabled(on ? !srv_->inUse() : srv_->state() == HddServer::Off && any);
    run_->setToolTip(on && srv_->inUse() ? tr("Switch the test PC off first") : QString());
    close_->setEnabled((any || fold) && !srv_->inUse());
    close_->setText(fold ? tr("Stop using the folder") : tr("Close image"));
    show_->setVisible(fold);
    saved_->setVisible(fold && QFileInfo(folder_->saves()).isDir());
    close_->setVisible(any || fold);
    ro_->setVisible(any && !fold);
    ro_->setEnabled(any);
    ro_->setChecked(any && srv_->readOnly());
    info_->setVisible(any || fold);
    if (!fold) { info_->setText(tr("<b>%1</b>, %2").arg(QFileInfo(srv_->file()).fileName().toHtmlEscaped(), srv_->geometry())); return; }
    QString t = tr("Folder <b>%1</b>").arg(QDir::toNativeSeparators(folder_->folder()).toHtmlEscaped());
    if (folder_->shown()) t += ", " + tr("%L1 files, %2").arg(folder_->files()).arg(sizeText(quint64(folder_->bytes())));
    t += "<br>" + tr("The test PC works on a copy, so your files stay as they are. What it saves goes into <b>%1</b>.").arg(QDir::toNativeSeparators(folder_->saves()).toHtmlEscaped());
    if (folder_->saving()) t += "<br>" + tr("Saving what the test PC wrote...");
    else if (folder_->saved()) t += "<br>" + (folder_->saved() == 1 ? tr("1 file saved.") : tr("%L1 files saved.").arg(folder_->saved()));
    const QString warn = "<br><span style='color:#FFC94D'>%1</span>";
    if (!folder_->error().isEmpty()) t += warn.arg(folder_->error().toHtmlEscaped());
    else if (folder_->working()) t += "<br>" + tr("Copying the folder...");
    else if (old) t += warn.arg(tr("The folder has changed. The test PC sees that after its next start."));
    if (const QStringList l = folder_->leftOut(); !l.isEmpty()) t += warn.arg(tr("Left out (links, files in use, or damaged): %1").arg((QStringList(l.mid(0, 3)).join(", ") + (l.size() > 3 ? ", ... (" + QString::number(l.size()) + ")" : QString())).toHtmlEscaped()));
    info_->setText(t);
}

// ================================================================ floppy debug
TrackMap::TrackMap(QWidget *parent) : QWidget(parent) { setMinimumSize(420, 70); }
void TrackMap::hit(int c, int h, bool w, bool ok)
{
    if (c < 0 || c > 83 || h < 0 || h > 1) return;
    c_[h][c] = {QDateTime::currentMSecsSinceEpoch(), !ok ? 'e' : w ? 'w' : 'r'};
    update();
}
void TrackMap::clear() { for (auto &s : c_) for (auto &x : s) x = {}; update(); }
void TrackMap::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const double w = (width() - 50) / 84.0;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    p.setPen(QColor(0x8A, 0x90, 0x99));
    for (int h = 0; h < 2; h++) p.drawText(QRectF(0, 4 + h * 22, 46, 18), Qt::AlignVCenter, QObject::tr("Side %1").arg(h));
    for (int c = 0; c <= 80; c += 10) p.drawText(QRectF(50 + c * w, 48, 30, 18), Qt::AlignVCenter, QString::number(c));
    for (int h = 0; h < 2; h++)
        for (int c = 0; c < 84; c++) {
            const Cell &x = c_[h][c];
            QColor k(0x23, 0x26, 0x2B);
            if (x.kind) { k = x.kind == 'r' ? QColor(0x4C, 0xC3, 0x6A) : x.kind == 'w' ? QColor(0xFF, 0x9A, 0x40) : QColor(0xFF, 0x50, 0x50); if (now - x.ms > 700) k = k.darker(210); }
            p.fillRect(QRectF(50 + c * w, 4 + h * 22, w - 1, 18), k);
        }
    p.setPen(QPen(QColor(0xFF, 0xC9, 0x4D), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRect(QRectF(50 + at_ * w - 1, 2, w + 1, 43));
}

FloppyDebug::FloppyDebug(DiskServer *s, QWidget *parent) : QWidget(parent), srv_(s)
{
    auto *all = new QVBoxLayout(this);
    lines_ = new FloppyLines(s);
    all->addWidget(lines_);
    test_ = new FloppyTest(lines_);
    all->addWidget(test_);
    test_->hide();
    sectors_ = new QWidget;
    auto *v = new QVBoxLayout(sectors_);
    v->setContentsMargins(0, 0, 0, 0);
    all->addWidget(sectors_, 1);
    rec_ = new FloppyRec;
    all->addWidget(rec_, 1);
    auto *rest = new QWidget;                         // keeps the rest at the top when there is nothing below
    all->addWidget(rest, 1);
    rest->hide();
    rec_->hide();
    connect(lines_, &FloppyLines::cable, rec_, &FloppyRec::setReady);
    connect(lines_, &FloppyLines::wayChanged, this, [this, rest](int w) { sectors_->setVisible(w == FloppyLines::Slot); test_->setVisible(w == FloppyLines::Drive); test_->refresh(); rec_->setVisible(w == FloppyLines::Drive || w == FloppyLines::Listen); rest->setVisible(w == FloppyLines::Emulate); });
    line_ = new QLabel;
    line_->setWordWrap(true);
    v->addWidget(line_);
    for (int u = 0; u < 2; u++) {
        auto *t = new QLabel(tr("DRIVE %1  (green = read, orange = written, red = error, yellow frame = head)").arg(u ? "B" : "A"));
        t->setObjectName("cardTitle");
        v->addWidget(t);
        map_[u] = new TrackMap;
        v->addWidget(map_[u]);
    }
    auto *h = new QHBoxLayout;
    hold_ = new QCheckBox(tr("Hold the list"));
    auto *clr = new QPushButton(tr("Clear")), *sav = new QPushButton(tr("Save list..."));
    h->addWidget(hold_);
    h->addStretch(1);
    h->addWidget(sav);
    h->addWidget(clr);
    v->addLayout(h);
    log_ = new QPlainTextEdit;
    log_->setReadOnly(true);
    log_->setMaximumBlockCount(5000);
    log_->setMinimumHeight(120);
    log_->setPlaceholderText(tr("Every sector the test PC reads or writes is listed here."));
    v->addWidget(log_, 1);
    connect(clr, &QPushButton::clicked, this, [this] { log_->clear(); for (auto *m : map_) m->clear(); n_[0] = n_[1] = n_[2] = 0; refresh(); });
    connect(sav, &QPushButton::clicked, this, [this] {
        const QString f = QFileDialog::getSaveFileName(this, tr("Save list"), "floppy.txt", "Text (*.txt)");
        QFile o(f);
        if (!f.isEmpty() && o.open(QIODevice::WriteOnly | QIODevice::Text)) o.write(log_->toPlainText().toUtf8());
    });
    connect(srv_, &DiskServer::sector, this, [this](int u, bool w, int lba, bool ok) {
        int c = 80, hd = 2, sp = 18;
        DiskServer::floppySize(QFileInfo(srv_->file(u)).size(), &c, &hd, &sp);
        const int cyl = lba / (hd * sp), head = lba / sp % hd, sec = lba % sp + 1;
        n_[!ok ? 2 : w]++;
        map_[u & 1]->hit(cyl, head, w, ok);
        if (!hold_->isChecked()) log_->appendPlainText(QString("%1  %2:  %3  track %4  side %5  sector %6  (%7)%8").arg(QDateTime::currentDateTime().toString("HH:mm:ss.zzz"), u ? "B" : "A", w ? "write" : "read ")
                                       .arg(cyl, 2).arg(head).arg(sec, 2).arg(lba, 4).arg(ok ? "" : "  ERROR"));
    });
    connect(srv_, &DiskServer::statusChanged, this, &FloppyDebug::refresh);
    connect(srv_, &DiskServer::stateChanged, this, &FloppyDebug::refresh);
    auto *t = new QTimer(this);                       // fades the squares
    connect(t, &QTimer::timeout, this, [this] { if (isVisible()) for (auto *m : map_) m->update(); });
    t->start(500);
    refresh();
}

void FloppyDebug::refresh()
{
    const auto &s = srv_->status();
    map_[0]->setHead(s.cyl[0]);
    map_[1]->setHead(s.cyl[1]);
    if (!srv_->running()) { line_->clear(); return; }
    line_->setText(tr("Controller at %1, IRQ %2.  Motor A %3, B %4.  Heads on track %5 and %6.  Card: %7 read, %8 written, %9 commands with an error.")
                       .arg(s.cfg.options & AOP_SO_FDC370 ? "370" : "3F0").arg(s.cfg.fdc_irq).arg(s.motors & 1 ? tr("on") : tr("off"), s.motors & 2 ? tr("on") : tr("off"))
                       .arg(s.cyl[0]).arg(s.cyl[1]).arg(s.reads).arg(s.writes).arg(s.errors));
}
