// Board test window: runs the ISA card Rev 2.17 test plan (docs/hardware-test/ISA_Rev2.17_TEST_PLAN.md and
// ISA_Rev2.17_BRINGUP_PARTIAL.md) against the RP2350B test firmware. Results are kept per board unique ID.
#pragma once
#include <QDialog>
#include <QQueue>
#include <QTimer>
#include <QVector>
#include "links.h"

class QLabel;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QCheckBox;
class QGridLayout;

class BoardTest : public QDialog {
    Q_OBJECT
public:
    explicit BoardTest(QWidget *parent = nullptr);
    void setLink(Link *link);
    void onFrame(const Frame &f);
    static QString hwRevText(uint8_t node, uint8_t rev);
    // Strip a Xilinx .bit header -> raw configuration bytes (as .bin). Returns the input if it is not a .bit file.
    static QByteArray bitToBin(const QByteArray &file, QString *info = nullptr);

private:
    struct Pending { aop_test_cmd_t cmd; QString step, name; };
    QWidget *buildPower();
    QWidget *buildRp();
    QWidget *buildFpga();
    QWidget *buildTouch();
    void run(uint8_t test, const QString &step, const QString &name, uint8_t a8 = 0, uint16_t a16 = 0, uint32_t a32 = 0);
    void sendNext();
    void onResult(const aop_test_result_t &r);
    void onSnapshot(const aop_slot_snapshot_t &s);
    void onFwStatus(const aop_fw_status_t &s);
    void record(const QString &step, const QString &name, bool pass, const QString &values);
    void uploadBitstream();
    void uploadChunk();
    void runBench();
    void setStream(bool on);
    void resetTouch();
    QString reportPath() const;
    void exportHtml();

    Link *link_ = nullptr;
    QQueue<Pending> queue_;
    bool busy_ = false;
    Pending current_{};
    QTimer timeout_;
    QString uid_ = QStringLiteral("unknown"), hwRev_, fw_;
    uint32_t fallbackHz_ = 10000000;

    // upload
    QByteArray image_;
    uint32_t upOffset_ = 0;
    bool uploading_ = false;
    int upStage_ = 0;                   // 1 BEGIN sent, 2 chunk sent, 3 END sent

    // widgets
    QLabel *header_ = nullptr;
    QTableWidget *rails_ = nullptr, *results_ = nullptr;
    QCheckBox *railsAuto_ = nullptr;
    QTimer railsTimer_;
    QSpinBox *frames_ = nullptr, *prbsSecs_ = nullptr, *clkMhz_ = nullptr;
    QProgressBar *upBar_ = nullptr;
    QLabel *slotLbl_ = nullptr, *clockLbl_ = nullptr, *touchInfo_ = nullptr;
    QPushButton *streamBtn_ = nullptr;
    bool streaming_ = false;
    QVector<QLabel *> lamp_;            // 80 FPGA lines then 10 RP lines
    QVector<int> last_, changes_;       // last level (-1 unknown), changes seen since reset
};
