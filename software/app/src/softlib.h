// Test software kept in the app: DOS programs, drivers and disk images. Chosen ones go to the test PC on the card's floppy or hard disk.
// What others wrote is not included, the user adds a copy. Every disk made here is a new file, the library itself never changes by it.
#pragma once
#include <QJsonArray>
#include <QWidget>

class FloppyPanel;
class HddPanel;
class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QRadioButton;
class QTreeWidget;

class SoftLib : public QWidget {
    Q_OBJECT
public:
    enum Kind { Program, Driver, Disk, Dos, Files };
    struct Item { QString id, name, note; Kind kind; QStringList files; qint64 size; bool own; };   // own = added by the user
    SoftLib(FloppyPanel *f, HddPanel *h, QWidget *parent = nullptr);
    static QString folder();                          // where the user's software is kept
    static QString disks();                           // where the disks made here go
    QVector<Item> items() const { return items_; }
    bool add(const QStringList &files, QString *err);   // files or folders: copied into the library
    bool remove(const QString &id);
    void describe(const QString &id, const QString &name, const QString &note);
    void tick(const QStringList &ids);
    QStringList ticked() const;
    void setTarget(bool hard, bool start);
    bool give(QString *err);                          // makes the disk and puts it in; what was in the drive stays as a file
    bool hasDos() const;
    bool quiet = false;                               // tests
signals:
    void given(bool hard);
protected:
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dropEvent(QDropEvent *e) override;
private:
    void load();
    void save() const;
    void fill();
    void refresh();
    void addAndTell(const QStringList &l);
    const Item *item(const QString &id) const;
    const Item *current() const;
    void say(const QString &t, bool bad);
    FloppyPanel *floppy_;
    HddPanel *hdd_;
    QVector<Item> items_;
    QTreeWidget *list_;
    QRadioButton *toFloppy_, *toHard_;
    QComboBox *size_;
    QCheckBox *start_;
    QPushButton *give_, *save_, *del_, *text_;
    QLabel *what_, *msg_, *note_;
    bool busy_ = false;
};
