#include "screenpanel.h"
#include "simulator.h"
#include <QMouseEvent>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QFileDialog>
#include <QFontMetricsF>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QToolButton>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>
#include <QDateTime>
#include <QMessageBox>
#include <QUdpSocket>
#include <algorithm>
#include <cstring>

namespace {
const char16_t kCp437[256] = {
    0x0020, 0x263A, 0x263B, 0x2665, 0x2666, 0x2663, 0x2660, 0x2022, 0x25D8, 0x25CB, 0x25D9, 0x2642,
    0x2640, 0x266A, 0x266B, 0x263C, 0x25BA, 0x25C4, 0x2195, 0x203C, 0x00B6, 0x00A7, 0x25AC, 0x21A8,
    0x2191, 0x2193, 0x2192, 0x2190, 0x221F, 0x2194, 0x25B2, 0x25BC, 0x0020, 0x0021, 0x0022, 0x0023,
    0x0024, 0x0025, 0x0026, 0x0027, 0x0028, 0x0029, 0x002A, 0x002B, 0x002C, 0x002D, 0x002E, 0x002F,
    0x0030, 0x0031, 0x0032, 0x0033, 0x0034, 0x0035, 0x0036, 0x0037, 0x0038, 0x0039, 0x003A, 0x003B,
    0x003C, 0x003D, 0x003E, 0x003F, 0x0040, 0x0041, 0x0042, 0x0043, 0x0044, 0x0045, 0x0046, 0x0047,
    0x0048, 0x0049, 0x004A, 0x004B, 0x004C, 0x004D, 0x004E, 0x004F, 0x0050, 0x0051, 0x0052, 0x0053,
    0x0054, 0x0055, 0x0056, 0x0057, 0x0058, 0x0059, 0x005A, 0x005B, 0x005C, 0x005D, 0x005E, 0x005F,
    0x0060, 0x0061, 0x0062, 0x0063, 0x0064, 0x0065, 0x0066, 0x0067, 0x0068, 0x0069, 0x006A, 0x006B,
    0x006C, 0x006D, 0x006E, 0x006F, 0x0070, 0x0071, 0x0072, 0x0073, 0x0074, 0x0075, 0x0076, 0x0077,
    0x0078, 0x0079, 0x007A, 0x007B, 0x007C, 0x007D, 0x007E, 0x2302, 0x00C7, 0x00FC, 0x00E9, 0x00E2,
    0x00E4, 0x00E0, 0x00E5, 0x00E7, 0x00EA, 0x00EB, 0x00E8, 0x00EF, 0x00EE, 0x00EC, 0x00C4, 0x00C5,
    0x00C9, 0x00E6, 0x00C6, 0x00F4, 0x00F6, 0x00F2, 0x00FB, 0x00F9, 0x00FF, 0x00D6, 0x00DC, 0x00A2,
    0x00A3, 0x00A5, 0x20A7, 0x0192, 0x00E1, 0x00ED, 0x00F3, 0x00FA, 0x00F1, 0x00D1, 0x00AA, 0x00BA,
    0x00BF, 0x2310, 0x00AC, 0x00BD, 0x00BC, 0x00A1, 0x00AB, 0x00BB, 0x2591, 0x2592, 0x2593, 0x2502,
    0x2524, 0x2561, 0x2562, 0x2556, 0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510,
    0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F, 0x255A, 0x2554, 0x2569, 0x2566,
    0x2560, 0x2550, 0x256C, 0x2567, 0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B,
    0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580, 0x03B1, 0x00DF, 0x0393, 0x03C0,
    0x03A3, 0x03C3, 0x00B5, 0x03C4, 0x03A6, 0x0398, 0x03A9, 0x03B4, 0x221E, 0x03C6, 0x03B5, 0x2229,
    0x2261, 0x00B1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00F7, 0x2248, 0x00B0, 0x2219, 0x00B7, 0x221A,
    0x207F, 0x00B2, 0x25A0, 0x00A0};
const QRgb kPal[16] = {0xFF000000, 0xFF0000AA, 0xFF00AA00, 0xFF00AAAA, 0xFFAA0000, 0xFFAA00AA, 0xFFAA5500, 0xFFAAAAAA,
                       0xFF555555, 0xFF5555FF, 0xFF55FF55, 0xFF55FFFF, 0xFFFF5555, 0xFFFF55FF, 0xFFFFFF55, 0xFFFFFFFF};
}

QChar ScreenView::glyph(uint8_t c) { return QChar(kCp437[c]); }

// ================================================================ the card's own picture, over Ethernet
void PictureLink::run()
{
    QUdpSocket s;
    s.bind(QHostAddress(QHostAddress::AnyIPv4), 0);
    s.setSocketOption(QAbstractSocket::ReceiveBufferSizeSocketOption, 8 << 20);
    const QHostAddress to(ip_);
    const QByteArray ask = QByteArray("ISA15SUB") + QByteArray(8, 0);
    qint64 asked = 0;
    char b[2048];
    while (!stop_) {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (now - asked > 2000) { asked = now; s.writeDatagram(ask, to, port_); }   // the card stops 5 s after the last one
        if (!s.hasPendingDatagrams() && !s.waitForReadyRead(100)) continue;
        QMutexLocker l(&lock_);
        bool any = false;
        for (int i = 0; i < 256 && s.hasPendingDatagrams(); i++) {
            QHostAddress who;
            const qint64 n = s.readDatagram(b, sizeof b, &who);
            if (n > 0 && who.isEqual(to, QHostAddress::TolerantConversion)) any |= pic_.feed(reinterpret_cast<const uint8_t *>(b), size_t(n)) != 0;
        }
        if (any) { last_ = now; stamp_++; }
    }
}

QImage PictureLink::picture(bool blink, bool cursor, QString *mode, uint32_t *lost)
{
    Et4000 copy;
    { QMutexLocker l(&lock_); copy = pic_; }
    std::vector<uint32_t> o;
    int w, h;
    copy.draw(o, w, h, blink, cursor);
    *mode = QString::fromStdString(copy.mode());
    *lost = copy.lost;
    return QImage(reinterpret_cast<const uchar *>(o.data()), w, h, w * 4, QImage::Format_RGB32).copy();
}

ScreenView::ScreenView(QWidget *parent) : KeyPad(parent)
{
    setMinimumSize(320, 240);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void ScreenView::setMouse(bool on) { mouse_ = on; hold(on && active()); }

void ScreenView::hold(bool on)
{
    if (on == held_) return;
    held_ = on;
    setMouseTracking(on);
    if (on) {
        setCursor(Qt::BlankCursor);
        grabMouse();
        last_ = mapToGlobal(rect().center());
        QCursor::setPos(last_);
        jump_ = true;
    } else {
        releaseMouse();
        unsetCursor();
        emit mouseButtons(0);
    }
}

// While the picture has the mouse, its pointer is hidden and put back into the middle whenever it comes near the edge.
bool ScreenView::event(QEvent *e)
{
    const auto t = e->type();
    if (held_ && (t == QEvent::MouseMove || t == QEvent::MouseButtonPress || t == QEvent::MouseButtonRelease || t == QEvent::MouseButtonDblClick)) {
        auto *m = static_cast<QMouseEvent *>(e);
        const QPoint at = m->globalPosition().toPoint(), mid = mapToGlobal(rect().center());
        const int room = std::min(width(), height()) / 4;
        const bool inside = (at - mid).manhattanLength() < room;
        if (jump_ && inside) { jump_ = false; last_ = mid; }
        if (!jump_) {                                 // else: moved before the pointer was put back
            const QPoint d = at - last_;
            last_ = at;
            if (!d.isNull()) emit mouseMoved(d.x(), d.y());
            if (!inside) { last_ = mid; jump_ = true; QCursor::setPos(mid); }
        }
        if (t != QEvent::MouseMove) emit mouseButtons(uint8_t((m->buttons() & Qt::LeftButton ? 1 : 0) | (m->buttons() & Qt::RightButton ? 2 : 0)));
        e->accept();
        return true;
    }
    return KeyPad::event(e);
}

QString ScreenView::text() const
{
    aop_scr_geom_t g;
    aop_scr_geom(regs_, &g);
    QString out;
    for (int r = 0; r < g.rows; r++) {
        QString l;
        for (int c = 0; c < g.cols; c++) {
            const uint32_t off = uint32_t(g.start + r * g.stride + c) * 2;
            l += aop_scr_known(scr_, off) ? glyph(scr_->mem[off]) : QChar(' ');
        }
        while (l.endsWith(' ') || l.endsWith(QChar(0xA0))) l.chop(1);
        out += l + '\n';
    }
    return out;
}

void ScreenView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), QColor(0x0A, 0x0B, 0x0D));
    // 4:3 picture in the middle, as on the monitor
    QRectF a(rect());
    if (a.width() * 3 > a.height() * 4) { const double w = a.height() * 4 / 3; a = QRectF((width() - w) / 2, 0, w, a.height()); }
    else { const double h = a.width() * 3 / 4; a = QRectF(0, (height() - h) / 2, a.width(), h); }
    p.fillRect(a, Qt::black);
    struct Edge { QPainter &p; QRectF a; bool on; ~Edge() { if (on) { p.setPen(QPen(QColor(0x4C, 0xC3, 0x6A), 2)); p.setBrush(Qt::NoBrush); p.drawRect(a.adjusted(1, 1, -1, -1)); } } } edge{p, a, active()};
    if (!img_.isNull()) { p.setRenderHint(QPainter::SmoothPixmapTransform, a.width() < 2 * img_.width()); p.drawImage(a, img_); return; }
    if (!msg_.isEmpty()) {
        p.setPen(QColor(0x8A, 0x90, 0x99));
        p.drawText(a.adjusted(30, 30, -30, -30), Qt::AlignCenter | Qt::TextWordWrap, msg_);
        return;
    }
    aop_scr_geom_t g;
    aop_scr_geom(regs_, &g);
    const double cw = a.width() / g.cols, ch = a.height() / g.rows;
    // The font is stretched to fill the cell exactly, so that box-drawing characters join up
    QFont f("Consolas");
    f.setStyleHint(QFont::Monospace);
    f.setPixelSize(std::max(6, int(ch)));
    const QFontMetricsF fm(f);
    const double sx = cw / fm.horizontalAdvance(QChar('M')), sy = ch / fm.height();
    p.setFont(f);
    p.setRenderHint(QPainter::TextAntialiasing);
    for (int r = 0; r < g.rows; r++)
        for (int c = 0; c < g.cols; c++) {
            const uint32_t off = uint32_t(g.start + r * g.stride + c) * 2;
            if (!aop_scr_known(scr_, off)) continue;
            const uint8_t ch437 = scr_->mem[off];
            const uint8_t at = colours_ && aop_scr_known(scr_, off + 1) ? scr_->mem[off + 1] : 0x07;
            const QRectF cell(a.x() + c * cw, a.y() + r * ch, cw, ch);
            if ((at >> 4) & 7) p.fillRect(cell.adjusted(0, 0, 0.5, 0.5), QColor(kPal[(at >> 4) & 7]));
            if (ch437 == 0 || ch437 == 32 || ch437 == 255) continue;
            QColor fg(kPal[at & 15]);
            // Blocks and shades are drawn as areas: the font's own are taller than the cell and run into the line above
            QRectF part;
            switch (ch437) {
            case 0xB0: fg.setAlphaF(0.25f); part = cell; break;
            case 0xB1: fg.setAlphaF(0.5f); part = cell; break;
            case 0xB2: fg.setAlphaF(0.75f); part = cell; break;
            case 0xDB: part = cell; break;
            case 0xDC: part = QRectF(cell.x(), cell.y() + ch / 2, cw, ch / 2); break;
            case 0xDD: part = QRectF(cell.x(), cell.y(), cw / 2, ch); break;
            case 0xDE: part = QRectF(cell.x() + cw / 2, cell.y(), cw / 2, ch); break;
            case 0xDF: part = QRectF(cell.x(), cell.y(), cw, ch / 2); break;
            default: break;
            }
            if (!part.isNull()) { p.fillRect(part, fg); continue; }
            p.setPen(fg);
            p.save();
            p.setClipRect(cell.adjusted(-0.5, -0.5, 0.5, 0.5));
            p.translate(cell.topLeft());
            p.scale(sx, sy);
            p.drawText(QPointF(0, fm.ascent()), QString(glyph(ch437)));
            p.restore();
        }
    if (g.cursor >= 0) {
        const int t = std::min(g.cursor_top, g.cell_lines - 1), b = std::min(std::max(g.cursor_bottom, t), g.cell_lines - 1);
        const double lh = ch / g.cell_lines;
        p.fillRect(QRectF(a.x() + (g.cursor % g.stride) * cw, a.y() + (g.cursor / g.stride) * ch + t * lh, cw, (b - t + 1) * lh),
                   QColor(kPal[7]));
    }
}

ScreenPanel::ScreenPanel(QWidget *parent) : QWidget(parent)
{
    setWindowTitle(tr("Screen of the PC under test"));
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(8, 8, 8, 8);
    topRow_ = new QWidget;
    auto *h = new QHBoxLayout(topRow_);
    h->setContentsMargins(0, 0, 0, 0);
    win_ = new QComboBox;
    win_->addItem(tr("Picture: automatic"));
    win_->addItem(tr("Text of a mono card (B0000)"));
    win_->addItem(tr("Text of a colour card (B8000)"));
    win_->addItem(tr("Card's own graphics (Ethernet)"));
    win_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    win_->setMinimumContentsLength(18);
    win_->setToolTip(tr("Automatic: the card's own graphics if it is the video card, else the text of the ISA video card in the PC"));
    win_->setCurrentIndex(std::clamp(QSettings().value("screen/source", 0).toInt(), 0, 3));
    h->addWidget(win_);
    auto *more = new QToolButton;
    more->setText(tr("Picture tools"));
    more->setPopupMode(QToolButton::InstantPopup);
    auto *m = new QMenu(more);
    m->addAction(tr("Copy text"), this, [this] { QApplication::clipboard()->setText(view_->text()); });
    m->addAction(tr("Save picture..."), this, [this] {
        const QPixmap g = view_->grab();
        const QString fn = QFileDialog::getSaveFileName(this, tr("Save picture"), "screen.png", "PNG (*.png)");
        if (!fn.isEmpty()) g.save(fn);
    });
    m->addAction(tr("Clear"), this, [this] { aop_scr_clear(&scr_); request(AOP_SCF_CLEAR); refresh(); });
    m->addAction(tr("Full screen (F11)"), this, &ScreenPanel::fullScreenWanted);
    more->setMenu(m);
    h->addWidget(more);
    gfxOn_ = new QCheckBox(tr("Card is the video card"));
    gfxOn_->setToolTip(tr("The card shows the PC's picture itself (Tseng ET4000). Take other video cards out of the PC first. Needs a rev 15.1 or later card and the network cable."));
    gfxOn_->setEnabled(false);
    connect(gfxOn_, &QCheckBox::clicked, this, [this](bool on) {
        gfxOn_->setChecked(!on);                      // the card's answer sets it
        if (!link_ || QMessageBox::question(this, tr("Video card"), on ? tr("The test PC restarts, and from then on the card is its video card.\n\nIs every other video card out of the PC?")
                                                                        : tr("The test PC then has no picture until it gets another video card. Go on?")) != QMessageBox::Yes) return;
        const aop_gfx_cmd_t c{uint8_t(on ? AOP_GX_ON : AOP_GX_OFF), uint8_t(gfx_.flags & AOP_GXF_BUS8), 0};
        link_->send(AOP_NODE_ISA, AOP_GFX_CMD, &c, sizeof c);
    });
    h->addWidget(gfxOn_);
    h->addStretch(1);
    info_ = new QLabel;
    info_->setObjectName("muted");
    h->addWidget(info_);
    v->addWidget(topRow_);
    view_ = new ScreenView;
    view_->setLetGoKey(0xE4);                         // right Ctrl
    view_->setScreen(&scr_, &regs_);
    v->addWidget(view_, 1);
    keyRow_ = new QWidget;
    auto *k = new QHBoxLayout(keyRow_);
    k->setContentsMargins(0, 0, 0, 0);
    kbd_ = new QLabel;
    k->addWidget(kbd_, 1);
    esc_ = new QCheckBox(tr("Esc goes to the PC"));
    esc_->setToolTip(tr("Off: Esc is E-STOP, also while you type here. On: only the red button is E-STOP."));
    connect(esc_, &QCheckBox::toggled, this, [this](bool on) { view_->setEscToPc(on || escFree_); setKeyboardState({}, true); });
    k->addWidget(esc_);
    const auto keyBtn = [&](const QString &t, uint8_t mods, uint8_t use) {
        auto *b = new QPushButton(t);
        b->setFocusPolicy(Qt::NoFocus);
        connect(b, &QPushButton::clicked, this, [this, mods, use] { emit tapKeys(mods, use); });
        k->addWidget(b);
    };
    keyBtn("Ctrl+Alt+Del", 5, 0x4C);
    v->addWidget(keyRow_);
    foot_ = new QLabel;
    foot_->setStyleSheet("font-size:15px");
    foot_->setTextFormat(Qt::RichText);
    v->addWidget(foot_);
    connect(view_, &KeyPad::key, this, &ScreenPanel::key);
    connect(view_, &ScreenView::mouseMoved, this, &ScreenPanel::mouseMoved);
    connect(view_, &ScreenView::mouseButtons, this, &ScreenPanel::mouseButtons);
    connect(view_, &KeyPad::activeChanged, this, [this](bool on) { view_->setMouse(view_->mouse()); emit keyboardTaken(on); setKeyboardState({}, true); setBare(bare_); });
    connect(win_, &QComboBox::currentIndexChanged, this, [this](int i) {
        QSettings().setValue("screen/source", i);
        aop_scr_clear(&scr_);
        request(AOP_SCF_RESEND);
        refresh();
    });
    // Many changes arrive in a burst: draw at most ~30 times a second
    paint_.setSingleShot(true);
    paint_.setInterval(33);
    connect(&paint_, &QTimer::timeout, this, &ScreenPanel::refresh);
    connect(&picTimer_, &QTimer::timeout, this, &ScreenPanel::pictureTick);
    picTimer_.start(16);
    connect(&ask_, &QTimer::timeout, this, [this] { const aop_gfx_cmd_t c{AOP_GX_STATUS, 0, 0}; if (link_) link_->send(AOP_NODE_ISA, AOP_GFX_CMD, &c, sizeof c); });
    ask_.start(2000);
    setKeyboardState({}, true);
    refresh();
}

void ScreenPanel::setBare(bool on)
{
    bare_ = on;
    topRow_->setVisible(!on);
    foot_->setVisible(!on);
    keyRow_->setVisible(!on || !view_->active());
    layout()->setContentsMargins(on ? QMargins() : QMargins(8, 8, 8, 8));
    setKeyboardState({}, true);
}

void ScreenPanel::setEscFree(bool on)
{
    escFree_ = on;
    esc_->setVisible(!on);
    view_->setEscToPc(on || esc_->isChecked());
}

void ScreenPanel::takeKeyboard() { view_->setFocus(); view_->setActive(true); }

void ScreenPanel::setKeyboardState(const QString &t, bool good)
{
    const bool on = view_->active();
    kbd_->setText(!on ? tr("<span style='color:#8A9099'>Click into the picture to type on the test PC%1</span>").arg(bare_ ? tr(". F11 leaves full screen") : QString())
                      : (t.isEmpty() ? tr("Typing on the test PC") : good ? t : "<span style='color:#FFB040'>" + t + "</span>") + tr(" &nbsp;<b>Right Ctrl</b> gives the keyboard back"));
}

bool ScreenPanel::wantsPicture() const { return link_ && !sim_ && (win_->currentIndex() == 3 || (win_->currentIndex() == 0 && haveGfx_ && gfx_.state == AOP_GXS_RUNNING)); }

void ScreenPanel::pictureTick()
{
    if (auto *s = qobject_cast<SimLink *>(link_)) {    // the simulated PC: the card BIOS's screens, then its text screen
        const QImage i = s->sim()->cardPicture();
        if (!i.isNull()) { view_->setPicture(i); simPic_ = true; info_->setText(tr("%1 x %2, card BIOS").arg(i.width()).arg(i.height())); }
        else if (simPic_) { simPic_ = false; view_->setPicture({}); refresh(); }
        return;
    }
    simPic_ = false;
    const bool want = wantsPicture() && isVisible();
    if (want != pic_.isRunning()) {
        if (want) pic_.begin(QSettings().value("screen/address", "169.254.15.15").toString());
        else { pic_.halt(); view_->setPicture({}); refresh(); }
        stamp_ = 0;
    }
    if (!want) return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - pic_.lastMs() > 3000) {
        view_->setPicture({});
        view_->setMessage(tr("Waiting for the picture from the card.\n\nIt comes over the card's network socket (%1), which needs a gigabit port on this computer.").arg(QSettings().value("screen/address", "169.254.15.15").toString()));
        info_->clear();
        return;
    }
    const int blink = int(now / 267);
    if (pic_.stamp() == stamp_ && blink == blink_) return;
    stamp_ = pic_.stamp();
    blink_ = blink;
    QString mode;
    uint32_t lost;
    view_->setPicture(pic_.picture(blink / 2 % 2 == 0, blink % 2 == 0, &mode, &lost));
    info_->setText(mode + (lost ? tr(", %1 packets lost").arg(lost) : QString()));
}

void ScreenPanel::request(uint8_t extra)
{
    aop_screen_cfg_t c{};
    c.flags = uint8_t(AOP_SCF_SEND | extra);
    c.window = uint8_t(win_->currentIndex() == 1);
    if (link_) link_->send(AOP_NODE_ISA, AOP_SCREEN_CFG, &c, sizeof c);
}

void ScreenPanel::setLink(Link *l)
{
    link_ = l;
    haveGfx_ = false;
    gfx_ = {};
    gfxOn_->setEnabled(false);
    gfxOn_->setChecked(false);
    view_->setActive(false);
    view_->setPicture({});
    sim_ = qobject_cast<SimLink *>(l) != nullptr;
    setWindowTitle(sim_ ? tr("SIMULATED - screen of the PC under test") : tr("Screen of the PC under test"));
    if (l) {
        aop_scr_clear(&scr_);
        regs_ = {};
        haveRegs_ = false;
        post_ = -1;
        postText_.clear();
        reset_ = false;
        request(AOP_SCF_RESEND);
    }
    refresh();
}

void ScreenPanel::onFrame(const Frame &f)
{
    const auto *p = reinterpret_cast<const uint8_t *>(f.payload.constData());
    if (f.hdr.type == AOP_GFX_STATUS) {
        if (f.payload.size() < int(sizeof gfx_)) return;
        std::memcpy(&gfx_, p, sizeof gfx_);
        haveGfx_ = true;
        gfxOn_->setEnabled(gfx_.state != AOP_GXS_NO_DESIGN);
        gfxOn_->setChecked(gfx_.state == AOP_GXS_RUNNING);
        return;
    }
    if (f.hdr.type == AOP_SCREEN_REGS && f.payload.size() >= int(sizeof regs_)) {
        std::memcpy(&regs_, p, sizeof regs_);
        haveRegs_ = true;
    } else if (f.hdr.type == AOP_SCREEN_DATA && f.payload.size() >= int(sizeof(aop_screen_hdr_t))) {
        if (p[0] != uint8_t(win_->currentIndex() == 1)) return;   // still on its way from before the switch
        if (aop_scr_apply(&scr_, p, size_t(f.payload.size())) <= 0) return;
    } else return;
    if (!paint_.isActive()) paint_.start();
}

void ScreenPanel::onPost(int code, const QString &meaning) { post_ = code; postText_ = meaning; if (!paint_.isActive()) paint_.start(); }
void ScreenPanel::onReset(bool asserted) { reset_ = asserted; if (!paint_.isActive()) paint_.start(); }

void ScreenPanel::refresh()
{
    foot_->setText(QString("<b style='color:#FFC94D'>%1</b>&nbsp; %2").arg(post_ < 0 ? tr("POST --") : tr("POST %1").arg(post_, 2, 16, QChar('0')).toUpper(), postText_.toHtmlEscaped()) +
                   (reset_ ? tr(" &nbsp; RESET") : QString()) + (sim_ ? tr(" &nbsp;&nbsp; <span style='color:#8A9099'>SIMULATED PC, not a real capture</span>") : QString()));
    int chars = 0, cols = 0;
    for (uint32_t i = 0; i < AOP_SCR_BYTES; i += 2) { chars += aop_scr_known(&scr_, i); cols += aop_scr_known(&scr_, i + 1); }
    const bool colours = chars && cols * 2 >= chars;   // a 16-bit card gives a few stray colour bytes only. Half: TO CHECK
    aop_scr_geom_t g;
    aop_scr_geom(&regs_, &g);
    if (!link_ && !chars) view_->setMessage(tr("Not connected."));
    else if (link_ && !haveRegs_) view_->setMessage(tr("No answer from the ISA card about the screen. It needs card firmware 0.1.23 or later."));
    else if (link_ && !(regs_.flags & AOP_SCS_ON)) view_->setMessage(tr("The screen needs FPGA monitor v10 or later running on the ISA card."));
    else if (g.graphics) view_->setMessage(tr("The PC is in a graphics mode. Only text modes can be shown."));
    else if (!chars && sim_) view_->setMessage(tr("Simulated PC: press Power ON to start it."));
    else if (!chars) view_->setMessage(tr("Nothing written to the screen yet.\n\nThis needs an ISA video card in the PC: a PCI, VLB or on-board one "
                                         "does not use the ISA slot. What was on the screen before the ISA card started is missing until the PC draws it again."));
    else view_->setMessage({});
    view_->setColours(colours);
    if (simPic_ || wantsPicture()) return;                       // pictureTick writes the rest
    info_->setText(chars ? tr("%1 x %2 text, %3").arg(g.cols).arg(g.rows).arg(colours ? tr("colours") : tr("no colours seen")) : QString());
    info_->setToolTip(colours ? QString() : tr("A 16-bit video card gets the colours on the 16-bit part of the slot, which the Rev 2.17 card does not read."));
    view_->update();
}
