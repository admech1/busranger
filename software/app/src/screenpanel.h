// Live text screen of the PC under test (R9): the ISA card collects the writes to the ISA video card's text memory (monitor v10)
// and sends the changes. Works only with an ISA video card; with a 16-bit one the Rev 2.17 card sees the text, not the colours.
#pragma once
#include <QTimer>
#include <QWidget>
#include "aop_screen.h"
#include "links.h"
#include "radiopanel.h"
#include "et4000.h"
#include <QImage>
#include <QMutex>
#include <QThread>
#include <atomic>

class QCheckBox;
class QComboBox;
class QLabel;

// The picture of the card's own graphics card, over Ethernet. Its own thread: a full gigabit stream is too much for the window's.
class PictureLink : public QThread {
public:
    ~PictureLink() override { halt(); }
    void begin(const QString &to) { halt(); ip_ = to.section(':', 0, 0); port_ = uint16_t(to.section(':', 1, 1).toUInt()); if (!port_) port_ = 5015; stop_ = false; start(); }
    void halt() { stop_ = true; wait(); }
    qint64 lastMs() const { return last_; }
    uint32_t stamp() const { return stamp_; }
    QImage picture(bool blink, bool cursor, QString *mode, uint32_t *lost);
protected:
    void run() override;
private:
    QString ip_;
    uint16_t port_ = 5015;
    std::atomic<bool> stop_{true};
    std::atomic<qint64> last_{0};
    std::atomic<uint32_t> stamp_{0};
    QMutex lock_;
    Et4000 pic_;
};

class ScreenView : public KeyPad {
    Q_OBJECT
public:
    explicit ScreenView(QWidget *parent = nullptr);
    void setScreen(const aop_screen_t *s, const aop_screen_regs_t *r) { scr_ = s; regs_ = r; }
    void setColours(bool on) { colours_ = on; update(); }
    void setPicture(const QImage &i) { img_ = i; update(); }
    void setMessage(const QString &m) { if (m != msg_) { msg_ = m; update(); } }
    QString text() const;
    static QChar glyph(uint8_t c);
    QSize sizeHint() const override { return {960, 720}; }
    bool mouse() const { return mouse_; }
    void setMouse(bool on);                           // take the mouse together with the keyboard
signals:
    void mouseMoved(int dx, int dy);
    void mouseButtons(uint8_t b);                     // b0 left, b1 right
protected:
    bool event(QEvent *e) override;
    void paintEvent(QPaintEvent *) override;
private:
    const aop_screen_t *scr_ = nullptr;
    const aop_screen_regs_t *regs_ = nullptr;
    bool colours_ = false;
    QString msg_;
    QImage img_;
    void hold(bool on);
    bool mouse_ = false, held_ = false, jump_ = false;
    QPoint last_;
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
    void setEscFree(bool on);            // no sense board: Esc has nothing to stop, so it goes to the test PC
    void setBare(bool on);               // full screen: only the picture, and the bottom line while the keyboard is free
public slots:
    void setMouse(bool on) { view_->setMouse(on); }
    void newAddress() { pic_.halt(); }   // "screen/address" has changed: the next tick starts again
    void takeKeyboard();
    void setKeyboardState(const QString &text, bool good);
signals:
    void key(uint8_t usage, bool down);
    void mouseMoved(int dx, int dy);
    void mouseButtons(uint8_t b);
    void keyboardTaken(bool on);
    void tapKeys(uint8_t mods, uint8_t usage);
    void fullScreenWanted();
private:
    void pictureTick();
    bool wantsPicture() const;
    void request(uint8_t extra);
    void refresh();
    Link *link_ = nullptr;
    aop_screen_t scr_{};
    aop_screen_regs_t regs_{};
    bool haveRegs_ = false, sim_ = false;
    int post_ = -1;
    QString postText_;
    bool reset_ = false, simPic_ = false;
    QTimer paint_;
    ScreenView *view_;
    QComboBox *win_;
    QCheckBox *esc_, *gfxOn_;
    QWidget *topRow_, *keyRow_;
    bool bare_ = false;
    QLabel *info_, *foot_, *kbd_;
    PictureLink pic_;
    QTimer picTimer_, ask_;
    aop_gfx_status_t gfx_{};
    bool haveGfx_ = false, escFree_ = false;
    uint32_t stamp_ = 0;
    int blink_ = -1;
};
