#include "serialpanel.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QTextStream>
#include <QVBoxLayout>
#include <cstring>

namespace {
const char *kPort[AOP_SER_PORTS] = {"COM1", "COM2", "COM3", "COM4", "E9"};
}

SerialPanel::SerialPanel(QWidget *parent) : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    auto *h = new QHBoxLayout;
    QSettings st;
    for (int p = 0; p < AOP_SER_PORTS; p++) {
        show_[p] = new QCheckBox(p == AOP_SER_E9 ? tr("Debug E9") : kPort[p]);
        show_[p]->setChecked(st.value(QString("serial/show%1").arg(p), true).toBool());
        connect(show_[p], &QCheckBox::toggled, this, [p](bool on) { QSettings().setValue(QString("serial/show%1").arg(p), on); });
        h->addWidget(show_[p]);
    }
    view_ = new QComboBox;
    view_->addItem(tr("Text"));
    view_->addItem(tr("Hex"));
    h->addWidget(view_);
    stamps_ = new QCheckBox(tr("Timestamps"));
    stamps_->setChecked(true);
    h->addWidget(stamps_);
    auto *clr = new QPushButton(tr("Clear"));
    auto *save = new QPushButton(tr("Save..."));
    connect(clr, &QPushButton::clicked, this, &SerialPanel::clearAll);
    connect(save, &QPushButton::clicked, this, [this] {
        const QString fn = QFileDialog::getSaveFileName(this, tr("Save serial log"), "serial_log.txt", "Text (*.txt)");
        if (fn.isEmpty()) return;
        QFile f(fn);
        if (f.open(QIODevice::WriteOnly | QIODevice::Text)) f.write(all_.toUtf8());
    });
    h->addWidget(clr);
    h->addWidget(save);
    h->addStretch(1);
    v->addLayout(h);
    auto *w = new QHBoxLayout;
    w->addWidget(new QLabel(tr("Watch for")));
    watch_ = new QLineEdit(st.value("serial/watch").toString());
    watch_->setPlaceholderText(tr("text the PC should print, e.g. PASS or Starting MS-DOS"));
    connect(watch_, &QLineEdit::textChanged, this, [](const QString &t) { QSettings().setValue("serial/watch", t); });
    w->addWidget(watch_, 1);
    alert_ = new QCheckBox(tr("Alert when seen"));
    alert_->setChecked(st.value("serial/alert", true).toBool());
    connect(alert_, &QCheckBox::toggled, this, [](bool on) { QSettings().setValue("serial/alert", on); });
    w->addWidget(alert_);
    v->addLayout(w);
    out_ = new QPlainTextEdit;
    out_->setReadOnly(true);
    out_->setMaximumBlockCount(50000);
    out_->setLineWrapMode(QPlainTextEdit::NoWrap);
    QFont mf("Consolas");
    mf.setStyleHint(QFont::Monospace);
    out_->setFont(mf);
    out_->setPlaceholderText(tr("Nothing yet. The ISA card (monitor bitstream) shows here what the PC under test writes to "
                                "COM1-4 and to the debug port E9 - no serial cable needed. Text the PC receives is not "
                                "visible on the bus."));
    v->addWidget(out_, 1);
    counts_ = new QLabel(" ");
    counts_->setObjectName("muted");
    v->addWidget(counts_);
}

void SerialPanel::clearAll()
{
    out_->clear();
    all_.clear();
    for (int p = 0; p < AOP_SER_PORTS; p++) { line_[p].clear(); tail_[p].clear(); count_[p] = 0; }
    counts_->setText(" ");
}

void SerialPanel::appendOut(const QString &s)
{
    all_ += s + "\n";
    if (all_.size() > 4000000) all_ = all_.right(3000000);
    out_->appendPlainText(s);
}

void SerialPanel::flushLine(int p, bool partial)
{
    if (line_[p].isEmpty() && partial) return;
    const QString prefix = QString("%1%2  ").arg(kPort[p], -4)
                               .arg(stamps_->isChecked() ? QString("  %1 s").arg(lineT_[p], 10, 'f', 3) : QString());
    if (show_[p]->isChecked()) appendOut(prefix + line_[p] + (partial ? " ..." : ""));
    line_[p].clear();
}

void SerialPanel::onFrame(const Frame &f, double t)
{
    if (f.hdr.type != AOP_SERIAL_DATA || f.payload.size() < int(sizeof(aop_serial_hdr_t))) return;
    aop_serial_hdr_t h;
    std::memcpy(&h, f.payload.constData(), sizeof h);
    if (h.port >= AOP_SER_PORTS) return;
    const int n = std::min<int>(h.count, f.payload.size() - int(sizeof h));
    const QByteArray d = f.payload.mid(int(sizeof h), n);
    const int p = h.port;
    count_[p] += quint64(n);
    QStringList c;
    for (int i = 0; i < AOP_SER_PORTS; i++) if (count_[i]) c << QString("%1: %2").arg(kPort[i]).arg(count_[i]);
    counts_->setText(tr("Characters captured - %1").arg(c.join("   ")));

    if (view_->currentIndex() == 1) {   // hex
        QStringList hx;
        for (char ch : d) hx << QString("%1").arg(quint8(ch), 2, 16, QChar('0')).toUpper();
        if (show_[p]->isChecked())
            appendOut(QString("%1%2  %3").arg(kPort[p], -4)
                          .arg(stamps_->isChecked() ? QString("  %1 s").arg(t, 10, 'f', 3) : QString(), hx.join(' ')));
    } else {
        for (char ch : d) {
            const quint8 u = quint8(ch);
            if (line_[p].isEmpty()) lineT_[p] = t;
            if (u == '\n') flushLine(p, false);
            else if (u == '\r') continue;
            else if (u == 8) { if (!line_[p].isEmpty()) line_[p].chop(1); }
            else if (u == '\t') line_[p] += "    ";
            else if (u < 32 || u == 127) line_[p] += QString("^%1").arg(QChar(u == 127 ? '?' : char(u + 64)));
            else line_[p] += QChar::fromLatin1(char(u));   // CP437 box characters show as Latin-1 for now
            if (line_[p].size() >= 200) flushLine(p, true);
        }
    }
    // watch for text (R56 hook): match across chunk boundaries
    tail_[p] += QString::fromLatin1(d);
    if (tail_[p].size() > 512) tail_[p] = tail_[p].right(256);
    const QString pat = watch_->text().trimmed();
    if (!pat.isEmpty() && tail_[p].contains(pat, Qt::CaseInsensitive)) {
        tail_[p].clear();
        if (alert_->isChecked()) emit matched(kPort[p], pat);
    }
}
