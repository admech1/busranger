#include "fatimage.h"                         // before Qt, which makes "slots" a macro
#include "folderdisk.h"
#include "hddserver.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QCursor>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QThread>

static const int kMaxFiles = 20000, kMaxDepth = 24, kMaxMb = 504;
static qint64 nowMs() { return QDateTime::currentMSecsSinceEpoch(); }
static QString markOf(const QString &image) { return image + ".unsaved"; }
static QString sha(const char *d, size_t n) { return QCryptographicHash::hash(QByteArrayView(d, qsizetype(n)), QCryptographicHash::Sha1).toHex(); }
static QString shaOf(const QString &file)
{
    QFile f(file);
    QCryptographicHash h(QCryptographicHash::Sha1);
    return f.open(QIODevice::ReadOnly) && h.addData(&f) ? QString(h.result().toHex()) : QString();
}
static std::filesystem::path fsPath(const QString &s) { return std::filesystem::path(s.toStdU16String()); }

QString FolderDisk::place() { return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/folder-disk"; }
QStringList FolderDisk::copies() { return {place() + "/copy1.img", place() + "/copy2.img"}; }
bool FolderDisk::isCopy(const QString &f) { return !f.isEmpty() && QFileInfo(f).absolutePath() == QFileInfo(place() + "/x").absolutePath(); }
QString FolderDisk::name(const QString &f)
{
    const QString d = QSettings().value("hdd/folder").toString();
    return isCopy(f) && !d.isEmpty() ? QDir::toNativeSeparators(QDir(d).dirName().isEmpty() ? d : QDir(d).dirName()) : QFileInfo(f).fileName();
}

// The folder next to the chosen one; for a whole drive, or where nothing can be made, in Documents
static QString savesFor(const QString &folder)
{
    const QDir d(folder);
    const QString up = QFileInfo(folder).absolutePath(), n = d.dirName().isEmpty() ? QString(folder).remove(QRegularExpression("[^A-Za-z0-9]")) : d.dirName();
    return QDir::cleanPath((d.isRoot() || !QFileInfo(up).isWritable() ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) : up) + "/" + FolderDisk::tr("%1 from test PC").arg(n));
}

bool FolderDisk::List::load(const QString &image)
{
    QFile f(image + ".list");
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object(), l = o["files"].toObject();
    folder = o["folder"].toString(); saves = o["saves"].toString();
    sig = QByteArray::fromHex(o["sig"].toString().toLatin1()); savesSig = QByteArray::fromHex(o["saves_sig"].toString().toLatin1());
    for (auto i = l.begin(); i != l.end(); ++i) files[i.key()] = i.value().toString();
    return ok = !saves.isEmpty();
}

bool FolderDisk::List::store(const QString &image) const
{
    QJsonObject l;
    for (auto i = files.begin(); i != files.end(); ++i) l[i.key()] = i.value();
    QSaveFile f(image + ".list");
    return f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(QJsonObject{{"folder", folder}, {"saves", saves}, {"sig", QString(sig.toHex())}, {"saves_sig", QString(savesSig.toHex())}, {"files", l}}).toJson(QJsonDocument::Compact)) > 0 && f.commit();
}

FolderDisk::FolderDisk(HddServer *srv, QObject *parent) : QObject(parent), srv_(srv)
{
    for (const QString &c : copies()) if (QFileInfo::exists(markOf(c))) marks_ << c;
    connect(srv_, &HddServer::sectors, this, [this](bool w, uint32_t, int, int bad) { if (w && !bad) wrote(); });
    clock_.setInterval(3000);
    connect(&clock_, &QTimer::timeout, this, &FolderDisk::look);
    connect(srv_, &HddServer::changed, this, [this] {
        if (folder_.isEmpty()) return;
        if (shown_ && !isCopy(srv_->file())) { stop(); return; }    // another image was opened, or this one closed
        watch();
        show();
    }, Qt::QueuedConnection);
}

FolderDisk::~FolderDisk()
{
    quit_ = true;
    if (job_) { job_->wait(); delete job_; job_ = nullptr; }
    quit_ = false;
    saveNow();
}

void FolderDisk::run(std::function<void()> work)
{
    job_ = QThread::create(std::move(work));
    connect(job_, &QThread::finished, this, [this, j = job_] { if (job_ == j) job_ = nullptr; j->deleteLater(); });
    job_->start(QThread::LowPriority);
}

bool FolderDisk::use(const QString &folder, QString *err)
{
    const QFileInfo i(folder);
    if (srv_->inUse()) { *err = tr("The test PC is using this hard disk. Switch the PC off first."); return false; }
    if (!i.isDir()) { *err = tr("This folder does not exist."); return false; }
    QDir().mkpath(place());
    const QString p = QFileInfo(place()).canonicalFilePath() + "/", f = QDir(i.absoluteFilePath()).absolutePath(), real = i.canonicalFilePath();
    if (p.startsWith(real.endsWith('/') ? real : real + "/", Qt::CaseInsensitive)) { *err = tr("This folder also holds the app's own files. Choose a smaller one."); return false; }
    stop();
    if (isCopy(srv_->file()) && !srv_->open({}, err)) return false;       // not the folder before under the new name
    folder_ = f;
    saves_ = savesFor(f);
    QSettings().setValue("hdd/folder", f);
    QSettings().setValue("hdd/saves", saves_);
    clock_.start();
    building_ = true;
    look();
    emit changed();
    return true;
}

void FolderDisk::stop()
{
    if (folder_.isEmpty()) return;
    if (job_) { job_->wait(); job_ = nullptr; }
    saveNow();
    turn_++;
    clock_.stop();
    folder_.clear(); saves_.clear(); next_.clear(); error_.clear(); saveError_.clear(); left_.clear(); unread_.clear();
    sig_.clear(); savesSig_.clear(); seen_.clear();
    saved_ = 0;
    stale_ = false;
    building_ = shown_ = false;
    first_ = true;
    files_ = 0; bytes_ = 0;
    QSettings().remove("hdd/folder");
    QSettings().remove("hdd/saves");
    emit changed();
}

void FolderDisk::resume()
{
    const QString f = QSettings().value("hdd/folder").toString(), last = QSettings().value("hdd/last").toString();
    if (f.isEmpty() || !folder_.isEmpty()) return;
    if (srv_->file().isEmpty() && isCopy(last) && QFileInfo::exists(last)) srv_->open(last, nullptr);     // the PC may still be using it
    folder_ = f;
    shown_ = isCopy(srv_->file());
    mine_ = shown_ ? srv_->file() : QString();
    held_ = QSettings().value("hdd/held").toString();               // the PC may have run on while the app was closed
    if (held_.isEmpty()) held_ = mine_;
    saves_ = QSettings().value("hdd/saves").toString();
    if (saves_.isEmpty()) QSettings().setValue("hdd/saves", saves_ = savesFor(f));
    if (List l; shown_ && l.load(mine_) && l.folder == f && l.saves == saves_) { sig_ = l.sig; savesSig_ = l.savesSig; first_ = false; }    // nothing to copy if nothing has changed
    building_ = true;
    clock_.start();
    look();
    emit changed();
}

void FolderDisk::watch()
{
    const QString was = held_;
    if (srv_->inUse()) held_ = srv_->file();
    else if (srv_->known()) held_.clear();
    if (held_ != was) QSettings().setValue("hdd/held", held_);
}

void FolderDisk::look()
{
    if (folder_.isEmpty()) return;
    watch();
    show();
    if (job_) return;
    const qint64 now = nowMs();
    for (const QString &c : std::as_const(marks_)) {
        if (now < retry_ || (c == srv_->file() && now - wrote_ < 2500)) continue;     // not in the middle of what the PC writes
        run([this, c, now, t = turn_] {
            const Saved r = save(c, quit_);
            QMetaObject::invokeMethod(this, [this, r, now, t] { took(r, now, t == turn_); if (r.error.isEmpty()) look(); }, Qt::QueuedConnection);
        });
        return;
    }
    run([this, f = folder_, p = saves_, t = turn_] {
        const Scan s = scan(f, p, quit_);
        QMetaObject::invokeMethod(this, [this, s, t] { if (t == turn_) scanned(s); }, Qt::QueuedConnection);
    });
}

// The folder, and over it what the test PC saved before. An empty folder: only the signature of the second one
FolderDisk::Scan FolderDisk::scan(const QString &folder, const QString &saves, const std::atomic_bool &quit)
{
    Scan s;
    if (!folder.isEmpty() && !QFileInfo(folder).isDir()) { s.error = tr("The folder is not there any more."); return s; }
    const auto all = [&](const QString &top, QByteArray &sig) {
        QList<Item> items;
        QCryptographicHash h(QCryptographicHash::Sha1);
        qint64 bytes = 0;
        const std::function<void(const QString &, const QString &, int)> walk = [&](const QString &dir, const QString &rel, int depth) {
            const auto l = QDir(dir).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDir::Name);
            for (const QFileInfo &i : l) {
                if (quit || !s.error.isEmpty()) return;
                const QString n = i.fileName(), r = rel + n;
                if (!n.compare("desktop.ini", Qt::CaseInsensitive) || !n.compare("thumbs.db", Qt::CaseInsensitive) || n == ".DS_Store") continue;
                if (top == folder && QDir::cleanPath(i.absoluteFilePath()) == saves) continue;
                if (i.isSymbolicLink() || i.isJunction() || (!i.isDir() && !i.isFile()) || (i.isDir() && depth >= kMaxDepth)) { s.left << r; continue; }   // links could lead round in a circle
                if (items.size() >= kMaxFiles) { s.error = tr("The folder has more than %L1 files. Choose a smaller one.").arg(kMaxFiles); return; }
                items << Item{i.absoluteFilePath(), r, i.isDir(), i.isDir() ? 0 : i.size()};
                h.addData(r.toUtf8());
                h.addData(QByteArray::number(i.isDir() ? -1 : i.size()) + " " + (i.isDir() ? QByteArray() : QByteArray::number(i.lastModified().toMSecsSinceEpoch())) + "\n");
                if (i.isDir()) { walk(i.absoluteFilePath(), r + "/", depth + 1); continue; }
                bytes += i.size();
                if (bytes > qint64(kMaxMb) * 1024 * 1024) s.error = tr("The folder is larger than %1 MB, the most an old PC can use. Choose a smaller one.").arg(kMaxMb);
            }
        };
        walk(top, {}, 0);
        sig = h.result();
        return items;
    };
    if (!folder.isEmpty()) s.items = all(folder, s.sig);
    const QList<Item> over = QFileInfo(saves).isDir() ? all(saves, s.savesSig) : QList<Item>();
    QHash<QString, qsizetype> at;
    for (qsizetype i = 0; i < s.items.size(); i++) at[s.items[i].rel.toLower()] = i;
    for (const Item &o : over) {
        const auto was = at.constFind(o.rel.toLower());
        if (was == at.constEnd()) { at[o.rel.toLower()] = s.items.size(); s.items << o; }
        else if (s.items[*was].dir != o.dir) s.left << o.rel;
        else if (!o.dir) { s.items[*was].path = o.path; s.items[*was].size = o.size; }
    }
    for (const Item &i : std::as_const(s.items)) { s.files += !i.dir; s.bytes += i.size; }
    if (s.error.isEmpty() && s.bytes > qint64(kMaxMb) * 1024 * 1024) s.error = tr("The folder is larger than %1 MB, the most an old PC can use. Choose a smaller one.").arg(kMaxMb);
    return s;
}

// Every file and folder of a copy: key = path as in the image, names = the same made safe for this computer. False: stopped, or not readable at all
static bool walkImage(FatImage &im, const std::atomic_bool &quit, QStringList &bad, const std::function<bool(const QString &key, const QStringList &names, const FatEntry &)> &each)
{
    int n = 0;
    const std::function<bool(uint32_t, const QString &, const QStringList &)> in = [&](uint32_t folder, const QString &rel, const QStringList &names) {
        std::vector<FatEntry> l;
        std::string e;
        if (!im.list(folder, l, e)) { bad << rel; return !rel.isEmpty(); }
        for (const FatEntry &x : l) {
            if (quit) return false;
            const QString key = rel + QString::fromStdString(x.name);
            const QStringList to = names + QStringList{QString::fromStdString(FatImage::safeName(x.name))};
            if (++n > 2 * kMaxFiles || to.size() > kMaxDepth + 8) { bad << key; return true; }          // a damaged folder can lead round in a circle
            if (!each(key, to, x)) return false;
            if (x.dir && x.cluster && !in(x.cluster, key + "/", to)) return false;
        }
        return true;
    };
    return in(FatImage::Root, {}, {});
}

FolderDisk::Saved FolderDisk::save(const QString &image, const std::atomic_bool &quit)
{
    Saved r;
    r.image = image;
    List l;
    if (!l.load(image)) l.saves = QSettings().value("hdd/saves").toString();       // no list: everything counts as the PC's, better twice than lost
    if (!QFileInfo::exists(image)) return r;
    if (l.saves.isEmpty()) { r.error = tr("What the test PC saved is still in %1.").arg(QDir::toNativeSeparators(image)); return r; }
    r.before = scan({}, l.saves, quit).savesSig;
    FatImage im;
    std::string e;
    const bool open = im.open(fsPath(image), false, e);
    qint64 total = 0;
    bool any = false;
    const bool done = open && walkImage(im, quit, r.left, [&](const QString &key, const QStringList &names, const FatEntry &x) {
        const QString was = l.files.value(key), n = names.last();
        if (names.size() == 1 && (!n.compare("WIN386.SWP", Qt::CaseInsensitive) || !n.compare("386SPART.PAR", Qt::CaseInsensitive))) return true;     // Windows' memory, not a file of the user's
        std::vector<uint8_t> d;
        QString h = "-";
        if (x.dir ? was == h : false) return true;
        if (!x.dir) {
            if ((total += x.size) > qint64(4) * kMaxMb * 1024 * 1024 || !im.read(x, d, e)) { r.left << key; return true; }
            h = sha(reinterpret_cast<const char *>(d.data()), d.size());
            if (was == h) return true;
        }
        // Folder by folder, and never through a link to somewhere else
        QString dir = l.saves;
        bool ok = QDir().mkpath(dir);
        for (int i = 0; ok && i < names.size() - (x.dir ? 0 : 1); i++) {
            dir += "/" + names[i];
            const QFileInfo f(dir);
            ok = f.isSymbolicLink() || f.isJunction() ? false : f.isDir() || QDir().mkdir(dir);
        }
        if (ok && !x.dir) {
            const int dot = int(n.lastIndexOf('.'));
            QString to = dir + "/" + n;
            for (int k = 2;; k++) {                                 // a file there that is not the PC's own last version stays
                const QFileInfo f(to);
                if (!f.isSymbolicLink() && !f.exists()) break;
                if (!f.isSymbolicLink() && f.isFile()) { const QString there = shaOf(to); if (there == h || (!was.isEmpty() && there == was)) break; }
                to = dir + "/" + (dot > 0 ? n.left(dot) : n) + QString(" (%1)").arg(k) + (dot > 0 ? n.mid(dot) : QString());
            }
            QSaveFile f(to);
            ok = f.open(QIODevice::WriteOnly) && f.write(reinterpret_cast<const char *>(d.data()), qint64(d.size())) == qint64(d.size()) && f.commit();
            r.files += ok;
        }
        if (!ok) { r.error = tr("What the test PC saved can't be written to %1.").arg(QDir::toNativeSeparators(dir)); return false; }
        l.files[key] = h;
        return any = true;
    });
    im.close();
    r.quit = quit;
    if (!done && !quit && r.error.isEmpty()) {                      // formatted, or badly damaged: kept as a whole
        r.broken = place() + "/unreadable.img";
        QFile::remove(r.broken);
        if (!QFile::copy(image, r.broken)) { r.error = tr("What the test PC saved can't be written to %1.").arg(QDir::toNativeSeparators(place())); r.broken.clear(); }
        return r;
    }
    r.after = any ? scan({}, l.saves, quit).savesSig : r.before;
    if (l.savesSig == r.before) l.savesSig = r.after;
    if (any && l.ok && !l.store(image) && r.error.isEmpty()) r.error = tr("What the test PC saved can't be written to %1.").arg(QDir::toNativeSeparators(place()));
    return r;
}

void FolderDisk::wrote()
{
    const QString f = srv_->file();
    if (!isCopy(f)) return;
    wrote_ = nowMs();
    stale_ = true;
    if (marks_.contains(f)) return;
    marks_ << f;
    QFile m(markOf(f));
    if (!m.open(QIODevice::WriteOnly)) emit note(tr("Hard disk: %1").arg(m.errorString()));
    emit changed();
}

void FolderDisk::saveNow()
{
    if (marks_.isEmpty()) return;
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    for (const QString &c : QStringList(marks_.begin(), marks_.end())) took(save(c, quit_), nowMs() + 1, true);
    QGuiApplication::restoreOverrideCursor();
}

void FolderDisk::took(const Saved &r, qint64 started, bool mine)
{
    if (r.quit) return;
    if (!r.error.isEmpty()) {
        retry_ = nowMs() + 15000;
        if (saveError_ != r.error) { saveError_ = r.error; emit note(r.error); emit changed(); }
        return;
    }
    if (r.image != srv_->file() || wrote_ < started) { marks_.remove(r.image); QFile::remove(markOf(r.image)); }     // else it wrote on meanwhile: once more
    if (mine) {
        saveError_.clear();
        unread_ = r.left;
        saved_ += r.files;
        if (r.before == savesSig_) savesSig_ = r.after;             // else someone else changed that folder too: the PC gets it with the next copy
        if (!r.broken.isEmpty()) first_ = true;
    }
    if (r.files) emit note(r.files == 1 ? tr("The test PC saved 1 file") : tr("The test PC saved %L1 files").arg(r.files));
    if (!r.broken.isEmpty()) emit note(tr("The test PC's disk can't be read any more. It is kept as %1, and a new copy of the folder is made.").arg(QDir::toNativeSeparators(r.broken)));
    emit changed();
}

FolderDisk::Built FolderDisk::build(const Scan &s, const QString &folder, const QString &saves, const QString &to, const std::atomic_bool &quit)
{
    Built b;
    QDir().mkpath(place());
    const QString part = to + ".part";
    if (QFileInfo::exists(markOf(to))) { b.error = tr("The copy of the folder was not made: %1").arg(markOf(to)); return b; }
    List l;
    std::string e;
    bool ok = false;
    for (uint32_t mb : {20, 40, 80, 120, 250, 504}) {
        if (qint64(mb) * 1024 * 1024 < s.bytes + (mb < kMaxMb ? 20 * 1024 * 1024 : 0)) continue;    // some room for the PC
        b.left = s.left;
        FatFormat f = FatFormat::disk(mb);
        f.label = QDir(folder).dirName().toUpper().remove(QRegularExpression("[^A-Z0-9_ -]")).left(11).trimmed().toStdString();
        FatImage im;
        if (!FatImage::create(fsPath(part), f, e) || !im.open(fsPath(part), true, e)) break;     // no room on this computer: a larger one won't help
        QHash<QString, uint32_t> dirs{{QString(), FatImage::Root}};
        QString kernel;
        ok = true;
        for (const Item &i : s.items) {
            if (quit) { ok = false; break; }
            const int cut = int(i.rel.lastIndexOf('/'));
            const QString up = cut < 0 ? QString() : i.rel.left(cut), name = i.rel.mid(cut + 1);
            if (!dirs.contains(up.toLower())) continue;             // its folder was left out
            const uint32_t at = dirs.value(up.toLower());
            uint32_t made = 0;
            if (i.dir ? im.makeFolder(at, name.toStdString(), true, made, e) : im.add(at, fsPath(i.path), name.toStdString(), true, e)) {
                if (i.dir) dirs[i.rel.toLower()] = made;
                if (up.isEmpty() && !name.compare("KERNEL.SYS", Qt::CaseInsensitive)) kernel = name;
                continue;
            }
            if (e.find("full") != std::string::npos) { ok = false; break; }
            b.left << i.rel;                                        // open in another program, or gone meanwhile
        }
        if (ok && !kernel.isEmpty() && !im.makeBootable(e)) b.left << kernel;
        if (ok) {                                                   // as it reads back from the copy: later, whatever is different is the PC's
            l = {};
            QStringList bad;
            ok = walkImage(im, quit, bad, [&](const QString &key, const QStringList &, const FatEntry &x) {
                std::vector<uint8_t> d;
                if (x.dir) l.files[key] = "-";
                else if (im.read(x, d, e)) l.files[key] = sha(reinterpret_cast<const char *>(d.data()), d.size());
                return true;
            });
        }
        im.close();
        if (ok || quit) break;
    }
    if (ok) {
        l.folder = folder; l.saves = saves; l.sig = s.sig; l.savesSig = s.savesSig;
        QFile::remove(to + ".list");
        QFile::remove(to);
        ok = QFile::rename(part, to) && l.store(to);
        if (!ok) e = "the file cannot be replaced";
    }
    if (ok) b.file = to; else { QFile::remove(part); b.error = tr("The copy of the folder was not made: %1").arg(QString::fromStdString(e)); }
    return b;
}

void FolderDisk::scanned(const Scan &s)
{
    const bool again = s.sig + s.savesSig == seen_;
    seen_ = s.sig + s.savesSig;
    if (!s.error.isEmpty()) {
        building_ = false;
        if (error_ != s.error) { error_ = s.error; emit changed(); }
        return;
    }
    const bool same = s.sig == sig_ && s.savesSig == savesSig_ && !first_ && !(stale_ && !next_.isEmpty());
    if (same || !marks_.isEmpty()) {                                // what the PC wrote is saved first, then it comes along in the next copy
        if (same && (building_ || !error_.isEmpty() || files_ != s.files || bytes_ != s.bytes)) { building_ = false; error_.clear(); files_ = s.files; bytes_ = s.bytes; emit changed(); }
        return;
    }
    if (!first_ && !again) return;                                  // files are still arriving: wait until nothing moves
    if (nowMs() - swapped_ < 5000) return;
    const QString to = copies()[srv_->file() == copies()[0] ? 1 : 0];
    if (to == held_) { if (building_) { building_ = false; emit changed(); } return; }     // the PC may still be using that one
    if (job_) { job_->wait(); job_ = nullptr; }
    building_ = true;
    first_ = stale_ = false;
    next_.clear();
    run([this, s, to, f = folder_, p = saves_, t = turn_] {
        const Built b = build(s, f, p, to, quit_);
        QMetaObject::invokeMethod(this, [this, b, s, t] { if (t == turn_) built(b, s); }, Qt::QueuedConnection);
    });
    emit changed();
}

void FolderDisk::built(const Built &b, const Scan &s)
{
    building_ = false;
    savesSig_ = s.savesSig;
    sig_ = s.sig;                                                   // a failed one is not tried again until something changes
    error_ = b.error;
    if (b.error.isEmpty()) { next_ = b.file; left_ = b.left; files_ = s.files; bytes_ = s.bytes; }
    show();
    emit changed();
}

void FolderDisk::show()
{
    if (next_.isEmpty()) {
        if (shown_ && !mine_.isEmpty() && srv_->file() != mine_ && isCopy(srv_->file())) { next_ = mine_; mine_ = srv_->file(); emit changed(); }     // the card held on to the older copy
        return;
    }
    if (srv_->inUse() || stale_ || marks_.contains(srv_->file())) return;     // never away from a copy with unsaved files
    const QString f = next_;
    QString err;
    next_.clear();
    shown_ = false;
    if (srv_->open(f, &err)) { mine_ = f; shown_ = true; swapped_ = nowMs(); } else error_ = err;
    emit changed();
}
