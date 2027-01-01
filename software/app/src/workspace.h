// The features of the app as panels: any of them side by side on one screen, one at a time in tabs, or each in its own window.
#pragma once
#include <QFrame>
#include <QHash>
#include <QStringList>
#include <QWidget>

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QScrollArea;
class QSplitter;
class QStackedWidget;
class QTabBar;
class QToolButton;
class QVBoxLayout;

// One feature with its title bar. The same frame moves between the tiles, the tabs and its own window.
class QScreen;
class Panel : public QFrame {
    Q_OBJECT
public:
    Panel(const QString &id, const QString &title, QWidget *content, bool scroll);
    const QString id, title;
    void setNotYet(const QString &t);                 // a strip that says this feature has no software yet; its controls are off
    void setBadge(const QString &t);                  // short note on the title bar, e.g. "SIMULATED"
    void setMode(bool window, bool tab);
    void setMaxed(bool on);
    void setBare(bool on);                            // full screen: no title bar
signals:
    void closeWanted();
    void windowWanted(bool own);
    void maxWanted();
    void dropped(const QString &from);                // another panel's title was dropped here: change places
protected:
    void closeEvent(QCloseEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dragLeaveEvent(QDragLeaveEvent *e) override;
    void dropEvent(QDropEvent *e) override;
private:
    QFrame *bar_;
    QLabel *name_, *badge_;
    QWidget *content_;
    QToolButton *own_, *max_, *close_, *top_;
    QPoint press_;
    bool window_ = false;
};

class Workspace : public QWidget {
    Q_OBJECT
public:
    explicit Workspace(QWidget *parent = nullptr);
    void addGroup(const QString &title, bool folded = false);
    Panel *add(const QString &id, const QString &title, const QString &help, QWidget *content, bool scroll = true);
    void setNotYet(const QString &id, const QString &text);
    void setListRight(bool on);                       // the list of features on the right side
    bool listRight() const;
    void addPreset(const QString &name, const QStringList &ids);
    void start();                                     // after the last add(): brings back the last layout
    void show(const QString &id);                     // open it if it is closed, and bring it to the front
    void close(const QString &id);
    bool isOpen(const QString &id) const { return open_.contains(id); }
    bool inWindow(const QString &id) const { return own_.contains(id); }
    void setOwnWindow(const QString &id, bool own);
    Panel *panel(const QString &id) const { return panels_.value(id); }
    QStringList ids() const { return order_; }
    QStringList openPanels() const { return open_; }
    void setTabs(bool on);
    bool tabs() const { return tabs_; }
    void applyLayout(const QStringList &ids);
    void applyPreset(const QString &name);
    QStringList presets() const;
    void saveState();
    void reset();
    void focusFilter();
signals:
    void changed();
    void asked(const QString &id);                    // opened by a click in the list
private:
    void rebuild();
    void sizesOut();                                  // remember the sizes of the tiles for this set of panels
    QString key() const;
    void refreshList();
    void screenNew(QScreen *s);
    void redrawList();                                // ticks drawn again: after showing the window, on another screen or scaling
    void showEvent(QShowEvent *e) override;
    void fillPresets();
    void swap(const QString &a, const QString &b);
    void applyFilter(const QString &text);
    struct Row { QWidget *row; QCheckBox *box; QPushButton *name; QString title; };
    struct Group { QToolButton *head; QWidget *body; QString key; bool defaultFolded; QStringList ids; };
    QHash<QString, Panel *> panels_;
    QHash<QString, Row> rows_;
    QVector<Group> groups_;
    QStringList order_, open_, own_;
    QString current_, max_;
    bool tabs_ = false, started_ = false, busy_ = false;
    QVector<QPair<QString, QStringList>> presets_;
    QWidget *side_, *group_ = nullptr;
    QVBoxLayout *list_, *groupList_ = nullptr;
    QComboBox *layouts_;
    QLineEdit *filter_ = nullptr;
    QToolButton *tile_, *tab_;
    QTabBar *bar_;
    QWidget *area_;                                   // holds the tiles or the one tab
    QVBoxLayout *areaBox_;
    QSplitter *outer_ = nullptr;
    QLabel *empty_;
};
