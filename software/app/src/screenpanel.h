// Live text screen of the PC under test (R9): the ISA card collects the writes to the ISA video card's text memory (monitor v10)
// and sends the changes. Works only with an ISA video card; with a 16-bit one the Rev 2.17 card sees the text, not the colours.
#pragma once
#include <QTimer>
#include <QWidget>
#include "aop_screen.h"
#include "links.h"

class QCheckBox;
class QComboBox;
class QLabel;

class ScreenView : public QWidget {
    Q_OBJECT
public:
    explicit ScreenView(QWidget *parent = nullptr);
    void setScreen(const aop_screen_t *s, const aop_screen_regs_t *r) { scr_ = s; regs_ = r; }
    void setColours(bool on) { colours_ = on; update(); }
    void setMessage(const QString &m) { if (m != msg_) { msg_ = m; update(); } }
    QString text() const;
    static QChar glyph(uint8_t c);
    QSize sizeHint() const override { return {960, 720}; }
protected:
    void paintEvent(QPaintEvent *) override;
private:
    const aop_screen_t *scr_ = nullptr;
    const aop_screen_regs_t *regs_ = nullptr;
    bool colours_ = false;
    QString msg_;
};

class ScreenPanel : public QWidget {
    Q_OBJECT
public:
    explicit ScreenPanel(QWidget *parent = nullptr);
    void setLink(Link *l);
    void onFrame(const Frame &f);
    void onPost(int code, const QString &meaning);
    void onReset(bool asserted);
    QString text() const { return view_->text(); }
protected:
    void keyPressEvent(QKeyEvent *e) override;
private:
    void request(uint8_t extra);
    void refresh();
    void setTop(bool on);
    Link *link_ = nullptr;
    aop_screen_t scr_{};
    aop_screen_regs_t regs_{};
    bool haveRegs_ = false, sim_ = false;
    int post_ = -1;
    QString postText_;
    bool reset_ = false;
    QTimer paint_;
    ScreenView *view_;
    QComboBox *win_;
    QCheckBox *top_;
    QLabel *info_, *foot_;
};
