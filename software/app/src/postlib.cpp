#include "postlib.h"
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTableWidget>
#include <QTextStream>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#ifdef ATXOVP_HAVE_QTPDF
#include <QPdfDocument>
#include <QPdfPageNavigator>
#include <QPdfView>
#endif

QString PostRef::title() const
{
    if (!section.isEmpty()) return QFileInfo(base).fileName() + ": " + section;
    QString t = vendor.isEmpty() ? QFileInfo(base).fileName() : vendor + (bios.isEmpty() ? QString() : " - " + bios);
    if (csv.isEmpty()) t += QObject::tr("  (no CSV yet)");
    return t;
}

QString PostLibrary::defaultFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/ATX OVP/post-codes";
}
QString PostLibrary::folder()
{
    // User's own folder if set / filled, else the guides shipped next to the exe (post-codes/, user 2026-12-05)
    const QString s = QSettings().value("postlib/folder").toString();
    if (!s.isEmpty()) return s;
    const QString d = defaultFolder();
    if (!QDir(d).entryList({"*.csv", "*.CSV"}, QDir::Files).isEmpty()) return d;
    const QString b = QCoreApplication::applicationDirPath() + "/post-codes";
    return QDir(b).exists() ? b : d;
}
void PostLibrary::setFolder(const QString &f) { QSettings().setValue("postlib/folder", f); }

static QStringList splitCsv(const QString &line)
{
    QStringList out;
    QString cur;
    bool q = false;
    for (int i = 0; i < line.size(); i++) {
        const QChar c = line[i];
        if (c == '"') { if (q && i + 1 < line.size() && line[i + 1] == '"') { cur += '"'; i++; } else q = !q; }
        else if (c == ',' && !q) { out << cur.trimmed(); cur.clear(); }
        else cur += c;
    }
    out << cur.trimmed();
    return out;
}

static int parseHex(QString s, bool *ok)
{
    s = s.trimmed();
    if (s.startsWith("0x", Qt::CaseInsensitive)) s = s.mid(2);
    if (s.endsWith('h', Qt::CaseInsensitive)) s.chop(1);
    return s.toInt(ok, 16);
}

bool PostLibrary::loadCsv(PostRef &r)
{
    r.codes.clear();
    r.beepCodes.clear();
    auto read = [&](const QString &path, bool beeps) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
        QTextStream ts(&f);
        while (!ts.atEnd()) {
            const QString line = ts.readLine().trimmed();
            if (line.isEmpty()) continue;
            if (line.startsWith('#')) {
                const QString h = line.mid(1).trimmed();
                const int c = h.indexOf(':');
                if (c > 0 && !beeps) {
                    const QString k = h.left(c).trimmed().toLower(), v = h.mid(c + 1).trimmed();
                    if (k == "vendor") r.vendor = v; else if (k == "bios") r.bios = v; else if (k == "port") r.port = v;
                }
                continue;
            }
            const QStringList f2 = splitCsv(line);
            if (f2.size() < 2) continue;
            const int page = f2.size() >= 3 ? f2[2].toInt() : 0;
            if (beeps) {
                if (f2[0].compare("pattern", Qt::CaseInsensitive) == 0) continue;
                r.beepCodes[f2[0].toUpper()] = {f2[1], page};
            } else {
                bool ok = false;
                const int code = parseHex(f2[0], &ok);
                if (ok && code >= 0 && code <= 0xFFFF) r.codes[code] = {f2[1], page};   // header row 'code' fails parse
            }
        }
        return true;
    };
    bool any = false;
    if (!r.csv.isEmpty()) any |= read(r.csv, false);
    if (!r.beeps.isEmpty()) any |= read(r.beeps, true);
    return any;
}

static QString firstLine(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return {};
    QString l = QString::fromUtf8(f.readLine()).trimmed();
    if (l.startsWith(QChar(0xFEFF))) l.remove(0, 1);
    return l;
}

QString PostLibrary::beepKey(QString t)
{
    static const char *words[] = {"one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten"};
    t = t.trimmed().toLower();
    for (int i = 0; i < 10; i++) t.replace(QRegularExpression(QString("\\b%1\\b").arg(words[i])), QString::number(i + 1));
    static const QRegularExpression grp("^\\s*(\\d+)s?(\\s*-\\s*\\d+s?)+\\s*$");
    if (grp.match(t).hasMatch()) { t.remove('s'); t.remove(' '); return t; }   // Phoenix groups
    static const QRegularExpression part("(\\d+)\\s*\\.?\\s*(long|short)");
    int l = 0, sh = 0;
    auto it = part.globalMatch(t);
    bool any = false;
    while (it.hasNext()) {
        const auto m = it.next();
        any = true;
        (m.captured(2) == "long" ? l : sh) += m.captured(1).toInt();
    }
    if (!any) {
        static const QRegularExpression ls("^(\\d+)\\s*([ls])$");
        const auto m = ls.match(t.remove(' '));
        if (!m.hasMatch()) return t.toUpper();
        return m.captured(1) + m.captured(2).toUpper();
    }
    return (l ? QString("%1L").arg(l) : QString()) + (sh ? QString("%1S").arg(sh) : QString());
}

// "PCA p.7 KW p.7 text...QG p.10 text..." -> first source's text
static QString primaryMeaning(const QString &full)
{
    static const QRegularExpression tag("(?:PCA|KW|QG|KQ62|KQ|ST)\\s*p\\.\\s*[0-9]+(?:\\s*[-–]\\s*[0-9]+)?");
    const QStringList parts = full.split(tag);
    for (const QString &p : parts) {
        const QString t = p.trimmed();
        if (t.size() > 2) return t.left(160);
    }
    return full.left(160);
}

static QVector<int> parseCodes(QString c)
{
    QVector<int> out;
    c = c.trimmed();
    const QStringList r = c.split(QRegularExpression("\\s*[~–]\\s*"));
    bool ok1 = false, ok2 = false;
    if (r.size() == 2) {
        const int a = r[0].toInt(&ok1, 16), b = r[1].toInt(&ok2, 16);
        if (ok1 && ok2 && r[0].size() <= 4 && r[1].size() <= 4 && b >= a && b - a < 256)
            for (int x = a; x <= b; x++) out << x;
        return out;
    }
    if (c.size() <= 4) { const int a = c.toInt(&ok1, 16); if (ok1) out << a; }
    return out;
}

QVector<PostRef> PostLibrary::loadGuide(const QString &csvPath, const QString &pdfPath)
{
    QVector<PostRef> out;
    QFile f(csvPath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return out;
    QTextStream ts(&f);
    ts.setEncoding(QStringConverter::Utf8);
    QString section, kind;   // kind: "code" / "beep" / ""
    QMap<QString, QMap<QString, QPair<QString, int>>> beepsByVendor;
    const QString base = QFileInfo(csvPath).absolutePath() + "/" + QFileInfo(csvPath).completeBaseName();
    bool first = true;
    while (!ts.atEnd()) {
        QString line = ts.readLine();
        if (first) { first = false; continue; }   // "Section,Col1,..."
        const QStringList c = splitCsv(line);
        if (c.size() < 3) continue;
        if (c[0] != section) {   // new section: its first row is the column header
            section = c[0];
            const QString h1 = c[1].toLower(), h2 = c[2].toLower();
            kind = h1 == "code" && (h2.contains("meaning") || h2.contains("description")) ? "code"
                 : (h1 == "beeps" || h1 == "pattern") ? "beep" : "";
            if (kind == "code" && !section.contains("Quick index", Qt::CaseInsensitive)) {
                PostRef r;
                r.base = base;
                r.csv = csvPath;
                r.pdf = pdfPath;
                r.section = section;
                r.port = "80";
                for (const char *v : {"Award", "AMI", "Phoenix", "Insyde", "IBM"})
                    if (section.contains(v)) { r.vendor = v; break; }
                if (r.vendor.isEmpty()) r.vendor = section;
                out << r;
            } else if (kind == "code") kind = "";
            continue;
        }
        if (kind == "code") {
            const QString full = c.size() >= 4 && !c[3].isEmpty() && c[2].size() < 12 ? c[2] + " " + c[3] : c[2];
            for (int code : parseCodes(c[1])) {
                if (out.last().codes.contains(code)) continue;
                out.last().codes[code] = {primaryMeaning(full), 0};
                out.last().detail[code] = full;
            }
        } else if (kind == "beep") {
            QString vendor;
            for (const char *v : {"Award", "AMI", "Phoenix", "Insyde", "IBM"})
                if (section.contains(v)) { vendor = v; break; }
            const QString key = beepKey(c[1]);
            if (key.isEmpty() || c[1].contains("no beep", Qt::CaseInsensitive)) continue;
            beepsByVendor[vendor][key] = {primaryMeaning(c[2]), 0};
            if (c.size() >= 5 && !c[3].isEmpty() && !c[4].isEmpty() && section.contains("short-pattern")) {
                const QString k2 = beepKey(c[3]);   // two pattern/meaning pairs per row in that table
                if (!k2.isEmpty()) beepsByVendor[vendor][k2] = {primaryMeaning(c[4]), 0};
            }
        }
    }
    for (auto it = beepsByVendor.cbegin(); it != beepsByVendor.cend(); ++it) {
        bool attached = false;
        for (PostRef &r : out)
            if (r.vendor == it.key()) { for (auto b = it->cbegin(); b != it->cend(); ++b) r.beepCodes.insert(b.key(), b.value()); attached = true; break; }
        if (!attached) {   // beeps only (e.g. IBM)
            PostRef r;
            r.base = base; r.csv = csvPath; r.pdf = pdfPath; r.vendor = it.key();
            r.section = it.key().isEmpty() ? QObject::tr("beep codes") : it.key() + QObject::tr(" BIOS beeps");
            r.beepCodes = it.value();
            out << r;
        }
    }
    return out;
}

QVector<PostRef> PostLibrary::scan(const QString &folder)
{
    QVector<PostRef> out;
    QDir d(folder);
    QMap<QString, PostRef> by;
    for (const QFileInfo &fi : d.entryInfoList({"*.csv", "*.CSV"}, QDir::Files, QDir::Name)) {   // multi-section guides first
        if (!firstLine(fi.absoluteFilePath()).startsWith("Section,")) continue;
        QString pdf = d.absoluteFilePath(fi.completeBaseName() + ".pdf");
        if (!QFileInfo::exists(pdf)) pdf.clear();
        out += loadGuide(fi.absoluteFilePath(), pdf);
        by[fi.completeBaseName().toLower()].base = "#guide";   // mark: handled
    }
    for (const QFileInfo &fi : d.entryInfoList({"*.pdf", "*.PDF", "*.csv", "*.CSV"}, QDir::Files, QDir::Name)) {
        QString b = fi.completeBaseName();
        if (by.value(b.toLower()).base == "#guide") continue;
        const bool isBeeps = b.endsWith("_beeps", Qt::CaseInsensitive);
        if (isBeeps) b.chop(6);
        PostRef &r = by[b.toLower()];
        r.base = d.absoluteFilePath(b);
        const QString ext = fi.suffix().toLower();
        if (ext == "pdf") r.pdf = fi.absoluteFilePath();
        else if (isBeeps) r.beeps = fi.absoluteFilePath();
        else r.csv = fi.absoluteFilePath();
    }
    for (auto it = by.begin(); it != by.end(); ++it) {
        if (it->base == "#guide") continue;
        loadCsv(it.value());
        out << it.value();
    }
    return out;
}

QString PostLibrary::extractDraft(const QString &pdfPath, int *found)
{
    *found = 0;
#ifdef ATXOVP_HAVE_QTPDF
    QPdfDocument doc;
    if (doc.load(pdfPath) != QPdfDocument::Error::None) return {};
    // "01  Processor test" / "01h - Processor test" / "0x01: Processor test" at the start of a line
    static const QRegularExpression re("^\\s*(?:0x)?([0-9A-Fa-f]{2})[hH]?\\s*[-:.)]?\\s+(\\S.{2,})$");
    QString csv = "# vendor: \n# bios: \n# port: 80\n# draft extracted from " + QFileInfo(pdfPath).fileName() +
                  " - CHECK every line\ncode,meaning,page\n";
    for (int p = 0; p < doc.pageCount(); p++) {
        const QStringList lines = doc.getAllText(p).text().split('\n');
        for (const QString &l : lines) {
            const auto m = re.match(l);
            if (!m.hasMatch()) continue;
            QString meaning = m.captured(2).simplified();
            meaning.replace('"', "'");
            csv += QString("%1,\"%2\",%3\n").arg(m.captured(1).toUpper(), meaning).arg(p + 1);
            (*found)++;
        }
    }
    return *found ? csv : QString();
#else
    Q_UNUSED(pdfPath);
    return {};
#endif
}

// ------------------------------------------------------------------ dialog
PostLibraryDialog::PostLibraryDialog(QWidget *parent) : QDialog(parent)
{
    setWindowTitle(tr("POST code library"));
    setWindowFlag(Qt::WindowMaximizeButtonHint);
    resize(1250, 820);
    auto *v = new QVBoxLayout(this);
    auto *top = new QHBoxLayout;
    folderLbl_ = new QLabel;
    top->addWidget(folderLbl_, 1);
    auto *chg = new QPushButton(tr("Change folder..."));
    auto *opn = new QPushButton(tr("Open folder"));
    auto *rs = new QPushButton(tr("Rescan"));
    top->addWidget(chg);
    top->addWidget(opn);
    top->addWidget(rs);
    v->addLayout(top);
    connect(chg, &QPushButton::clicked, this, [this] {
        const QString f = QFileDialog::getExistingDirectory(this, tr("POST code folder"), PostLibrary::folder());
        if (!f.isEmpty()) { PostLibrary::setFolder(f); rescan(); }
    });
    connect(opn, &QPushButton::clicked, this, [] {
        QDir().mkpath(PostLibrary::folder());
        QDesktopServices::openUrl(QUrl::fromLocalFile(PostLibrary::folder()));
    });
    connect(rs, &QPushButton::clicked, this, &PostLibraryDialog::rescan);

    auto *split = new QSplitter;
    auto *left = new QWidget;
    auto *lv = new QVBoxLayout(left);
    lv->setContentsMargins(0, 0, 0, 0);
    list_ = new QListWidget;
    lv->addWidget(list_, 1);
    info_ = new QLabel;
    info_->setWordWrap(true);
    lv->addWidget(info_);
    useBtn_ = new QPushButton(tr("Use for decoding"));
    useBtn_->setObjectName("primary");
    extractBtn_ = new QPushButton(tr("Extract draft table from PDF..."));
    openBtn_ = new QPushButton(tr("Open PDF externally"));
    lv->addWidget(useBtn_);
    lv->addWidget(extractBtn_);
    lv->addWidget(openBtn_);
    codes_ = new QTableWidget(0, 3);
    codes_->setHorizontalHeaderLabels({tr("Code"), tr("Meaning"), tr("Page")});
    codes_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    codes_->verticalHeader()->hide();
    codes_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    codes_->setSelectionBehavior(QAbstractItemView::SelectRows);
    lv->addWidget(codes_, 2);
    split->addWidget(left);

    viewStack_ = new QStackedWidget;
    auto *noView = new QLabel(tr("No PDF for this entry, or this build has no built-in PDF viewer.\n"
                                 "Use 'Open PDF externally'."));
    noView->setAlignment(Qt::AlignCenter);
    viewStack_->addWidget(noView);
#ifdef ATXOVP_HAVE_QTPDF
    doc_ = new QPdfDocument(this);
    view_ = new QPdfView;
    view_->setDocument(doc_);
    view_->setPageMode(QPdfView::PageMode::MultiPage);
    view_->setZoomMode(QPdfView::ZoomMode::FitToWidth);
    viewStack_->addWidget(view_);
#endif
    split->addWidget(viewStack_);
    split->setStretchFactor(0, 0);
    split->setStretchFactor(1, 1);
    split->setSizes({430, 820});
    v->addWidget(split, 1);

    connect(list_, &QListWidget::currentRowChanged, this, &PostLibraryDialog::select);
    connect(codes_, &QTableWidget::cellClicked, this, [this](int r, int) {
        auto *pg = codes_->item(r, 2);
        if (pg && pg->text().toInt() > 0) { openPage(pg->text().toInt()); return; }
        const int row = list_->currentRow();
        bool ok = false;
        const int code = codes_->item(r, 0)->text().toInt(&ok, 16);
        if (row >= 0 && row < refs_.size() && ok) openPage(findPage(refs_[row], code));
    });
    connect(useBtn_, &QPushButton::clicked, this, [this] {
        const int r = list_->currentRow();
        if (r < 0 || r >= refs_.size()) return;
        if (refs_[r].codes.isEmpty() && refs_[r].beepCodes.isEmpty()) {
            QMessageBox::information(this, tr("No table"), tr("This entry has no CSV yet. Make one next to the PDF "
                                                              "(same name, .csv) or use 'Extract draft table'."));
            return;
        }
        emit useForDecoding(refs_[r]);
    });
    connect(openBtn_, &QPushButton::clicked, this, [this] {
        const int r = list_->currentRow();
        if (r >= 0 && r < refs_.size() && !refs_[r].pdf.isEmpty()) QDesktopServices::openUrl(QUrl::fromLocalFile(refs_[r].pdf));
    });
    connect(extractBtn_, &QPushButton::clicked, this, [this] {
        const int r = list_->currentRow();
        if (r < 0 || r >= refs_.size() || refs_[r].pdf.isEmpty()) return;
        int n = 0;
        const QString csv = PostLibrary::extractDraft(refs_[r].pdf, &n);
        if (csv.isEmpty()) {
            QMessageBox::information(this, tr("Extract"), tr("No code lines found. The PDF is probably scanned (no text) "
                                                             "or uses a table layout this cannot read. Convert it once "
                                                             "with Claude: paste the PDF and ask for this CSV format."));
            return;
        }
        const QString out = refs_[r].base + (refs_[r].csv.isEmpty() ? ".csv" : "_draft.csv");
        QFile f(out);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return;
        f.write(csv.toUtf8());
        f.close();
        QMessageBox::information(this, tr("Extract"), tr("%1 lines written to\n%2\n\nCheck it (and fill in vendor / BIOS) "
                                                         "before relying on it.").arg(n).arg(QDir::toNativeSeparators(out)));
        rescan();
    });
    rescan();
}

QString PostLibraryDialog::currentBase() const
{
    const int r = list_->currentRow();
    return r >= 0 && r < refs_.size() ? refs_[r].key() : QString();
}

int PostLibraryDialog::findPage(const PostRef &r, int code)
{
#ifdef ATXOVP_HAVE_QTPDF
    if (r.pdf.isEmpty() || r.section.isEmpty()) return 0;
    if (pageTextPdf_ != r.pdf) {
        pageText_.clear();
        QPdfDocument d;
        if (d.load(r.pdf) != QPdfDocument::Error::None) return 0;
        for (int p = 0; p < d.pageCount(); p++) pageText_ << d.getAllText(p).text();
        pageTextPdf_ = r.pdf;
    }
    const QString head = r.section.left(28).simplified();
    int start = -1;
    for (int p = 0; p < pageText_.size() && start < 0; p++)
        for (const QString &l : pageText_[p].split('\n'))
            if (l.simplified().startsWith(head) && !l.contains("....")) { start = p; break; }   // not the contents page
    if (start < 0) return 0;
    if (code < 0) return start + 1;
    const QRegularExpression re(QString("(^|\\n)\\s*%1(\\s|~|$)").arg(code, 2, 16, QChar('0')),
                                QRegularExpression::CaseInsensitiveOption);
    for (int p = start; p < pageText_.size() && p < start + 20; p++)
        if (re.match(pageText_[p]).hasMatch()) return p + 1;
    return start + 1;
#else
    Q_UNUSED(r); Q_UNUSED(code);
    return 0;
#endif
}

void PostLibraryDialog::rescan()
{
    const QString cur = currentBase();
    QDir().mkpath(PostLibrary::folder());
    folderLbl_->setText(tr("Folder: %1").arg(QDir::toNativeSeparators(PostLibrary::folder())));
    refs_ = PostLibrary::scan(PostLibrary::folder());
    list_->clear();
    int sel = 0;
    for (int i = 0; i < refs_.size(); i++) {
        list_->addItem(refs_[i].title());
        if (refs_[i].key() == cur) sel = i;
    }
    if (refs_.isEmpty()) {
        info_->setText(tr("Empty. Put each BIOS reference PDF here with a same-name .csv (code,meaning,page; header "
                          "lines '# vendor:', '# bios:', '# port:'), optional _beeps.csv (pattern,meaning,page)."));
        codes_->setRowCount(0);
        viewStack_->setCurrentIndex(0);
    } else {
        list_->setCurrentRow(sel);
    }
}

void PostLibraryDialog::select(int row)
{
    if (row < 0 || row >= refs_.size()) return;
    const PostRef &r = refs_[row];
    info_->setText(tr("%1 POST codes, %2 beep codes, port %3\nPDF: %4\nCSV: %5")
                       .arg(r.codes.size()).arg(r.beepCodes.size()).arg(r.port.isEmpty() ? "80" : r.port)
                       .arg(r.pdf.isEmpty() ? tr("missing") : QFileInfo(r.pdf).fileName())
                       .arg(r.csv.isEmpty() ? tr("missing") : QFileInfo(r.csv).fileName()));
    codes_->setRowCount(0);
    for (auto it = r.codes.cbegin(); it != r.codes.cend(); ++it) {
        const int n = codes_->rowCount();
        codes_->insertRow(n);
        codes_->setItem(n, 0, new QTableWidgetItem(QString("%1").arg(it.key(), 2, 16, QChar('0')).toUpper()));
        auto *m = new QTableWidgetItem(it.value().first);
        m->setToolTip(r.detail.value(it.key(), it.value().first));
        codes_->setItem(n, 1, m);
        codes_->setItem(n, 2, new QTableWidgetItem(it.value().second ? QString::number(it.value().second) : QString()));
    }
    for (auto it = r.beepCodes.cbegin(); it != r.beepCodes.cend(); ++it) {
        const int n = codes_->rowCount();
        codes_->insertRow(n);
        codes_->setItem(n, 0, new QTableWidgetItem(tr("beep %1").arg(it.key())));
        codes_->setItem(n, 1, new QTableWidgetItem(it.value().first));
        codes_->setItem(n, 2, new QTableWidgetItem(QString()));
    }
    extractBtn_->setEnabled(!r.pdf.isEmpty());
    openBtn_->setEnabled(!r.pdf.isEmpty());
#ifdef ATXOVP_HAVE_QTPDF
    if (!r.pdf.isEmpty() && doc_->load(r.pdf) == QPdfDocument::Error::None) {
        viewStack_->setCurrentIndex(1);
        if (!r.section.isEmpty()) openPage(findPage(r, -1));   // jump to the section
        return;
    }
#endif
    viewStack_->setCurrentIndex(0);
}

void PostLibraryDialog::openPage(int page)
{
#ifdef ATXOVP_HAVE_QTPDF
    if (page > 0 && viewStack_->currentIndex() == 1)   // deferred: the view must be laid out before it can scroll
        QTimer::singleShot(60, this, [this, page] { view_->pageNavigator()->jump(page - 1, {}, view_->zoomFactor()); });
#else
    Q_UNUSED(page);
#endif
}

void PostLibraryDialog::showCode(const QString &key, int code)
{
    for (int i = 0; i < refs_.size(); i++)
        if (refs_[i].key() == key) {
            list_->setCurrentRow(i);
            const auto it = refs_[i].codes.constFind(code);
            for (int r = 0; r < codes_->rowCount(); r++)
                if (codes_->item(r, 0)->text().toInt(nullptr, 16) == code) { codes_->selectRow(r); codes_->scrollToItem(codes_->item(r, 0)); }
            if (it != refs_[i].codes.cend()) openPage(it->second ? it->second : findPage(refs_[i], code));
            return;
        }
}
