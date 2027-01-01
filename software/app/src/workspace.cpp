#include "workspace.h"
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDrag>
#include <QDragEnterEvent>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSettings>
#include <QWindow>
#include <QSplitter>
#include <QStyle>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

namespace {
const char kMime[] = "application/x-busranger-panel";
QToolButton *barButton(const QString &text, const QString &help)
{
    auto *b = new QToolButton;
    b->setText(text);
    b->setToolTip(help);
    b->setObjectName("panelButton");
    b->setFocusPolicy(Qt::NoFocus);
    return b;
}
void repolish(QWidget *w) { w->style()->unpolish(w); w->style()->polish(w); }
}

// ================================================================ one panel
Panel::Panel(const QString &i, const QString &t, QWidget *content, bool scroll) : id(i), title(t)
{
    setObjectName("panel");
    setAcceptDrops(true);
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(1, 1, 1, 1);
    v->setSpacing(0);
    bar_ = new QFrame;
    bar_->setObjectName("panelBar");
    bar_->installEventFilter(this);
    auto *h = new QHBoxLayout(bar_);
    h->setContentsMargins(10, 3, 4, 3);
    h->setSpacing(4);
    name_ = new QLabel(t);
    name_->setObjectName("panelName");
    badge_ = new QLabel;
    badge_->setObjectName("panelBadge");
    badge_->hide();
    h->addWidget(name_);
    h->addWidget(badge_);
    h->addStretch(1);
    max_ = barButton(QString(QChar(0x25A1)), tr("Only this one for now, as large as possible (or double-click the title)"));
    own_ = barButton(tr("Own window"), tr("Take this out of the main window, for example to a second monitor"));
    close_ = barButton(QString(QChar(0x2715)), tr("Close"));
    top_ = barButton(tr("Stay on top"), tr("Keep this window in front of the others"));
    top_->setCheckable(true);
    connect(top_, &QToolButton::toggled, this, [this](bool on) {
        if (!window_) return;
        const QRect g = geometry();
        setWindowFlag(Qt::WindowStaysOnTopHint, on);  // hides the window
        setGeometry(g);
        show();
    });
    for (auto *b : {top_, own_, max_, close_}) h->addWidget(b);
    connect(max_, &QToolButton::clicked, this, &Panel::maxWanted);
    connect(own_, &QToolButton::clicked, this, [this] { emit windowWanted(!window_); });
    connect(close_, &QToolButton::clicked, this, &Panel::closeWanted);
    v->addWidget(bar_);
    // Former windows and dialogs become ordinary widgets here
    content->setParent(this, Qt::Widget);
    if (scroll) {
        auto *s = new QScrollArea;
        s->setFrameShape(QFrame::NoFrame);
        s->setWidgetResizable(true);
        s->setWidget(content);
        v->addWidget(s, 1);
    } else v->addWidget(content, 1);
    content->show();
    setMinimumSize(160, 84);
    content_ = content;
}

void Panel::setNotYet(const QString &t)
{
    auto *l = new QLabel(tr("<b>Not working yet.</b> %1").arg(t));
    l->setObjectName("notice");
    l->setWordWrap(true);
    static_cast<QVBoxLayout *>(layout())->insertWidget(1, l);
    content_->setEnabled(false);
}

void Panel::setBadge(const QString &t) { badge_->setText(t); badge_->setVisible(!t.isEmpty()); }

void Panel::setMode(bool window, bool tab)
{
    window_ = window;
    if (!window) { top_->setChecked(false); bar_->show(); }
    top_->setVisible(window);
    max_->setVisible(!window && !tab);
    close_->setVisible(!window);                      // the window has its own
    own_->setText(window ? tr("Back to main window") : tr("Own window"));
    name_->setVisible(!tab);                          // the tab says it already
    bar_->setCursor(window || tab ? Qt::ArrowCursor : Qt::OpenHandCursor);
    bar_->setToolTip(window || tab ? QString() : tr("Drag this title onto another panel to change places"));
}

void Panel::setMaxed(bool on) { max_->setText(QString(QChar(on ? 0x2750 : 0x25A1))); }
void Panel::setBare(bool on) { bar_->setVisible(!on); }
void Panel::closeEvent(QCloseEvent *e) { e->ignore(); emit closeWanted(); }

bool Panel::eventFilter(QObject *o, QEvent *e)
{
    if (o != bar_ || window_) return QFrame::eventFilter(o, e);
    auto *m = static_cast<QMouseEvent *>(e);
    if (e->type() == QEvent::MouseButtonPress && m->button() == Qt::LeftButton) { press_ = m->pos(); return true; }
    if (e->type() == QEvent::MouseButtonDblClick && max_->isVisible()) { emit maxWanted(); return true; }
    if (e->type() == QEvent::MouseMove && (m->buttons() & Qt::LeftButton) && max_->isVisible() && (m->pos() - press_).manhattanLength() > QApplication::startDragDistance()) {
        auto *d = new QDrag(this);
        auto *mime = new QMimeData;
        mime->setData(kMime, id.toUtf8());
        d->setMimeData(mime);
        d->setPixmap(bar_->grab());
        d->exec(Qt::MoveAction);
        return true;
    }
    return QFrame::eventFilter(o, e);
}

void Panel::dragEnterEvent(QDragEnterEvent *e)
{
    if (!e->mimeData()->hasFormat(kMime) || e->mimeData()->data(kMime) == id.toUtf8() || window_) return;
    e->acceptProposedAction();
    setProperty("target", true);
    repolish(this);
}
void Panel::dragLeaveEvent(QDragLeaveEvent *) { setProperty("target", false); repolish(this); }
void Panel::dropEvent(QDropEvent *e)
{
    setProperty("target", false);
    repolish(this);
    e->acceptProposedAction();
    const QString from = QString::fromUtf8(e->mimeData()->data(kMime));
    QTimer::singleShot(0, this, [this, from] { emit dropped(from); });   // the drag has to end first
}

// ================================================================ the list on the left and the panels
Workspace::Workspace(QWidget *parent) : QWidget(parent)
{
    auto *h = new QHBoxLayout(this);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(0);
    side_ = new QFrame;
    side_->setObjectName("side");
    side_->setFixedWidth(212);
    auto *v = new QVBoxLayout(side_);
    v->setContentsMargins(10, 10, 10, 10);
    v->setSpacing(6);

    auto *modes = new QHBoxLayout;
    modes->setSpacing(0);
    auto *grp = new QButtonGroup(this);
    tile_ = new QToolButton;
    tile_->setText(tr("Side by side"));
    tile_->setToolTip(tr("Everything that is ticked, together on one screen"));
    tab_ = new QToolButton;
    tab_->setText(tr("Tabs"));
    tab_->setToolTip(tr("Everything that is ticked, one at a time"));
    for (auto *b : {tile_, tab_}) {
        b->setCheckable(true);
        b->setObjectName("segment");
        b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        grp->addButton(b);
        modes->addWidget(b);
    }
    tile_->setChecked(true);
    connect(tab_, &QToolButton::toggled, this, &Workspace::setTabs);
    v->addLayout(modes);

    layouts_ = new QComboBox;
    layouts_->setToolTip(tr("Ready-made sets of panels, and your own"));
    v->addWidget(layouts_);
    connect(layouts_, qOverload<int>(&QComboBox::activated), this, [this](int i) {
        const QString what = layouts_->itemData(i).toString(), name = layouts_->itemText(i);
        if (what == "save") {
            bool ok = false;
            const QString n = QInputDialog::getText(this, tr("Save this layout"), tr("Name:"), QLineEdit::Normal, {}, &ok).trimmed();
            if (ok && !n.isEmpty() && !n.contains('/') && !n.contains('\\')) {
                QSettings s;
                s.setValue("ws/mine/" + n, open_);
                s.setValue("ws/mineTabs/" + n, tabs_);
            }
            fillPresets();
        } else if (what == "forget") {
            QSettings s;
            s.beginGroup("ws/mine");
            const QStringList mine = s.childKeys();
            s.endGroup();
            bool ok = false;
            const QString n = QInputDialog::getItem(this, tr("Delete a layout"), tr("Your layouts:"), mine, 0, false, &ok);
            if (ok) { s.remove("ws/mine/" + n); s.remove("ws/mineTabs/" + n); }
            fillPresets();
        } else if (!what.isEmpty()) applyPreset(name);
        layouts_->setCurrentIndex(0);
    });

    filter_ = new QLineEdit;
    filter_->setPlaceholderText(tr("Filter panels... (Ctrl+F)"));
    filter_->setClearButtonEnabled(true);
    filter_->setToolTip(tr("Type to filter the list of panels below"));
    connect(filter_, &QLineEdit::textChanged, this, &Workspace::applyFilter);
    v->addWidget(filter_);

    auto *sc = new QScrollArea;
    sc->setFrameShape(QFrame::NoFrame);
    sc->setWidgetResizable(true);
    sc->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sc->setObjectName("sideScroll");
    auto *in = new QWidget;
    in->setObjectName("sideList");
    list_ = new QVBoxLayout(in);
    list_->setContentsMargins(0, 0, 0, 0);
    list_->setSpacing(1);
    list_->addStretch(1);
    sc->setWidget(in);
    v->addWidget(sc, 1);
    h->addWidget(side_);

    auto *right = new QWidget;
    auto *rv = new QVBoxLayout(right);
    rv->setContentsMargins(8, 8, 8, 8);
    rv->setSpacing(0);
    bar_ = new QTabBar;
    bar_->setTabsClosable(true);
    bar_->setMovable(true);
    bar_->setExpanding(false);
    bar_->setUsesScrollButtons(true);
    bar_->setDrawBase(false);
    connect(bar_, &QTabBar::currentChanged, this, [this] {
        const QString id = bar_->tabData(bar_->currentIndex()).toString();
        if (!busy_ && !id.isEmpty() && id != current_) { current_ = id; rebuild(); }
    }, Qt::QueuedConnection);
    connect(bar_, &QTabBar::tabCloseRequested, this, [this](int i) { close(bar_->tabData(i).toString()); }, Qt::QueuedConnection);
    connect(bar_, &QTabBar::tabMoved, this, [this] {
        QStringList l;
        for (int i = 0; i < bar_->count(); i++) l << bar_->tabData(i).toString();
        for (const QString &id : std::as_const(open_)) if (!l.contains(id)) l << id;
        open_ = l;
    });
    rv->addWidget(bar_);
    area_ = new QWidget;
    areaBox_ = new QVBoxLayout(area_);
    areaBox_->setContentsMargins(0, 0, 0, 0);
    rv->addWidget(area_, 1);
    empty_ = new QLabel(tr("Tick what you want to see in the list."));
    empty_->setObjectName("empty");
    empty_->setAlignment(Qt::AlignCenter);
    areaBox_->addWidget(empty_);
    h->addWidget(right, 1);
}

void Workspace::addGroup(const QString &title, bool folded)
{
    auto *head = new QToolButton;
    head->setObjectName("sideGroup");
    head->setText(title);
    head->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    head->setArrowType(Qt::DownArrow);
    head->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    group_ = new QWidget;
    groupList_ = new QVBoxLayout(group_);
    groupList_->setContentsMargins(0, 0, 0, 6);
    groupList_->setSpacing(1);
    list_->insertWidget(list_->count() - 1, head);
    list_->insertWidget(list_->count() - 1, group_);
    auto *g = group_;
    const QString key = "ws/folded/" + title;
    const auto fold = [head, g](bool f) { g->setVisible(!f); head->setArrowType(f ? Qt::RightArrow : Qt::DownArrow); };
    fold(QSettings().value(key, folded).toBool());
    connect(head, &QToolButton::clicked, this, [g, fold, key] { const bool f = !g->isHidden(); fold(f); QSettings().setValue(key, f); });
    groups_.push_back({head, g, key, folded, {}});
}

Panel *Workspace::add(const QString &id, const QString &title, const QString &help, QWidget *content, bool scroll)
{
    auto *p = new Panel(id, title, content, scroll);
    p->setParent(this);
    p->hide();
    panels_[id] = p;
    order_ << id;
    connect(p, &Panel::closeWanted, this, [this, id] { close(id); });
    connect(p, &Panel::windowWanted, this, [this, id](bool own) { setOwnWindow(id, own); });
    connect(p, &Panel::maxWanted, this, [this, id] { sizesOut(); max_ = max_ == id ? QString() : id; rebuild(); });
    connect(p, &Panel::dropped, this, [this, id](const QString &from) { swap(from, id); });
    auto *row = new QWidget;
    auto *h = new QHBoxLayout(row);
    h->setContentsMargins(4, 0, 0, 0);
    h->setSpacing(2);
    auto *box = new QCheckBox;
    auto *name = new QPushButton(title);
    name->setObjectName("sideName");
    name->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    name->setToolTip(help);
    box->setToolTip(tr("Show or hide: %1").arg(title));
    box->setAccessibleName(title);
    h->addWidget(box);
    h->addWidget(name, 1);
    (groupList_ ? groupList_ : list_)->addWidget(row);
    connect(box, &QCheckBox::clicked, this, [this, id](bool on) { on ? show(id) : close(id); if (on) emit asked(id); });
    connect(name, &QPushButton::clicked, this, [this, id] { show(id); emit asked(id); });
    rows_[id] = {row, box, name, title};
    if (!groups_.isEmpty()) groups_.last().ids << id;
    return p;
}

void Workspace::setNotYet(const QString &id, const QString &text)
{
    panels_[id]->setNotYet(text);
    auto *n = rows_[id].name;
    n->setProperty("later", true);
    n->setText(tr("%1 (later)").arg(n->text()));
    repolish(n);
}

void Workspace::focusFilter()
{
    if (!filter_) return;
    filter_->setFocus();
    filter_->selectAll();
}

void Workspace::applyFilter(const QString &text)
{
    const QString q = text.trimmed();
    const bool filtering = !q.isEmpty();
    for (auto it = rows_.begin(); it != rows_.end(); ++it) {
        const bool match = !filtering || it->title.contains(q, Qt::CaseInsensitive) || it->name->text().contains(q, Qt::CaseInsensitive);
        it->row->setVisible(match);
    }
    QSettings s;
    for (const auto &g : std::as_const(groups_)) {
        if (!filtering) {
            const bool f = s.value(g.key, g.defaultFolded).toBool();
            g.head->setVisible(true);
            g.body->setVisible(!f);
            g.head->setArrowType(f ? Qt::RightArrow : Qt::DownArrow);
        } else {
            bool any = false;
            for (const QString &id : g.ids) if (rows_.value(id).row->isVisible()) { any = true; break; }
            g.head->setVisible(any);
            g.body->setVisible(any);
            g.head->setArrowType(Qt::DownArrow);
        }
    }
}

bool Workspace::listRight() const { return QSettings().value("ws/right", false).toBool(); }
void Workspace::setListRight(bool on)
{
    QSettings().setValue("ws/right", on);
    static_cast<QHBoxLayout *>(layout())->setDirection(on ? QBoxLayout::RightToLeft : QBoxLayout::LeftToRight);
}

void Workspace::addPreset(const QString &name, const QStringList &ids) { presets_.append({name, ids}); }

QStringList Workspace::presets() const
{
    QStringList l;
    for (const auto &p : presets_) l << p.first;
    return l;
}

void Workspace::fillPresets()
{
    layouts_->clear();
    layouts_->addItem(tr("Choose a layout..."));
    for (const auto &p : presets_) layouts_->addItem(p.first, "preset");
    QSettings s;
    s.beginGroup("ws/mine");
    const QStringList mine = s.childKeys();
    if (!mine.isEmpty()) layouts_->insertSeparator(layouts_->count());
    for (const QString &n : mine) layouts_->addItem(n, "mine");
    layouts_->insertSeparator(layouts_->count());
    layouts_->addItem(tr("Save this layout..."), "save");
    if (!mine.isEmpty()) layouts_->addItem(tr("Delete a layout..."), "forget");
}

void Workspace::applyPreset(const QString &name)
{
    QSettings s;
    if (s.contains("ws/mine/" + name)) {
        const QStringList ids = s.value("ws/mine/" + name).toStringList();
        setTabs(s.value("ws/mineTabs/" + name).toBool());
        applyLayout(ids);
        return;
    }
    for (const auto &p : presets_) if (p.first == name) { applyLayout(p.second); return; }
}

void Workspace::applyLayout(const QStringList &ids)
{
    sizesOut();
    open_.clear();
    for (const QString &id : ids) if (panels_.contains(id) && !open_.contains(id)) open_ << id;
    max_.clear();
    current_ = open_.value(0);
    rebuild();
}

void Workspace::start()
{
    setListRight(listRight());
    fillPresets();
    QSettings s;
    for (const QString &id : s.value("ws/open").toStringList()) if (panels_.contains(id) && !open_.contains(id)) open_ << id;
    if (!s.contains("ws/open") && !presets_.isEmpty()) open_ = presets_[0].second;
    for (const QString &id : s.value("ws/own").toStringList()) if (open_.contains(id)) own_ << id;
    current_ = s.value("ws/current").toString();
    started_ = true;
    const bool t = s.value("ws/tabs", false).toBool();
    if (t) setTabs(true); else rebuild();
}

void Workspace::saveState()
{
    if (!started_) return;
    sizesOut();
    QSettings s;
    s.setValue("ws/open", open_);
    s.setValue("ws/own", own_);
    s.setValue("ws/tabs", tabs_);
    s.setValue("ws/current", current_);
    for (const QString &id : std::as_const(own_)) s.setValue("ws/geometry/" + id, panels_[id]->saveGeometry());
}

void Workspace::reset()
{
    QSettings().remove("ws/sizes");
    delete outer_;                                    // do not save today's sizes again
    outer_ = nullptr;
    own_.clear();
    tab_->setChecked(false);
    tile_->setChecked(true);
    if (!presets_.isEmpty()) applyLayout(presets_[0].second);
}

void Workspace::setTabs(bool on)
{
    if (on == tabs_) return;
    sizesOut();
    tabs_ = on;
    max_.clear();
    (on ? tab_ : tile_)->setChecked(true);
    rebuild();
}

void Workspace::show(const QString &id)
{
    if (!panels_.contains(id)) return;
    if (!open_.contains(id)) { sizesOut(); open_ << id; }
    else if (!own_.contains(id) && (tabs_ ? current_ == id : max_.isEmpty() || max_ == id)) { refreshList(); return; }   // it is there already
    if (!own_.contains(id)) current_ = id;
    if (!max_.isEmpty() && max_ != id) max_.clear();
    rebuild();
    if (own_.contains(id)) { panels_[id]->raise(); panels_[id]->activateWindow(); }
}

void Workspace::close(const QString &id)
{
    if (!open_.contains(id)) return;
    sizesOut();
    if (own_.contains(id)) QSettings().setValue("ws/geometry/" + id, panels_[id]->saveGeometry());
    const int i = int(open_.indexOf(id));
    open_.removeAll(id);
    own_.removeAll(id);                               // opens in the main window next time
    if (max_ == id) max_.clear();
    if (current_ == id) {
        current_.clear();
        for (int k = i; k < open_.size() + i && !open_.isEmpty(); k++) { const QString &n = open_[k % open_.size()]; if (!own_.contains(n)) { current_ = n; break; } }
    }
    rebuild();
}

void Workspace::setOwnWindow(const QString &id, bool own)
{
    if (!panels_.contains(id) || own_.contains(id) == own) return;
    sizesOut();
    if (own) {
        if (!open_.contains(id)) open_ << id;
        own_ << id;
        if (max_ == id) max_.clear();
    } else {
        QSettings().setValue("ws/geometry/" + id, panels_[id]->saveGeometry());
        own_.removeAll(id);
        current_ = id;
    }
    rebuild();
}

void Workspace::swap(const QString &a, const QString &b)
{
    const int i = int(open_.indexOf(a)), k = int(open_.indexOf(b));
    if (i < 0 || k < 0 || i == k) return;
    sizesOut();
    open_.swapItemsAt(i, k);
    // The key of the sizes does not depend on the order, so the tiles keep their sizes
    rebuild();
}

QString Workspace::key() const
{
    int n = 0;
    for (const QString &id : open_) n += !own_.contains(id);
    QStringList l;
    for (const QString &id : open_) if (!own_.contains(id)) l << id;
    std::sort(l.begin(), l.end());                    // the same panels in another order: same sizes
    return "ws/sizes/" + QString::number(n) + "-" + l.join('+');
}

void Workspace::sizesOut()
{
    if (!outer_ || !max_.isEmpty() || tabs_) return;
    QStringList l{outer_->saveState().toBase64()};
    for (int i = 0; i < outer_->count(); i++) if (auto *s = qobject_cast<QSplitter *>(outer_->widget(i))) l << s->saveState().toBase64();
    QSettings().setValue(key(), l);
}

void Workspace::refreshList()
{
    for (auto it = rows_.begin(); it != rows_.end(); ++it) {
        const bool on = open_.contains(it.key());
        it->box->setChecked(on);
        const bool cur = tabs_ ? on && current_ == it.key() && !own_.contains(it.key()) : on;
        if (it->name->property("on").toBool() != cur) { it->name->setProperty("on", cur); repolish(it->name); }
    }
}

void Workspace::redrawList()
{
    refreshList();
    for (const auto &r : std::as_const(rows_)) { repolish(r.box); r.box->update(); }
}

// Seen on Windows with two monitors at 125 and 150 %: an open panel's box was drawn empty at the start
void Workspace::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    if (QWindow *w = window()->windowHandle()) connect(w, &QWindow::screenChanged, this, &Workspace::screenNew, Qt::UniqueConnection);
    screenNew(screen());
}

void Workspace::screenNew(QScreen *s)
{
    if (s) connect(s, &QScreen::logicalDotsPerInchChanged, this, &Workspace::redrawList, Qt::UniqueConnection);
    for (int ms : {0, 600}) QTimer::singleShot(ms, this, &Workspace::redrawList);
}

void Workspace::rebuild()
{
    if (!started_) return;
    QStringList in;
    for (const QString &id : std::as_const(open_)) if (!own_.contains(id)) in << id;
    if (!in.contains(current_)) current_ = in.value(0);
    if (!max_.isEmpty() && !in.contains(max_)) max_.clear();
    setUpdatesEnabled(false);
    // Take the panels out of the old arrangement
    for (Panel *p : std::as_const(panels_)) {
        const bool own = own_.contains(p->id);
        if (own && p->isWindow() && p->isVisible()) continue;
        if (!p->isWindow() || !own) { p->hide(); p->setParent(this); p->hide(); }
    }
    delete outer_;
    outer_ = nullptr;
    // Tabs
    busy_ = true;
    while (bar_->count()) bar_->removeTab(0);
    if (tabs_) for (const QString &id : in) { const int i = bar_->addTab(panels_[id]->title); bar_->setTabData(i, id); if (id == current_) bar_->setCurrentIndex(i); }
    bar_->setVisible(tabs_ && !in.isEmpty());
    busy_ = false;
    empty_->setVisible(in.isEmpty());
    QStringList shown = tabs_ ? QStringList{current_} : !max_.isEmpty() ? QStringList{max_} : in;
    shown.removeAll(QString());
    if (!shown.isEmpty()) {
        // One big one left and the rest beside it for 3; otherwise rows and columns as even as possible
        const int n = int(shown.size());
        QVector<int> cols;
        if (n <= 2) cols = QVector<int>(n, 1);
        else if (n == 3) cols = {1, 2};
        else { const int c = n <= 4 ? 2 : n <= 9 ? 3 : n <= 16 ? 4 : n <= 25 ? 5 : 6; for (int i = 0; i < c; i++) cols << (n + i) / c; }
        outer_ = new QSplitter(Qt::Horizontal);
        outer_->setChildrenCollapsible(false);
        outer_->setHandleWidth(8);
        int k = 0;
        QList<int> widths;
        for (int c : std::as_const(cols)) {
            auto *s = new QSplitter(Qt::Vertical);
            s->setChildrenCollapsible(false);
            s->setHandleWidth(8);
            QList<int> hs;
            for (int i = 0; i < c; i++) {
                Panel *p = panels_[shown[k++]];
                p->setMode(false, tabs_);
                p->setMaxed(max_ == p->id);
                s->addWidget(p);
                p->show();
                hs << 1000;
            }
            s->setSizes(hs);
            outer_->addWidget(s);
            widths << (n == 3 && c == 1 ? 1350 : 1000);
        }
        outer_->setSizes(widths);
        areaBox_->addWidget(outer_, 1);
        outer_->show();
        if (!tabs_ && max_.isEmpty()) {
            const QStringList l = QSettings().value(key()).toStringList();
            if (l.size() == outer_->count() + 1) {
                outer_->restoreState(QByteArray::fromBase64(l[0].toLatin1()));
                for (int i = 0; i < outer_->count(); i++) static_cast<QSplitter *>(outer_->widget(i))->restoreState(QByteArray::fromBase64(l[i + 1].toLatin1()));
            }
        }
    }
    setUpdatesEnabled(true);                                 // before the own windows: a panel made a window while this is off stays black
    // Own windows
    for (const QString &id : std::as_const(own_)) {
        Panel *p = panels_[id];
        if (p->isWindow() && p->isVisible()) continue;
        p->setMode(true, false);
        p->setParent(this, Qt::Window);
        p->setWindowTitle(p->title);
        const QByteArray g = QSettings().value("ws/geometry/" + id).toByteArray();
        if (g.isEmpty() || !p->restoreGeometry(g)) {
            p->resize(QSize(820, 620).boundedTo(screen()->availableGeometry().size() - QSize(60, 80)));
            p->move(mapToGlobal(QPoint(260 + 30 * int(own_.indexOf(id)), 60 + 30 * int(own_.indexOf(id)))));
        }
        p->setUpdatesEnabled(true);
        p->show();
    }
    refreshList();
    emit changed();
}
