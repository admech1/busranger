#include "docspanel.h"
#include <QDesktopServices>
#include <QDir>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QSettings>
#include <QSplitter>
#include <QStandardPaths>
#include <QUrl>
#include <QVBoxLayout>

namespace {
const struct { const char *dir, *name; } kKinds[] = {
    {"user-guide", QT_TRANSLATE_NOOP("DocsPanel", "User guide")}, {"schematics", QT_TRANSLATE_NOOP("DocsPanel", "Schematics")},
    {"pcb-layout", QT_TRANSLATE_NOOP("DocsPanel", "PCB layout")}, {"block-diagram", QT_TRANSLATE_NOOP("DocsPanel", "Block diagram")},
    {"theory-of-operation", QT_TRANSLATE_NOOP("DocsPanel", "Theory of operation")}, {"pinouts", QT_TRANSLATE_NOOP("DocsPanel", "Pinouts and connectors")},
    {"parts-list", QT_TRANSLATE_NOOP("DocsPanel", "Parts list")}, {"power-on-test", QT_TRANSLATE_NOOP("DocsPanel", "Power-on test")},
    {"troubleshooting", QT_TRANSLATE_NOOP("DocsPanel", "Troubleshooting")}, {"firmware", QT_TRANSLATE_NOOP("DocsPanel", "Firmware and FPGA")},
    {"other", QT_TRANSLATE_NOOP("DocsPanel", "Other")}};
const QStringList kTypes{"pdf", "png", "jpg", "jpeg", "svg", "md", "txt"};

QString problem(const QString &fn)                     // empty = accepted. A renamed file is noticed as well
{
    const QFileInfo fi(fn);
    const QString x = fi.suffix().toLower();
    if (fi.isDir()) return DocsPanel::tr("is a folder");
    if (!kTypes.contains(x)) return DocsPanel::tr("this file type is not accepted");
    QFile f(fn);
    if (!f.open(QIODevice::ReadOnly)) return f.errorString();
    const QByteArray b = f.read(4096);
    if (b.isEmpty()) return DocsPanel::tr("is empty");
    const bool ok = x == "pdf" ? b.left(1024).contains("%PDF-") : x == "png" ? b.startsWith("\x89PNG") : x.startsWith("jp") ? b.startsWith("\xFF\xD8\xFF")
                  : b.startsWith("\xFF\xFE") || b.startsWith("\xFE\xFF") || !b.contains('\0');       // svg, md, txt: text
    return ok ? QString() : DocsPanel::tr("is not really a %1 file").arg(x.toUpper());
}
}

QStringList DocsPanel::kinds() { QStringList l; for (const auto &k : kKinds) l << tr(k.name); return l; }
QString DocsPanel::accepted() { return "PDF, PNG, JPG, SVG, Markdown (MD), TXT"; }
QString DocsPanel::folder(int k) { return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/documents/" + kKinds[k].dir; }
QString DocsPanel::message() const { return msg_->text(); }
int DocsPanel::count(int k) const { return int(QDir(folder(k)).entryList(QDir::Files).size()); }

DocsPanel::DocsPanel(QWidget *parent) : QWidget(parent)
{
    setAcceptDrops(true);
    auto *v = new QVBoxLayout(this);
    auto *s = new QSplitter;
    kinds_ = new QListWidget;
    kinds_->addItems(kinds());
    s->addWidget(kinds_);
    auto *r = new QWidget;
    auto *rv = new QVBoxLayout(r);
    rv->setContentsMargins(0, 0, 0, 0);
    empty_ = new QLabel;
    empty_->setObjectName("muted");
    empty_->setAlignment(Qt::AlignCenter);
    empty_->setWordWrap(true);
    files_ = new QListWidget;
    rv->addWidget(empty_, 1);
    rv->addWidget(files_, 1);
    s->addWidget(r);
    s->setStretchFactor(1, 1);
    s->setSizes({190, 400});
    v->addWidget(s, 1);
    auto *h = new QHBoxLayout;
    auto *imp = new QPushButton(tr("Import..."));
    imp->setObjectName("primary");
    open_ = new QPushButton(tr("Open"));
    remove_ = new QPushButton(tr("Remove"));
    auto *types = new QLabel(tr("Accepted: %1").arg(accepted()));
    types->setObjectName("muted");
    types->setWordWrap(true);
    h->addWidget(imp);
    h->addWidget(types, 1);
    h->addWidget(open_);
    h->addWidget(remove_);
    v->addLayout(h);
    msg_ = new QLabel;
    msg_->setWordWrap(true);
    msg_->setStyleSheet("color:#FFB040;");
    v->addWidget(msg_);
    connect(kinds_, &QListWidget::currentRowChanged, this, [this] { msg_->clear(); refresh(); });
    connect(files_, &QListWidget::currentRowChanged, this, [this](int i) { open_->setEnabled(i >= 0); remove_->setEnabled(i >= 0); });
    connect(imp, &QPushButton::clicked, this, [this] {
        const QStringList f = QFileDialog::getOpenFileNames(this, tr("Import into %1").arg(kinds_->currentItem()->text()), QSettings().value("docs/dir").toString(),
                                                            tr("Accepted files (*.pdf *.png *.jpg *.jpeg *.svg *.md *.txt)"));
        if (f.isEmpty()) return;
        QSettings().setValue("docs/dir", QFileInfo(f[0]).path());
        take(f);
    });
    const auto open = [this] { if (!current().isEmpty() && !QDesktopServices::openUrl(QUrl::fromLocalFile(current()))) msg_->setText(tr("This computer has no program for this file type.")); };
    connect(open_, &QPushButton::clicked, this, open);
    connect(files_, &QListWidget::itemActivated, this, open);
    connect(remove_, &QPushButton::clicked, this, [this] {
        const QString f = current();
        if (f.isEmpty() || QMessageBox::question(this, tr("Remove"), tr("Remove %1 from the documentation? Only this program's copy is deleted.").arg(QFileInfo(f).fileName())) != QMessageBox::Yes) return;
        QFile::remove(f);
        refresh();
        emit changed();
    });
    kinds_->setCurrentRow(0);
}

void DocsPanel::select(int k) { kinds_->setCurrentRow(k); }
QString DocsPanel::current() const { return files_->currentItem() ? folder(kinds_->currentRow()) + "/" + files_->currentItem()->text() : QString(); }

void DocsPanel::refresh()
{
    const int k = std::max(0, kinds_->currentRow());
    for (int i = 0; i < kinds_->count(); i++) {
        const int n = count(i);
        kinds_->item(i)->setText(n ? QString("%1 (%2)").arg(kinds()[i]).arg(n) : kinds()[i]);
        kinds_->item(i)->setForeground(n ? QColor(0xE6, 0xE8, 0xEB) : QColor(0x8A, 0x90, 0x99));
    }
    files_->clear();
    files_->addItems(QDir(folder(k)).entryList(QDir::Files, QDir::Name | QDir::IgnoreCase));
    if (files_->count()) files_->setCurrentRow(0);
    files_->setVisible(files_->count());
    empty_->setVisible(!files_->count());
    empty_->setText(tr("%1: not added yet.\n\nImport a file, or drop it here.").arg(kinds()[k]));
    open_->setEnabled(files_->count());
    remove_->setEnabled(files_->count());
}

QStringList DocsPanel::import(int k, const QStringList &files)
{
    QStringList bad;
    QDir().mkpath(folder(k));
    for (const QString &fn : files) {
        const QFileInfo fi(fn);
        QString e = problem(fn);
        QString to = folder(k) + "/" + fi.fileName();
        if (e.isEmpty() && QFileInfo(to) != fi) {
            for (int i = 2; QFile::exists(to); i++) to = folder(k) + "/" + fi.completeBaseName() + QString(" (%1).").arg(i) + fi.suffix();
            QFile f(fn);
            if (!f.copy(to)) e = f.errorString();
        }
        if (!e.isEmpty()) bad << tr("%1: %2").arg(fi.fileName(), e);
    }
    refresh();
    emit changed();
    return bad;
}

void DocsPanel::take(const QStringList &files)
{
    const QStringList bad = import(std::max(0, kinds_->currentRow()), files);
    msg_->setText(bad.isEmpty() ? QString() : tr("Not imported: %1. Accepted: %2.").arg(bad.join("; "), accepted()));
}

void DocsPanel::dragEnterEvent(QDragEnterEvent *e) { if (e->mimeData()->hasUrls()) e->acceptProposedAction(); }
void DocsPanel::dropEvent(QDropEvent *e)
{
    QStringList l;
    for (const QUrl &u : e->mimeData()->urls()) if (u.isLocalFile()) l << u.toLocalFile();
    if (!l.isEmpty()) take(l);
    e->acceptProposedAction();
}
