// The SID page with its three tabs: test a chip, compare two chips, my chips. Comparing is taken over from github.com/admech1/sid-tester, see sidrun.h.
#pragma once
#include <QElapsedTimer>
#include <QThreadPool>
#include <QTimer>
#include <QWidget>
#include <atomic>
#include <functional>
#include <memory>
#include "sidrun.h"

class Link;
class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QProcess;
class QPushButton;
class QTabBar;
class QTableWidget;
class SidChart;
class SidPanel;

struct SidChip {
    QString id, name, type, marking, date, notes, caps;      // caps: filter capacitors it was recorded with: 2.2n, 470p, 22n, c64 (right for its type) or ? (not known)
    bool demo = false, ready = false;
    std::vector<qint16> pcm;                                 // the test run at SidRun::Rate
    SidRun::Analysis an;
};

class SidCatalog : public QObject {
    Q_OBJECT
public:
    explicit SidCatalog(QObject *parent = nullptr);
    ~SidCatalog() override;
    void load();                                             // own chips from the disk and the demo chips; only the first call does anything
    bool busy() const { return jobs_ > 0; }
    const std::vector<std::shared_ptr<SidChip>> &chips() const { return chips_; }
    std::shared_ptr<SidChip> find(const QString &id) const;
    QString add(SidChip c, const std::vector<float> &pcm, QString *err);   // returns the id, empty = not saved
    bool change(const SidChip &c, QString *err);
    bool remove(const QString &id, QString *err);
    int importBackup(const QByteArray &json, QString *err);  // a backup file of SID chip compare; returns how many chips
    void showDemos(bool on);
    bool demosShown() const { return demos_; }
    static QString folder();
    static bool sameFilter(const SidChip &a, const SidChip &b);   // recorded with filter capacitors that can be compared
signals:
    void changed();
private:
    void work(const std::shared_ptr<SidChip> &c, std::function<bool(SidChip &)> job);
    void addDemos();
    static bool saveInfo(const SidChip &c, QString *err);
    std::vector<std::shared_ptr<SidChip>> chips_;
    QThreadPool pool_;
    std::atomic<bool> stop_{false};
    bool loaded_ = false, demos_ = true;
    int jobs_ = 0;
};

class SidBox : public QWidget {
    Q_OBJECT
public:
    explicit SidBox(QWidget *parent = nullptr);
    ~SidBox() override;
    SidPanel *panel() const { return panel_; }
    SidCatalog *catalog() const { return cat_; }
    void showTab(int tab);                                   // 0 test, 1 compare, 2 my chips
    std::function<bool(SidChip &)> ask;                      // tests: instead of the window that asks for the name
    void compare(const QString &a, const QString &b);
    QString summary() const;                                 // tests: what the compare page says
    bool importFile(const QString &path, QString *err);
protected:
    void hideEvent(QHideEvent *e) override;
private:
    void buildCompare(QWidget *w);
    void buildChips(QWidget *w);
    void fill();
    void refresh();
    void choose(int test, int part);
    void draw();
    void play(int side);
    void stopSound();
    bool edit(SidChip &c, bool fresh);
    void save(SidChip c, const std::vector<float> &pcm);
    std::shared_ptr<SidChip> picked() const;
    SidPanel *panel_;
    SidCatalog *cat_;
    QTabBar *tabs_;
    QWidget *page_[3];
    QComboBox *chip_[2], *part_;
    QLabel *word_, *more_, *capWarn_, *chartText_, *none_, *time_;
    QListWidget *hear_;
    QTableWidget *sounds_, *numbers_, *list_;
    QPushButton *play_[2], *stop_, *edit_, *delete_, *wav_;
    QCheckBox *match_, *demos_;
    SidChart *chart_;
    SidRun::Difference diff_;
    bool have_ = false, filter_ = true, filling_ = false;
    int test_ = 0, sel_ = -1, side_ = -1;                    // sel_: chosen part, -1 = the whole sound; side_: what is heard now
    QElapsedTimer since_;
    double offset_ = 0;
    QTimer tick_;
    QByteArray sound_;
    QProcess *player_ = nullptr;
};
