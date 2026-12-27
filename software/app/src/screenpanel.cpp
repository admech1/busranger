#include "screenpanel.h"
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QFileDialog>
#include <QFontMetricsF>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>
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

ScreenView::ScreenView(QWidget *parent) : QWidget(parent)
{
    setMinimumSize(320, 240);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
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

ScreenPanel::ScreenPanel(QWidget *parent) : QWidget(parent, Qt::Window)
{
    setWindowTitle(tr("Screen of the PC under test"));
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(8, 8, 8, 8);
    auto *h = new QHBoxLayout;
    win_ = new QComboBox;
    win_->addItem(tr("Colour card (B8000)"));
    win_->addItem(tr("Mono card (B0000)"));
    win_->setCurrentIndex(QSettings().value("screen/window", 0).toInt() ? 1 : 0);
    h->addWidget(win_);
    auto *copy = new QPushButton(tr("Copy text")), *save = new QPushButton(tr("Save picture...")), *clr = new QPushButton(tr("Clear"));
    for (auto *b : {copy, save, clr}) { b->setAutoDefault(false); h->addWidget(b); }
    top_ = new QCheckBox(tr("Always on top"));
    top_->setChecked(QSettings().value("screen/top", false).toBool());
    h->addWidget(top_);
    h->addStretch(1);
    info_ = new QLabel;
    info_->setObjectName("muted");
    h->addWidget(info_);
    v->addLayout(h);
    view_ = new ScreenView;
    view_->setScreen(&scr_, &regs_);
    v->addWidget(view_, 1);
    foot_ = new QLabel;
    foot_->setToolTip(tr("F11: full screen"));
    foot_->setStyleSheet("font-size:15px");
    foot_->setTextFormat(Qt::RichText);
    v->addWidget(foot_);
    if (top_->isChecked()) setWindowFlag(Qt::WindowStaysOnTopHint, true);
    connect(win_, &QComboBox::currentIndexChanged, this, [this](int i) {
        QSettings().setValue("screen/window", i);
        aop_scr_clear(&scr_);
        request(AOP_SCF_RESEND);
        refresh();
    });
    connect(copy, &QPushButton::clicked, this, [this] { QApplication::clipboard()->setText(view_->text()); });
    connect(save, &QPushButton::clicked, this, [this] {
        const QString fn = QFileDialog::getSaveFileName(this, tr("Save picture"), "screen.png", "PNG (*.png)");
        if (!fn.isEmpty()) view_->grab().save(fn);
    });
    connect(clr, &QPushButton::clicked, this, [this] { aop_scr_clear(&scr_); request(AOP_SCF_CLEAR); refresh(); });
    connect(top_, &QCheckBox::toggled, this, &ScreenPanel::setTop);
    // Many changes arrive in a burst: draw at most ~30 times a second
    paint_.setSingleShot(true);
    paint_.setInterval(33);
    connect(&paint_, &QTimer::timeout, this, &ScreenPanel::refresh);
    refresh();
}

void ScreenPanel::setTop(bool on)
{
    QSettings().setValue("screen/top", on);
    const bool vis = isVisible();
    setWindowFlag(Qt::WindowStaysOnTopHint, on);   // hides the window
    if (vis) show();
}

void ScreenPanel::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_F11) { isFullScreen() ? showNormal() : showFullScreen(); return; }
    if (e->key() == Qt::Key_Escape && isFullScreen()) { showNormal(); return; }
    QWidget::keyPressEvent(e);
}

void ScreenPanel::request(uint8_t extra)
{
    aop_screen_cfg_t c{};
    c.flags = uint8_t(AOP_SCF_SEND | extra);
    c.window = uint8_t(win_->currentIndex());
    if (link_) link_->send(AOP_NODE_ISA, AOP_SCREEN_CFG, &c, sizeof c);
}

void ScreenPanel::setLink(Link *l)
{
    link_ = l;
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
    if (f.hdr.type == AOP_SCREEN_REGS && f.payload.size() >= int(sizeof regs_)) {
        std::memcpy(&regs_, p, sizeof regs_);
        haveRegs_ = true;
    } else if (f.hdr.type == AOP_SCREEN_DATA && f.payload.size() >= int(sizeof(aop_screen_hdr_t))) {
        if (p[0] != uint8_t(win_->currentIndex())) return;   // still on its way from before the switch
        if (aop_scr_apply(&scr_, p, size_t(f.payload.size())) <= 0) return;
    } else return;
    if (!paint_.isActive()) paint_.start();
}

void ScreenPanel::onPost(int code, const QString &meaning) { post_ = code; postText_ = meaning; if (!paint_.isActive()) paint_.start(); }
void ScreenPanel::onReset(bool asserted) { reset_ = asserted; if (!paint_.isActive()) paint_.start(); }

void ScreenPanel::refresh()
{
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
    info_->setText(chars ? tr("%1 x %2 text, %3").arg(g.cols).arg(g.rows).arg(colours ? tr("colours") : tr("no colours seen")) : QString());
    info_->setToolTip(colours ? QString() : tr("A 16-bit video card gets the colours on the 16-bit part of the slot, which the Rev 2.17 card does not read."));
    foot_->setText(QString("<b style='color:#FFC94D'>%1</b>&nbsp; %2").arg(post_ < 0 ? tr("POST --") : tr("POST %1").arg(post_, 2, 16, QChar('0')).toUpper(), postText_.toHtmlEscaped()) +
                   (reset_ ? tr(" &nbsp; RESET") : QString()) + (sim_ ? tr(" &nbsp;&nbsp; <span style='color:#8A9099'>SIMULATED PC, not a real capture</span>") : QString()));
    view_->update();
}
