// Floppy disks, hard disk images and the floppy debug view.
#pragma once
#include <QTreeWidget>
#include <QWidget>
#include <functional>
#include "diskserver.h"
#include "hddserver.h"
#pragma push_macro("slots")
#undef slots                      // Qt's word, a field name in fatimage.h
#include "fatimage.h"
#pragma pop_macro("slots")

class Lamp;
class QCheckBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QToolButton;
class QVBoxLayout;

// Tree that files can be dragged into and out of
class FileTree : public QTreeWidget {
    Q_OBJECT
public:
    explicit FileTree(QWidget *parent = nullptr);
    std::function<QStringList()> takeOut;             // selected files -> copies on this computer
signals:
    void filesDropped(const QStringList &files, QTreeWidgetItem *on);
protected:
    void startDrag(Qt::DropActions) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dragMoveEvent(QDragMoveEvent *e) override;
    void dropEvent(QDropEvent *e) override;
    void paintEvent(QPaintEvent *e) override;
public:
    QString hint;
};

// What is on a disk image: look, put files in, take files out
class ImageBox : public QWidget {
    Q_OBJECT
public:
    explicit ImageBox(QWidget *parent = nullptr);
    void setImage(const QString &file, bool readOnly = false);   // empty = none
    void reload();
    QString file() const { return file_; }
    bool addFiles(const QStringList &files, uint32_t folder = FatImage::Root);
    bool makeBootable();                              // needs FreeDOS's KERNEL.SYS on it
    bool takeOut(const QStringList &names, const QString &to);   // names in the root folder; for the tests
    QStringList names() const;                        // root folder
    std::function<bool()> before = [] { return true; };          // before and after the image is changed
    std::function<void()> after = [] {};
    QString busyText;                                 // why the image can't be changed now, when before() says no
    QString error;                                    // of the last action, also shown
    bool quiet = false;                               // tests: no message boxes
    QCheckBox *longNames;
signals:
    void imageDropped(const QString &file);           // an image file, while none is open
private:
    bool change(const std::function<bool(FatImage &, std::string &)> &what);
    void fill(QTreeWidgetItem *at, uint32_t folder);
    void fail(const QString &t);
    uint32_t folderOf(QTreeWidgetItem *i) const;
    const FatEntry *entry(QTreeWidgetItem *i) const;
    QVector<const FatEntry *> selected() const;
    QString file_;
    bool ro_ = false;
    std::vector<FatEntry> ents_;
    FileTree *tree_;
    QLabel *room_;
    QPushButton *add_, *out_, *del_;
};

// New image, empty or with the files of a folder. Returns the file name, empty = cancelled.
QString newImageDialog(QWidget *parent, bool hard);
// The same without questions: the smallest size that holds the folder for size = 0 (KB for floppies, MB for hard disks)
bool makeImage(const QString &file, bool hard, uint32_t size, const QString &label, const QStringList &from, bool longNames, QString *err);

class FloppyPanel : public QWidget {
    Q_OBJECT
public:
    explicit FloppyPanel(DiskServer *s, QWidget *parent = nullptr);
    void insert(int unit, const QString &file);
    ImageBox *box() const { return box_; }
    void select(int unit);
private:
    void refresh();
    DiskServer *srv_;
    struct Side { QPushButton *tile; Lamp *lamp; };
    Side side_[2];
    int cur_ = 0;
    QLabel *state_, *info_;
    QPushButton *run_, *eject_;
    QCheckBox *ro_;
    ImageBox *box_;
};

class FolderDisk;
class HddPanel : public QWidget {
    Q_OBJECT
public:
    explicit HddPanel(HddServer *s, QWidget *parent = nullptr);
    void open(const QString &file);
    ImageBox *box() const { return box_; }
    FolderDisk *folder() const { return folder_; }
    bool useFolder(const QString &folder);
signals:
    void restartWanted();
private:
    void refresh();
    void busy();
    HddServer *srv_;
    FolderDisk *folder_;
    Lamp *lamp_;
    QLabel *info_, *state_;
    QPushButton *close_, *run_, *restart_, *show_, *saved_;
    QCheckBox *ro_;
    ImageBox *box_;
};

// One square per track and side, brighter the more recently it was used
class TrackMap : public QWidget {
public:
    explicit TrackMap(QWidget *parent = nullptr);
    void hit(int cyl, int head, bool write, bool ok);
    void setHead(int cyl) { if (cyl != at_) { at_ = cyl; update(); } }
    void clear();
    QSize sizeHint() const override { return {660, 70}; }
protected:
    void paintEvent(QPaintEvent *) override;
private:
    struct Cell { qint64 ms = 0; char kind = 0; };
    Cell c_[2][84];
    int at_ = 0;
};

class FloppyLines;
class FloppyRec;
class FloppyTest;
class FloppyDebug : public QWidget {
    Q_OBJECT
public:
    explicit FloppyDebug(DiskServer *s, QWidget *parent = nullptr);
    int reads() const { return n_[0]; }
    FloppyLines *lines() const { return lines_; }
    FloppyRec *recorder() const { return rec_; }
    FloppyTest *test() const { return test_; }
private:
    void refresh();
    FloppyLines *lines_;
    FloppyRec *rec_;
    FloppyTest *test_;
    QWidget *sectors_;                                // track maps and sector list: only for the card's own drives
    DiskServer *srv_;
    QLabel *line_;
    TrackMap *map_[2];
    QPlainTextEdit *log_;
    QCheckBox *hold_;
    int n_[3] = {};                                   // sectors read, written, refused
};
