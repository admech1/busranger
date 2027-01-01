// "BIOS tools" and "Video BIOS" panels.
//   - BIOS tools: two BIOS files next to each other, from a file, from the reads seen on the bus, or from the chip through the ROM cable (PC off):
//     details, checksums, and every difference. Files need no card.
//   - Video BIOS: the images kept on this computer; one of them goes into the card, then the test PC restarts.
#pragma once
#include <QDialog>
#include <QTimer>
#include <QWidget>
#include <functional>
#include "biosfile.h"
#include "links.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QTableWidget;

class BiosTools : public QWidget {
    Q_OBJECT
public:
    explicit BiosTools(QWidget *parent = nullptr);
    void setLink(Link *l);
    void onFrame(const Frame &f);                      // ROMEMU_*
    bool load(int side, const QString &file);
    void set(int side, const QString &name, const QByteArray &data);
    void readChip(int side, int kb);                   // through the ROM cable, PC off
    const BiosFile &file(int side) const { return f_[side]; }
    QString result() const;
    std::function<QByteArray(QString *what)> fromBus;  // the ROM window the card has listened to; empty = nothing complete (what says why)
signals:
    void read(int side, bool ok);
protected:
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dropEvent(QDropEvent *e) override;
private:
    void save(int side);
    void refresh();
    void showRange(int row);
    void say(const QString &t, bool bad = false);
    void ask();
    void chipEnd(const QString &err);
    BiosFile f_[2];
    BiosDiff d_;
    Link *link_ = nullptr;
    QLabel *name_[2], *result_, *msg_;
    QPushButton *save_[2], *clear_[2], *chip_[2];
    QTableWidget *facts_, *ranges_;
    QPlainTextEdit *hex_;
    QProgressBar *bar_;
    QTimer wait_;
    int side_ = 0, size_ = 0, phase_ = 0, tries_ = 0;  // 1 = the card is reading the chip, 2 = fetching
    uint32_t crc_ = 0;
    uint8_t seq_ = 0;                                  // of the read command: other status answers are not for us
    QByteArray got_;
};

// The card stands in for the BIOS chip through the ROM cable: image into the module, then take the socket over. Both only with the PC off.
class RomEmu : public QWidget {
    Q_OBJECT
public:
    explicit RomEmu(QWidget *parent = nullptr);
    void setLink(Link *l);
    void onFrame(const Frame &f);
    bool load(const QString &file);
    void use();
    void realChip();
    const aop_romemu_status_t &status() const { return st_; }
    static QByteArray fit(const QByteArray &d, int chip);   // repeated until the chip is full; empty = does not fit
signals:
    void done(bool ok);
    void note(const QString &text);
protected:
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dropEvent(QDropEvent *e) override;
private:
    void send(uint8_t op);
    void chunk();
    void end(const QString &err);
    void show();
    void say(const QString &t, bool bad);
    Link *link_ = nullptr;
    QLabel *state_, *file_, *msg_;
    QComboBox *kind_, *chip_;
    QCheckBox *auto_, *report_;
    QPushButton *use_, *real_;
    QPlainTextEdit *log_;
    QProgressBar *bar_;
    QTimer wait_;
    QString name_;
    QByteArray data_, image_;
    aop_romemu_status_t st_{};
    bool have_ = false;
    int phase_ = 0, off_ = 0, len_ = 0, tries_ = 0;    // 1 disarm, 2 config, 3 image, 4 check, 5 save, 6 arm, 9 back to the real chip, 10 and 11 ask first
    uint8_t seq_ = 0;
    uint32_t crc_ = 0;
};

class VideoBios : public QWidget {
    Q_OBJECT
public:
    explicit VideoBios(QWidget *parent = nullptr);
    void setLink(Link *l);
    void onFrame(const Frame &f);                      // GFX_STATUS, FW_STATUS while busy() 
    bool busy() const { return phase_ != 0; }
    void addFiles(const QStringList &files);
    QStringList names() const;
    void select(const QString &name);
    void start();                                      // the selected one into the card, then restart the PC
    void startAt(int place);                           // the same into this place of the card; -1 = a free one
    void use(int place);                               // one that is in the card already, from the PC's next start on
    void rename(int place, const QString &name);
    void removeFromCard(int place);
    const aop_vbios_list_t *inCard() const { return haveL_ ? &l_ : nullptr; }
    static QString nameFor(const QString &file);       // as the card's menu will show it: plain letters, at most 24
    static QString folder();                           // where the images are kept
    static QString problem(const QByteArray &d);       // empty = the card will take it
signals:
    void done(bool ok);
    void note(const QString &text);
protected:
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dropEvent(QDropEvent *e) override;
private:
    void refresh();
    void showState();
    void next();
    void vb(uint8_t op, int place, const QString &name = {});
    void begin();
    void finish();
    QString cardName(int place) const;
    int cardRow() const;
    void end(const QString &err);
    QByteArray current(QString *name = nullptr) const;
    Link *link_ = nullptr;
    QComboBox *model_;
    QTableWidget *list_;
    QLabel *state_, *about_, *msg_;
    QPushButton *load_, *remove_, *off_;
    QCheckBox *restart_;
    QProgressBar *bar_;
    QTimer wait_;
    QByteArray image_;
    aop_gfx_status_t st_{};
    bool haveSt_ = false;
    int phase_ = 0, off0_ = 0;                         // 1 begin, 2 chunks, 3 end, 4 restart, 5 name, 6 choose, 7 rename or delete, 8 use
    aop_vbios_list_t l_{};                             // the video BIOSes in the card
    bool haveL_ = false;                               // else older firmware: one place only
    int place_ = 0;
    uint8_t seq_ = 0;
    QString name_;
    QWidget *card_;
    QTableWidget *in_;
    QComboBox *to_;
    QLabel *toLbl_;
    QPushButton *use_, *ren_, *del_;
};
