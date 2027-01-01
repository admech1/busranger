#include "adaptors.h"
#include <QHBoxLayout>
#include <QHash>
#include <QHelpEvent>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSettings>
#include <QToolTip>
#include <QVBoxLayout>
#include <cmath>
#include "adaptordata.h"
#include "floppylines.h"

bool AdaptorBox::quiet = false;

namespace {
const QColor kMark[] = {QColor("#F5A623"), QColor("#4AA8FF"), QColor("#B58CFF"), QColor("#5FD38D")};   // connector 1 to 4, in the picture and over its pinout
const QColor kPin1("#FF4D4D"), kGold("#D9B45B");

struct Conn { const char *part, *title, *sub; char ribbon; double len; };   // ribbon: which way the cable leaves (l r u d), as drawn
struct Text { const char *name, *what; QVector<const char *> how; QVector<QPair<const char *, const char *>> bridges; QVector<Conn> conn; };

const char *const kRomHow[] = {
    QT_TRANSLATE_NOOP("AdaptorBox", "Switch the test PC off and pull its power plug."),
    QT_TRANSLATE_NOOP("AdaptorBox", "Take the BIOS chip out of its socket. Remember which way its notch or cut corner points."),
    QT_TRANSLATE_NOOP("AdaptorBox", "Plug the adaptor into the empty socket, with the side marked MBOARD SIDE down and pin 1 to pin 1."),
    QT_TRANSLATE_NOOP("AdaptorBox", "Put the chip into the adaptor, on the side marked BIOS SIDE, with its notch or cut corner as in the picture."),
    QT_TRANSLATE_NOOP("AdaptorBox", "Two ribbon cables with 20 wires: ROM-A to ROM A on the card, ROM-B to ROM B. The red wire goes to pin 1 at both ends."),
    QT_TRANSLATE_NOOP("AdaptorBox", "Without the ribbon cables the chip has no power and the PC does not start.")};

const Text &text(int w)
{
    static const QVector<const char *> rom(std::begin(kRomHow), std::end(kRomHow));
    static const Conn a{"J_ROMA", QT_TRANSLATE_NOOP("AdaptorBox", "ROM-A"), QT_TRANSLATE_NOOP("AdaptorBox", "to ROM A on the card: addresses"), 'd', 11}, b{"J_ROMB", QT_TRANSLATE_NOOP("AdaptorBox", "ROM-B"), QT_TRANSLATE_NOOP("AdaptorBox", "to ROM B on the card: data and control"), 'u', 11};
    static const Conn chip{"U1", QT_TRANSLATE_NOOP("AdaptorBox", "BIOS chip"), QT_TRANSLATE_NOOP("AdaptorBox", "seen from above"), 0, 0};
    static const QVector<QPair<const char *, const char *>> big = {
        {"27C010, 27C020", "JP1V, JP31V"}, {"27C040", QT_TRANSLATE_NOOP("AdaptorBox", "JP1V, JP31 to A18")}, {"27C080", QT_TRANSLATE_NOOP("AdaptorBox", "JP1 to A19, JP31 to A18")}, {"28F010, 28F020", QT_TRANSLATE_NOOP("AdaptorBox", "JP1V, JP31 to /WE")},
        {"29F010, 29F020, 39SF010, 39SF020, 29EE010", QT_TRANSLATE_NOOP("AdaptorBox", "JP31 to /WE")}, {"29F040, 39SF040", QT_TRANSLATE_NOOP("AdaptorBox", "JP1 to A18, JP31 to /WE")}};
    static const Text t[AdaptorBox::COUNT] = {
        {QT_TRANSLATE_NOOP("AdaptorBox", "BIOS chip, 24 pins"), QT_TRANSLATE_NOOP("AdaptorBox", "For BIOS chips 2716 (2 KB) and 2732 (4 KB), as in early PCs and XTs and on option cards. Not for the 8 KB chips with 24 pins of the IBM 5150. "
                                    "Choose 8 KB in the app: a 4 KB chip then appears twice in the file, a 2 KB chip four times."), rom,
         {{"2732", QT_TRANSLATE_NOOP("AdaptorBox", "JP21 to A11")}, {"2716", QT_TRANSLATE_NOOP("AdaptorBox", "JP21 to VCC")}}, {chip, a, b}},
        {QT_TRANSLATE_NOOP("AdaptorBox", "BIOS chip, 28 pins"), QT_TRANSLATE_NOOP("AdaptorBox", "For BIOS chips of 8 to 64 KB: 2764, 27128, 27256, 27512, 28C64 and 28C256. Most XT, AT, 286 and 386 boards."), rom,
         {{"2764, 27128", "JP1V, JP27V"}, {"27256", QT_TRANSLATE_NOOP("AdaptorBox", "JP1V, JP27 to A14")}, {"27512", QT_TRANSLATE_NOOP("AdaptorBox", "JP1 to A15, JP27 to A14")}, {"28C64", QT_TRANSLATE_NOOP("AdaptorBox", "JP27 to /WE")}, {"28C256", QT_TRANSLATE_NOOP("AdaptorBox", "JP1 to A14, JP27 to /WE")}}, {chip, a, b}},
        {QT_TRANSLATE_NOOP("AdaptorBox", "BIOS chip, 32 pins"), QT_TRANSLATE_NOOP("AdaptorBox", "For long BIOS chips of 128 KB and more: 27C010 to 27C080, 28F, 29F, 39SF and 29EE010. Late 386, 486 and Pentium boards. The app reads up to 256 KB."), rom, big, {chip, a, b}},
        {QT_TRANSLATE_NOOP("AdaptorBox", "BIOS chip, square (PLCC32)"), QT_TRANSLATE_NOOP("AdaptorBox", "For small square BIOS chips with 32 pins of 128 KB and more: 27C010 to 27C080, 28F, 29F, 39SF and 29EE010. 486 to Pentium III boards. The app reads up to 256 KB."), rom, big,
         {chip, a, b}},
        {QT_TRANSLATE_NOOP("AdaptorBox", "Keyboard module"), QT_TRANSLATE_NOOP("AdaptorBox", "Sits at the test PC's keyboard socket and types what this computer or a Bluetooth keyboard sends. It has no cable to the card: the keys come by radio."),
         {QT_TRANSLATE_NOOP("AdaptorBox", "Switch the test PC off before you plug anything into its keyboard socket."),
          QT_TRANSLATE_NOOP("AdaptorBox", "J1 goes to the PC's keyboard socket, with a PS/2 cable that has a plug at both ends. An XT or AT with the large round socket also needs a PS/2 to 5-pin DIN adaptor. The module gets its power from there."),
          QT_TRANSLATE_NOOP("AdaptorBox", "An ordinary keyboard can go into J2. It works until you type from this computer, and again 2 seconds after your last key."),
          QT_TRANSLATE_NOOP("AdaptorBox", "The button leaves the PC to the ordinary keyboard. Press it again to change back."),
          QT_TRANSLATE_NOOP("AdaptorBox", "Light on: the module is the PC's keyboard. Blinking: it hears no card. Off: the ordinary keyboard is in use, or the PC is off.")}, {},
         {{"J1", QT_TRANSLATE_NOOP("AdaptorBox", "J1: to the PC"), QT_TRANSLATE_NOOP("AdaptorBox", "as you look into the socket"), 0, 0}, {"J2", QT_TRANSLATE_NOOP("AdaptorBox", "J2: an ordinary keyboard"), QT_TRANSLATE_NOOP("AdaptorBox", "if you like, as you look into the socket"), 0, 0}}},
        {QT_TRANSLATE_NOOP("AdaptorBox", "Floppy: a real drive on the card"), QT_TRANSLATE_NOOP("AdaptorBox", "The card moves a floppy drive by itself, for \"A real drive, moved by hand\" and the drive test."),
         {QT_TRANSLATE_NOOP("AdaptorBox", "Switch everything off first."), QT_TRANSLATE_NOOP("AdaptorBox", "The drive's flat cable goes on the long connector, red wire to pin 1. A drive on the plug behind the twist is drive A, before the twist drive B."),
          QT_TRANSLATE_NOOP("AdaptorBox", "The drive must not be connected to the PC's floppy controller at the same time."),
          QT_TRANSLATE_NOOP("AdaptorBox", "Two ribbon cables with 20 wires: ROM-A to ROM A on the card, ROM-B to ROM B. The red wire goes to pin 1 at both ends."),
          QT_TRANSLATE_NOOP("AdaptorBox", "The drive gets its power from the PC's power supply, not from this board.")}, {},
         {{"JC_DRV", QT_TRANSLATE_NOOP("AdaptorBox", "To the drive"), QT_TRANSLATE_NOOP("AdaptorBox", "floppy cable, 34 wires"), 'd', 8}, {"J_ROMA_C", QT_TRANSLATE_NOOP("AdaptorBox", "ROM-A"), QT_TRANSLATE_NOOP("AdaptorBox", "to ROM A on the card: to the drive"), 'd', 11}, {"J_ROMB_C", QT_TRANSLATE_NOOP("AdaptorBox", "ROM-B"), QT_TRANSLATE_NOOP("AdaptorBox", "to ROM B on the card: from the drive"), 'u', 8}}},
        {QT_TRANSLATE_NOOP("AdaptorBox", "Floppy: listen between PC and drive"), QT_TRANSLATE_NOOP("AdaptorBox", "Goes between the PC's floppy controller and its drive. Every wire goes straight through and the card only listens."),
         {QT_TRANSLATE_NOOP("AdaptorBox", "Switch the test PC off first."), QT_TRANSLATE_NOOP("AdaptorBox", "The cable from the PC's floppy controller goes on \"To controller\"."), QT_TRANSLATE_NOOP("AdaptorBox", "A second floppy cable goes from \"To drive\" to the drive. Only one of the two cables may have a twist."),
          QT_TRANSLATE_NOOP("AdaptorBox", "Two ribbon cables with 20 wires: ROM-A to ROM A on the card, ROM-B to ROM B. The red wire goes to pin 1 at both ends.")}, {},
         {{"JT_CTRL", QT_TRANSLATE_NOOP("AdaptorBox", "To controller"), QT_TRANSLATE_NOOP("AdaptorBox", "floppy cable from the PC, 34 wires"), 'l', 8}, {"JT_DRV", QT_TRANSLATE_NOOP("AdaptorBox", "To drive"), QT_TRANSLATE_NOOP("AdaptorBox", "same pins as \"To controller\""), 'r', 4.5}, {"J_ROMA_T", QT_TRANSLATE_NOOP("AdaptorBox", "ROM-A"), QT_TRANSLATE_NOOP("AdaptorBox", "to ROM A on the card: to the drive"), 'l', 0},
          {"J_ROMB_T", QT_TRANSLATE_NOOP("AdaptorBox", "ROM-B"), QT_TRANSLATE_NOOP("AdaptorBox", "to ROM B on the card: from the drive"), 'r', 11}}},
        {QT_TRANSLATE_NOOP("AdaptorBox", "Floppy: the card as a drive"), QT_TRANSLATE_NOOP("AdaptorBox", "The card takes the place of a floppy drive on the PC's own floppy cable. This is board rev D, not the older rev C. The app can't start this yet."),
         {QT_TRANSLATE_NOOP("AdaptorBox", "Switch the test PC off first."), QT_TRANSLATE_NOOP("AdaptorBox", "Take the PC's floppy cable off the drive and put it on the long connector, red wire to pin 1. Behind the twist the card is drive A, before the twist drive B."),
          QT_TRANSLATE_NOOP("AdaptorBox", "Two ribbon cables with 20 wires: ROM-A to ROM A on the card, ROM-B to ROM B. The red wire goes to pin 1 at both ends.")}, {},
         {{"JF", QT_TRANSLATE_NOOP("AdaptorBox", "From the PC"), QT_TRANSLATE_NOOP("AdaptorBox", "floppy cable, 34 wires"), 'd', 8}, {"J_ROMA", QT_TRANSLATE_NOOP("AdaptorBox", "ROM-A"), QT_TRANSLATE_NOOP("AdaptorBox", "to ROM A on the card: from the PC"), 'l', 11}, {"J_ROMB", QT_TRANSLATE_NOOP("AdaptorBox", "ROM-B"), QT_TRANSLATE_NOOP("AdaptorBox", "to ROM B on the card: to the PC"), 'r', 11}}}};
    return t[w];
}

const AdBoard &board(int w) { return adaptorBoards()[w]; }
const AdPart *part(int w, const char *id) { for (const auto &p : board(w).parts) if (!qstrcmp(p.id, id)) return &p; return nullptr; }

int floppyLine(const QByteArray &s)
{
    static const char *const n[fl::LINES] = {"DENS", "MOTA", "SELB", "SELA", "MOTB", "DIR", "STEP", "WDATA", "WGATE", "SIDE", "INDEX", "TRK00", "WPT", "RDATA", "DSKCHG"};
    for (int i = 0; i < fl::LINES; i++) if (s == n[i]) return i;
    return -1;
}

QString label(const char *sig)
{
    const QByteArray s = sig;
    if (s == "DIR") return AdaptorBox::tr("Direction");
    if (const int l = floppyLine(s); l >= 0) return floppyLineName(l, false);
    if (s.isEmpty()) return AdaptorBox::tr("not used");
    if (s == "GND") return AdaptorBox::tr("ground");
    if (s == "5V_CARD") return AdaptorBox::tr("5 V, card");
    if (s == "5V_PC") return AdaptorBox::tr("5 V, PC");
    if (s == "CE_PC") return AdaptorBox::tr("/CE from PC");
    if (s == "CE_CHIP") return AdaptorBox::tr("/CE to chip");
    if (s == "LOW") return AdaptorBox::tr("held low");
    if (s == "THROUGH") return AdaptorBox::tr("only through");
    if (s == "DATA") return AdaptorBox::tr("data");
    if (s == "CLK") return AdaptorBox::tr("clock");
    if (s == "5V") return "5 V";
    if (s == "PIN1") return AdaptorBox::tr("JP1");
    if (s.startsWith("PIN")) return "JP" + s.mid(3);
    return s;
}

QColor colour(const char *sig, const QPalette &p)
{
    const QByteArray s = sig;
    if (s.isEmpty() || s == "GND") return QColor("#8A9099");
    if (s.startsWith("5V")) return QColor("#FF7A6B");
    if (s.startsWith("PIN")) return QColor("#F5A623");
    return p.color(QPalette::WindowText);
}

void mark(QPainter &g, QPointF c, int i, double r = 9)
{
    g.save();
    g.setPen(Qt::NoPen);
    g.setBrush(kMark[i % 4]);
    g.drawEllipse(c, r, r);
    g.setPen(Qt::black);
    QFont f = g.font();
    f.setPixelSize(int(r * 1.4));
    f.setBold(true);
    g.setFont(f);
    g.drawText(QRectF(c.x() - r, c.y() - r, 2 * r, 2 * r), Qt::AlignCenter, QString::number(i + 1));
    g.restore();
}

// ================================================================ the board from above
class Picture : public QWidget {
public:
    using QWidget::QWidget;
    void set(int w) { w_ = w; update(); }
    QSize sizeHint() const override { return {560, 290}; }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter g(this);
        g.setRenderHint(QPainter::Antialiasing);
        const AdBoard &b = board(w_);
        const Text &t = text(w_);
        QRectF box = QPolygonF(b.outline).boundingRect(), all = box;
        for (const auto &c : t.conn) {
            const AdPart *p = part(w_, c.part);
            if (c.ribbon == 'l') all.setLeft(std::min(all.left(), p->x - c.len));
            if (c.ribbon == 'r') all.setRight(std::max(all.right(), p->x + p->w + c.len));
            if (c.ribbon == 'u') all.setTop(std::min(all.top(), p->y - c.len));
            if (c.ribbon == 'd') all.setBottom(std::max(all.bottom(), p->y + p->h + c.len));
        }
        const double k = std::min({(width() - 16) / all.width(), (height() - 16) / all.height(), 9.0});
        k_ = k;
        o_ = QPointF((width() - all.width() * k) / 2 - all.left() * k, (height() - all.height() * k) / 2 - all.top() * k);
        const auto at = [&](double x, double y) { return QPointF(x * k, y * k) + o_; };
        QPolygonF out;
        for (const auto &p : b.outline) out << at(p.x(), p.y());
        g.setPen(QPen(QColor("#0B3D22"), 1.5));
        g.setBrush(QColor("#14603A"));
        g.drawPolygon(out);
        QFont small = font();
        small.setPixelSize(11);
        g.setFont(small);
        int n = 0;
        QHash<QByteArray, int> no;
        for (const auto &c : t.conn) no[c.part] = n++;
        for (const auto &c : t.conn) {
            const AdPart &p = *part(w_, c.part);
            if (c.ribbon && c.len) ribbon(g, QRectF(at(p.x, p.y), QSizeF(p.w * k, p.h * k)), p, c);
        }
        for (const auto &p : b.parts) if (p.kind != 'J') draw(g, p);
        for (const auto &p : b.parts) if (p.kind == 'J') draw(g, p);
        for (const auto &c : t.conn) {                                       // the numbers
            const AdPart &p = *part(w_, c.part);
            const QRectF r(at(p.x, p.y), QSizeF(p.w * k, p.h * k));
            const bool wide = p.w > p.h;
            QPointF m = r.center();
            if (p.kind == 'H') {                                             // the end of the connector away from pin 1
                const QPointF one = at(p.pins[0].x, p.pins[0].y);
                m = wide ? QPointF(one.x() < m.x() ? r.right() - 2.2 * k : r.left() + 2.2 * k, m.y()) : QPointF(m.x(), one.y() < m.y() ? r.bottom() - 2.2 * k : r.top() + 2.2 * k);
            }
            mark(g, m, no[c.part], p.kind == 'H' ? std::clamp(1.8 * k, 6., 11.) : 11);
        }
    }
    bool event(QEvent *e) override
    {
        if (e->type() != QEvent::ToolTip) return QWidget::event(e);
        const auto *h = static_cast<QHelpEvent *>(e);
        const Text &t = text(w_);
        for (const auto &c : t.conn) for (const auto &p : part(w_, c.part)->pins)
            if ((QPointF(p.x * k_, p.y * k_) + o_ - h->pos()).manhattanLength() < 1.3 * k_) {
                QToolTip::showText(h->globalPos(), AdaptorBox::tr("%1, pin %2: %3").arg(AdaptorBox::tr(c.title), p.n, label(p.sig)), this);
                return true;
            }
        QToolTip::hideText();
        return true;
    }
private:
    void draw(QPainter &g, const AdPart &p)
    {
        const double k = k_;
        const auto at = [&](double x, double y) { return QPointF(x * k, y * k) + o_; };
        const QRectF r(at(p.x, p.y), QSizeF(p.w * k, p.h * k));
        const QColor white("#E8F0EA");
        g.setPen(QPen(white, 1));
        g.setBrush(Qt::NoBrush);
        if (p.kind == 'H' || p.kind == 'C') g.setBrush(QColor("#1C2126"));
        if (p.kind == 'M') g.setBrush(QColor("#2A2140"));
        if (p.kind == 'P') g.setBrush(QColor("#4A3B26"));
        if (p.under) g.setPen(QPen(p.kind == 'J' ? QColor("#FFD479") : white, 1, Qt::DashLine));
        if (p.kind == 'S') g.setBrush(QColor("#30363D"));
        if (p.kind == 'L') { g.setBrush(QColor("#6FE36F")); g.drawEllipse(r.center(), 1.6 * k, 1.6 * k); g.drawText(QPointF(r.left() + 5 * k, r.center().y()), AdaptorBox::tr("light")); return; }
        if (p.kind == 'M') {                                                 // its opening looks over the edge of the board
            const bool up = p.pins[0].y > p.pins[4].y ? false : true;
            const QRectF body(r.left(), up ? at(0, 0).y() - 2 * k : r.top(), r.width(), up ? r.bottom() - at(0, 0).y() + 2 * k : at(0, 20.64).y() + 2 * k - r.top());
            g.drawRoundedRect(body, 3, 3);
            g.drawText(QRectF(body.left(), up ? body.top() + 3 : body.bottom() - 17, body.width(), 14), Qt::AlignCenter, p.id);
            return;
        }
        if (p.kind == 'P') {                                                 // the cut corner is between pin 4 and pin 5
            QPolygonF o;
            o << r.topLeft() << r.topRight() << r.bottomRight() << r.bottomLeft() + QPointF(1.6 * k, 0) << r.bottomLeft() - QPointF(0, 1.6 * k);
            g.drawPolygon(o);
        } else g.drawRect(r);
        if (p.kind == 'S') { g.setBrush(QColor("#8A9099")); g.drawEllipse(r.center(), 1.7 * k, 1.7 * k); g.drawText(QRectF(r.left() - 60, r.bottom() + 1, r.width() + 120, 14), Qt::AlignCenter, AdaptorBox::tr("button")); return; }
        if (p.kind == 'U') { g.drawText(r, Qt::AlignCenter, AdaptorBox::tr("ESP32-S3 module\n(underside)")); return; }
        if (p.kind == 'J') {
            g.setPen(Qt::NoPen);
            g.setBrush(QColor("#FFD479"));
            for (const auto &q : p.pins) g.drawRect(QRectF(at(q.x, q.y) - QPointF(.6 * k, .42 * k), QSizeF(1.2 * k, .84 * k)));
            QFont f = g.font(), s = f;
            s.setPixelSize(10);
            g.setFont(s);
            const QRectF l(r.right() + 1, r.center().y() - 6, g.fontMetrics().horizontalAdvance(p.id) + 4, 12);
            g.fillRect(l, QColor("#1C2126"));
            g.setPen(QColor("#FFD479"));
            g.drawText(l, Qt::AlignCenter, p.id);
            g.setFont(f);
            return;
        }
        if (p.kind == 'C') {                                                 // the notch at the left
            g.setBrush(QColor("#0E1114"));
            const QRectF in = r.adjusted(0, 5.2 * k, 0, -5.2 * k);
            g.drawRect(in);
            g.setBrush(QColor("#14603A"));
            g.drawPie(QRectF(in.left() - 1.5 * k, in.center().y() - 1.5 * k, 3 * k, 3 * k), -90 * 16, 180 * 16);
        }
        for (const auto &q : p.pins) {
            const bool one = !qstrcmp(q.n, "1");
            g.setPen(Qt::NoPen);
            g.setBrush(one ? kPin1 : kGold);
            const double s = p.kind == 'P' ? .45 : .75;
            if (one && p.kind != 'P') g.drawRect(QRectF(at(q.x, q.y) - QPointF(s * k, s * k), QSizeF(2 * s * k, 2 * s * k)));
            else if (p.kind == 'P') g.drawRect(QRectF(at(q.x, q.y) - QPointF(s * k, s * k), QSizeF(2 * s * k, 2 * s * k)));
            else g.drawEllipse(at(q.x, q.y), s * k, s * k);
        }
        const auto &q = p.pins[0];                                           // "1" beside pin 1, on the side away from the others
        QPointF d = p.w > p.h ? QPointF(q.x < p.x + p.w / 2 ? -2.6 : 2.6, 0) : QPointF(0, q.y < p.y + p.h / 2 ? -2.6 : 2.6);
        if (p.kind == 'P') d = QPointF(2, 0);
        if (p.kind == 'C') d = QPointF(0, -2.2);
        g.setPen(kPin1.lighter(125));
        QFont f = g.font(), b = f;
        b.setBold(true);
        b.setPixelSize(12);
        g.setFont(b);
        g.drawText(QRectF(at(q.x + d.x(), q.y + d.y()) - QPointF(10, 8), QSizeF(20, 16)), Qt::AlignCenter, "1");
        g.setFont(f);
    }
    void ribbon(QPainter &g, const QRectF &r, const AdPart &p, const Conn &c)
    {
        const double k = k_, n = p.pins.size(), pitch = 1.27 * k, wide = n * pitch;
        const QPointF one = QPointF(p.pins[0].x * k, p.pins[0].y * k) + o_;
        const bool ud = c.ribbon == 'u' || c.ribbon == 'd';
        const bool low = ud ? one.x() < r.center().x() : one.y() < r.center().y();      // pin 1 at the left or top end
        QRectF q = ud ? QRectF(r.center().x() - wide / 2, c.ribbon == 'u' ? r.top() - c.len * k : r.bottom(), wide, c.len * k)
                      : QRectF(c.ribbon == 'l' ? r.left() - c.len * k : r.right(), r.center().y() - wide / 2, c.len * k, wide);
        g.setPen(Qt::NoPen);
        g.setBrush(QColor(176, 182, 190, 235));
        g.drawRect(q);
        g.setPen(QPen(QColor(120, 126, 134), 1));
        for (int i = 1; i < n; i++) ud ? g.drawLine(QPointF(q.left() + i * pitch, q.top()), QPointF(q.left() + i * pitch, q.bottom())) : g.drawLine(QPointF(q.left(), q.top() + i * pitch), QPointF(q.right(), q.top() + i * pitch));
        g.setPen(Qt::NoPen);
        g.setBrush(QColor("#E02020"));
        const double s = std::max(3., pitch);
        g.drawRect(ud ? QRectF(low ? q.left() : q.right() - s, q.top(), s, q.height()) : QRectF(q.left(), low ? q.top() : q.bottom() - s, q.width(), s));
    }
    int w_ = 0;
    double k_ = 1;
    QPointF o_;
};

// ================================================================ one connector with the name of every pin
class Pinout : public QWidget {
public:
    Pinout(int board, int n, QWidget *parent) : QWidget(parent), w_(board), n_(n), c_(text(board).conn[n]), p_(*part(board, c_.part))
    {
        const int rows = p_.kind == 'P' ? 0 : p_.pins.size() / 2;
        setFixedSize(p_.kind == 'P' ? 360 : 300, p_.kind == 'P' ? 350 : p_.kind == 'M' ? 210 : 46 + rows * 17);
        setAccessibleName(AdaptorBox::tr(c_.title));
        QString d;
        for (const auto &q : p_.pins) d += QString("%1 %2, ").arg(q.n, label(q.sig));
        setAccessibleDescription(d);
    }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter g(this);
        g.setRenderHint(QPainter::Antialiasing);
        QFont f = font();
        f.setPixelSize(12);
        QFont b = f;
        b.setBold(true);
        g.setFont(f);
        mark(g, {11, 11}, n_);
        g.setFont(b);
        g.setPen(palette().color(QPalette::WindowText));
        g.drawText(QPointF(26, 13), AdaptorBox::tr(c_.title));
        g.setFont(f);
        g.setPen(QColor("#8A9099"));
        g.drawText(QPointF(26, 28), AdaptorBox::tr(c_.sub));
        if (p_.kind == 'P') { square(g); return; }
        if (p_.kind == 'M') { round(g); return; }
        const bool chip = p_.kind == 'C';
        const int n = p_.pins.size(), rows = n / 2;
        const double y0 = 40, mid = width() / 2., half = 38;
        g.setPen(QPen(QColor("#8A9099"), 1));
        g.setBrush(QColor("#1C2126"));
        g.drawRoundedRect(QRectF(mid - half, y0 - 3, 2 * half, rows * 17 + 5), 3, 3);
        g.setBrush(palette().color(QPalette::Window));
        if (chip) g.drawPie(QRectF(mid - 7, y0 - 10, 14, 14), 180 * 16, 180 * 16);
        else g.drawRect(QRectF(mid - half - 1, y0 + rows * 17 / 2. - 12, 6, 24));   // the notch of the connector, on the side of pin 1
        for (int i = 0; i < n; i++) {
            const bool left = chip ? i < rows : i % 2 == 0;
            const int row = chip ? (left ? i : n - 1 - i) : i / 2;
            pin(g, p_.pins[i], left, mid + (left ? -1 : 1) * (chip ? half : 12), y0 + row * 17 + 8.5, half, mid, chip);
        }
    }
private:
    void pin(QPainter &g, const AdPin &q, bool left, double x, double y, double half, double mid, bool chip)
    {
        const bool one = !qstrcmp(q.n, "1");
        g.setPen(Qt::NoPen);
        g.setBrush(one ? kPin1 : kGold);
        if (chip) g.drawRect(QRectF(left ? x - 6 : x, y - 3, 6, 6));
        else if (one) g.drawRect(QRectF(x - 4, y - 4, 8, 8));
        else g.drawEllipse(QPointF(x, y), 4, 4);
        g.setPen(one ? kPin1.lighter(125) : QColor("#B9C0C8"));
        const double nx = chip ? (left ? mid - half + 4 : mid + half - 26) : (left ? mid - half + 7 : mid + half - 23);
        g.drawText(QRectF(nx, y - 8, chip ? 22 : 17, 16), (left ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignVCenter, QString(q.n));
        g.setPen(colour(q.sig, palette()));
        g.drawText(left ? QRectF(0, y - 8, mid - half - (chip ? 9 : 6), 16) : QRectF(mid + half + 9, y - 8, width() - mid - half - 6, 16), (left ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter, label(q.sig));
    }
    void square(QPainter &g)                                                 // pin 1 in the middle at the top, counted against the clock
    {
        const QRectF r(width() / 2. - 95, 100, 190, 190);
        QPolygonF o;
        o << r.topLeft() + QPointF(14, 0) << r.topRight() << r.bottomRight() << r.bottomLeft() << r.topLeft() + QPointF(0, 14);
        g.setPen(QPen(QColor("#8A9099"), 1));
        g.setBrush(QColor("#1C2126"));
        g.drawPolygon(o);
        for (int i = 0; i < 32; i++) {
            const int s = i < 4 || i > 28 ? 0 : i < 13 ? 1 : i < 20 ? 2 : 3;   // top, left, bottom, right
            const int k = s == 0 ? (i < 4 ? 3 - i : 35 - i) : s == 1 ? i - 4 : s == 2 ? i - 13 : 28 - i;
            const double across = (s % 2 ? 9 : 7), d = (k - (across - 1) / 2) * 20;
            g.save();
            const AdPin &q = p_.pins[i];
            const bool one = i == 0;
            const QPointF c = r.center();
            if (s == 1 || s == 3) {
                const bool left = s == 1;
                const double x = left ? r.left() : r.right(), y = c.y() + d;
                g.setPen(Qt::NoPen);
                g.setBrush(kGold);
                g.drawRect(QRectF(left ? x - 5 : x, y - 3, 5, 6));
                g.setPen(QColor("#B9C0C8"));
                g.drawText(QRectF(left ? x + 4 : x - 26, y - 8, 22, 16), (left ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignVCenter, QString(q.n));
                g.setPen(colour(q.sig, palette()));
                g.drawText(left ? QRectF(0, y - 8, x - 9, 16) : QRectF(x + 9, y - 8, width() - x - 9, 16), (left ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter, label(q.sig));
            } else {
                const bool up = s == 0;
                g.translate(c.x() + d, up ? r.top() : r.bottom());
                g.setPen(Qt::NoPen);
                g.setBrush(one ? kPin1 : kGold);
                g.drawRect(QRectF(-3, up ? -5 : 0, 6, 5));
                g.setPen(one ? kPin1.lighter(125) : QColor("#B9C0C8"));
                g.drawText(QRectF(-10, up ? 3 : -19, 20, 16), Qt::AlignCenter, QString(q.n));
                g.rotate(-90);
                g.setPen(colour(q.sig, palette()));
                g.drawText(up ? QRectF(9, -8, 62, 16) : QRectF(-69, -8, 60, 16), (up ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignVCenter, label(q.sig));
            }
            g.restore();
        }
    }
    void round(QPainter &g)                                                  // mini-DIN with 6 pins, looking into the socket: 6 5, 4 3, 2 1
    {
        const QPointF c(width() / 2., 118);
        g.setPen(QPen(QColor("#8A9099"), 2));
        g.setBrush(QColor("#1C2126"));
        g.drawEllipse(c, 66, 66);
        g.setPen(Qt::NoPen);
        g.setBrush(QColor("#8A9099"));
        g.drawRect(QRectF(c.x() - 9, c.y() - 67, 18, 9));                    // the slot
        g.setBrush(QColor("#0E1114"));
        g.drawRect(QRectF(c.x() - 8, c.y() - 30, 16, 26));                   // the block in the middle
        const QPointF at[6] = {{14, 42}, {-14, 42}, {44, 6}, {-44, 6}, {30, -34}, {-30, -34}};
        for (int i = 0; i < 6; i++) {
            const QPointF p = c + at[i];
            const AdPin &q = p_.pins[i];
            g.setPen(Qt::NoPen);
            g.setBrush(i ? kGold : kPin1);
            g.drawEllipse(p, 5, 5);
            g.setPen(i ? QColor("#B9C0C8") : kPin1.lighter(125));
            g.drawText(QRectF(p.x() - 10, p.y() + (i < 2 ? -21 : 5), 20, 16), Qt::AlignCenter, QString(q.n));
            const bool left = at[i].x() < 0;
            g.setPen(QPen(QColor("#5A616A"), 1));
            const double lx = c.x() + (left ? -74 : 74);
            g.drawLine(p + QPointF(left ? -6 : 6, 0), QPointF(lx, p.y()));
            g.setPen(colour(q.sig, palette()));
            g.drawText(left ? QRectF(0, p.y() - 8, lx - 3, 16) : QRectF(lx + 3, p.y() - 8, width() - lx - 3, 16), (left ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter, label(q.sig));
        }
    }
    int w_, n_;
    const Conn &c_;
    const AdPart &p_;
};

QString key(int w) { return QString("adaptors/seen/") + board(w).id; }
}

QString AdaptorBox::name(int w) { return tr(text(w).name); }
bool AdaptorBox::seen(int w) { return QSettings().value(key(w)).toBool(); }
void AdaptorBox::forget() { QSettings().remove("adaptors/seen"); }

void AdaptorBox::show(QWidget *parent, int which)
{
    auto *d = new AdaptorBox(parent->window(), which, {});
    d->open();
}

void AdaptorBox::first(QWidget *parent, int which, std::function<void()> go)
{
    if (quiet || seen(which)) { if (go) go(); return; }
    auto *d = new AdaptorBox(parent->window(), which, std::move(go));
    d->open();
}

AdaptorBox::AdaptorBox(QWidget *parent, int which, std::function<void()> go) : QDialog(parent), go_(std::move(go))
{
    setAttribute(Qt::WA_DeleteOnClose);
    setObjectName("adaptorBox");
    setWindowTitle(tr("Adaptor"));
    auto *v = new QVBoxLayout(this);
    if (which <= Plcc32) {                                                   // four adaptors for the same job: the chip decides
        auto *h = new QHBoxLayout;
        h->addWidget(new QLabel(tr("Which chip is in the PC?")));
        const QString n[] = {tr("24 pins"), tr("28 pins"), tr("32 pins"), tr("square, 32 pins")};
        for (int i = Dip24; i <= Plcc32; i++) {
            auto *b = new QPushButton(n[i]);
            b->setCheckable(true);
            b->setStyleSheet("QPushButton:checked { background: #2458A6; border-color: #4AA8FF; }");
            b->setAutoDefault(false);
            connect(b, &QPushButton::clicked, this, [this, i] { set(i); });
            tabs_ << b;
            h->addWidget(b);
        }
        h->addStretch(1);
        v->addLayout(h);
    }
    auto *body = new QWidget;
    auto *bv = new QVBoxLayout(body);
    title_ = new QLabel;
    bv->addWidget(title_);
    what_ = new QLabel;
    what_->setWordWrap(true);
    bv->addWidget(what_);
    auto *h = new QHBoxLayout;
    picture_ = new Picture;
    
    h->addWidget(picture_, 5);
    how_ = new QLabel;
    how_->setWordWrap(true);
    how_->setTextFormat(Qt::RichText);
    how_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    h->addWidget(how_, 5);
    bv->addLayout(h);
    bv->addStretch(1);
    area_ = new QScrollArea;
    area_->setWidgetResizable(true);
    area_->setFrameShape(QFrame::NoFrame);
    area_->setWidget(body);
    v->addWidget(area_, 1);
    auto *f = new QHBoxLayout;
    auto *where = new QLabel(tr("You find this picture again in the Adaptors menu."));
    where->setObjectName("muted");
    f->addWidget(where, 1);
    if (go_) {
        auto *no = new QPushButton(tr("Not now"));
        no->setAutoDefault(false);
        connect(no, &QPushButton::clicked, this, &QDialog::reject);
        f->addWidget(no);
    }
    auto *ok = new QPushButton(go_ ? tr("It is connected, go on") : tr("Close"));
    ok->setObjectName("primary");
    ok->setDefault(true);
    connect(ok, &QPushButton::clicked, this, &QDialog::accept);
    f->addWidget(ok);
    v->addLayout(f);
    connect(this, &QDialog::accepted, this, [this] { if (go_) go_(); });
    set(which);
    const QSize room = (parent->screen() ? parent->screen()->availableSize() : QSize(1280, 720)) - QSize(40, 80);
    resize(QSize(which == Tap ? 1285 : 1060, which == Plcc32 || which == Dip32 ? 880 : which == Keyboard ? 620 : 830).boundedTo(room));
}

void AdaptorBox::set(int w)
{
    which_ = w;
    QSettings().setValue(key(w), true);
    for (int i = 0; i < tabs_.size(); i++) tabs_[i]->setChecked(i == w);
    const Text &t = text(w);
    title_->setText(QString("<span style='font-size:16px'><b>%1</b></span>").arg(name(w).toHtmlEscaped()));
    what_->setText(tr(t.what));
    picture_->setMinimumSize(500, w == Keyboard ? 150 : w == Tap ? 340 : 290);
    picture_->setMaximumHeight(w == Keyboard ? 190 : 380);
    static_cast<Picture *>(picture_)->set(w);
    QString s = "<ol style='margin-left:-22px'>";
    for (const char *l : t.how) s += "<li style='margin-bottom:4px'>" + tr(l).toHtmlEscaped() + "</li>";
    s += "</ol>";
    if (!t.bridges.isEmpty()) {
        s += "<b>" + tr("Solder bridges on the underside") + "</b><table cellspacing='0' cellpadding='2'>";
        for (const auto &b : t.bridges) s += "<tr><td>" + QString(b.first) + "&nbsp;&nbsp;</td><td style='color:#F5A623'>" + tr(b.second).toHtmlEscaped() + "</td></tr>";
        s += "</table>" + (w == Dip24 ? tr("JP21 to VCC gives the card's 5 V to a pin that also goes to the PC's socket. Use it only with the adaptor on the table, never plugged into the PC.")
                                      : tr("The bridges with a V give the card's 5 V to a pin that also goes to the PC's socket. Use them only with the adaptor on the table, never plugged into the PC."));
    }
    how_->setText(s);
    delete pins_;
    pins_ = new QWidget;
    auto *h = new QHBoxLayout(pins_);
    h->setContentsMargins(0, 6, 0, 0);
    for (int i = 0; i < t.conn.size(); i++) h->addWidget(new Pinout(w, i, pins_), 0, Qt::AlignTop);
    h->addStretch(1);
    auto *bv = static_cast<QVBoxLayout *>(area_->widget()->layout());
    bv->insertWidget(bv->count() - 1, pins_);
}

QString AdaptorBox::check()
{
    if (adaptorBoards().size() != COUNT) return "boards";
    for (int w = 0; w < COUNT; w++) {
        for (const auto &c : text(w).conn) {
            const AdPart *p = part(w, c.part);
            if (!p) return QString("%1: no %2").arg(board(w).id, c.part);
            for (int i = 0; i < p->pins.size(); i++) {
                const AdPin &q = p->pins[i];
                if (QByteArray(q.n).toInt() != i + 1) return QString("%1 %2: pin %3").arg(board(w).id, c.part, q.n);
                if (const int l = floppyLine(q.sig); l >= 0 && p->pins.size() == 34 && floppyLinePin(l) != i + 1) return QString("%1 %2: floppy pin %3").arg(board(w).id, c.part, q.n);
                if (p->pins.size() == 34 && i % 2 == 0 && qstrcmp(q.sig, "GND")) return QString("%1 %2: pin %3 is not ground").arg(board(w).id, c.part, q.n);
            }
        }
    }
    return {};
}
