// The 34-pin floppy cable by hand: a light for every line, drive select, motor, head movement, side, density and the write gate.
// The card reaches the cable through its BIOS module and one of the adaptors of Board 2.
#pragma once
#include <QTimer>
#include <QWidget>
#include <functional>
#include "links.h"

class DiskServer;
class Lamp;
class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;

namespace fl { enum Line { DENS, MOTA, SELB, SELA, MOTB, DIR, STEP, WDATA, WGATE, SIDE, INDEX, TRK00, WPT, RDATA, DSKCHG, LINES }; }   // bit numbers of enum aop_floppy_line

struct FloppyType { const char *name; int tracks, heads, rpm, stepUs; bool shugart; const char *note; };
QString floppyLineName(int line, bool shugart);
int floppyLinePin(int line);                                                 // on the 34-pin cable
const QVector<FloppyType> &floppyTypes();                                   // every drive the 34-pin adaptor can move

class FloppyLines : public QWidget {
    Q_OBJECT
public:
    enum Way { Slot, Drive, Listen, Emulate };                              // how the card is connected to the floppy lines
    explicit FloppyLines(DiskServer *s, QWidget *parent = nullptr);
    void setLink(Link *l);
    void onFrame(const Frame &f);
    void setWay(int w);
    int way() const;
    void setType(int t);
    void setOn(bool on);
    void set(fl::Line l, bool on);
    void step(int n);                                                       // + = towards the middle
    void go(int track);
    void home();
    // for the automatic test
    void steps(int n);                                                      // not limited to the tracks of the disk
    void setMany(uint16_t mask, uint16_t lines);
    void setBusy(bool on);                                                  // the test has the drive: no switches by hand meanwhile
    bool linked() const { return link_; }
    const FloppyType &type() const;
    QString typeName() const;
    void writeGate();                                                       // asks first
    const aop_floppy_lines_t &status() const { return s_; }
    bool lit(fl::Line l) const;
    QString text() const;
    std::function<bool(const QString &)> confirm;
signals:
    void wayChanged(int way);
    void news();                                                            // status() is new
    void cable(bool on, bool shugart, int tracks);                          // the card has a real cable: its lines can be recorded
private:
    void send(uint8_t op, uint16_t mask = 0, uint16_t lines = 0, uint16_t steps = 0, uint8_t flags = 0, uint32_t key = 0);
    void names();
    void refresh();
    void slotLights();
    Link *link_ = nullptr;
    DiskServer *srv_;
    aop_floppy_lines_t s_{};
    aop_fdrive_status_t fd_{};
    bool haveFd_ = false, busy_ = false;
    QTimer beat_, quiet_, slot_;
    int goal_ = -1;                                                         // track wanted once the heads have found track 0
    uint16_t slotLines_ = 0;
    int late_ = 0;                                                          // result of the last movement, repeated by the card in every message
    QString problem_;
    QComboBox *way_, *type_;
    QPushButton *pic_, *run_, *wg_, *in_, *out_, *go_, *home_;
    QSpinBox *track_;
    QLabel *state_, *note_, *where_;
    Lamp *lamp_[fl::LINES];
    QLabel *name_[fl::LINES];
    QCheckBox *box_[fl::LINES] = {};
};
