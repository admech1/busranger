// A folder of this computer as a hard disk for the test PC. The app copies the folder into an image of its own and serves that: the real files are
// only ever read. What the test PC saves in the copy goes into a second folder, "<name> from test PC", and is on its disk again the next time.
// DOS remembers what it read, so a changed folder only shows after the PC's next start.
#pragma once
#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <atomic>
#include <functional>

class HddServer;
class QThread;

class FolderDisk : public QObject {
    Q_OBJECT
public:
    explicit FolderDisk(HddServer *srv, QObject *parent = nullptr);
    ~FolderDisk() override;
    bool use(const QString &folder, QString *err);                  // refused while the PC uses the disk
    void stop();                                                    // the image stays closed or open as it is
    void resume();                                                  // the folder of the last time
    QString folder() const { return folder_; }                      // empty = not in use
    QString saves() const { return saves_; }                        // where the test PC's files land; made with the first one
    bool saving() const { return !marks_.isEmpty(); }               // it wrote something that is not in there yet
    int saved() const { return saved_; }                            // files since the folder was chosen or the app started
    bool working() const { return building_; }
    bool waiting() const { return !next_.isEmpty(); }               // a newer copy waits until the PC lets go of the present one
    bool shown() const { return shown_; }
    int files() const { return files_; }
    qint64 bytes() const { return bytes_; }
    QStringList leftOut() const { return left_ + unread_; }
    QString error() const { return saveError_.isEmpty() ? error_ : saveError_; }
    void look();                                                    // now, not at the next turn of the clock
    static QString place();                                         // where the copies are
    static bool isCopy(const QString &image);
    static QStringList copies();
    static QString name(const QString &image);                      // for the screen: the folder, not the copy
signals:
    void changed();
    void note(const QString &text);
private:
    struct Item { QString path, rel; bool dir; qint64 size; };
    struct Scan { QList<Item> items; QByteArray sig, savesSig; qint64 bytes = 0; int files = 0; QStringList left; QString error; };
    struct Built { QString file, error; QStringList left; };
    struct List { QString folder, saves; QByteArray sig, savesSig; QHash<QString, QString> files; bool ok = false; bool load(const QString &image); bool store(const QString &image) const; };   // what the app put into a copy
    struct Saved { QString image, error, broken; QStringList left; QByteArray before, after; int files = 0; bool quit = false; };
    static Scan scan(const QString &folder, const QString &saves, const std::atomic_bool &quit);
    static Saved save(const QString &image, const std::atomic_bool &quit);      // takes the test PC's files out of a copy
    void saveNow();
    void took(const Saved &r, qint64 started, bool mine);
    void wrote();
    static Built build(const Scan &s, const QString &folder, const QString &saves, const QString &to, const std::atomic_bool &quit);
    void scanned(const Scan &s);
    void built(const Built &b, const Scan &s);
    void show();
    void run(std::function<void()> work);
    HddServer *srv_;
    void watch();
    QString folder_, next_, mine_, error_, held_;                   // held_: the copy that the PC may still be reading, also when the card is unplugged
    QString saves_, saveError_;
    QByteArray sig_, savesSig_, seen_;
    QStringList left_, unread_;
    QSet<QString> marks_;                                           // copies with something of the PC's that is not saved yet; also a file beside each, for the next start of the app
    qint64 bytes_ = 0, swapped_ = 0, wrote_ = 0, retry_ = 0;
    int files_ = 0, saved_ = 0, turn_ = 0;                                      // turn_: answers for an earlier folder are thrown away
    bool building_ = false, shown_ = false, first_ = true, stale_ = false;      // stale_: the PC wrote after the waiting copy was begun
    QThread *job_ = nullptr;
    std::atomic_bool quit_{false};
    QTimer clock_;
};
