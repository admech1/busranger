#include "floppytest.h"
#include "floppylines.h"
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

// Limits. 1.5 % is what most drives' data sheets allow; the lower ones are Claude's picks, TO CHECK on real drives.
static const double kSpeedFail = 1.5, kSpeedWorn = 1.0, kWobbleFail = 1.5, kWobbleWorn = 0.5;
static const int kRounds = 3;
static const uint16_t kFromDrive = AOP_FL_INDEX | AOP_FL_TRACK0 | AOP_FL_WPROT | AOP_FL_RDATA | AOP_FL_DSKCHG;
static const uint16_t kHands = AOP_FL_DENSITY | AOP_FL_MOTOR_A | AOP_FL_SELECT_B | AOP_FL_SELECT_A | AOP_FL_MOTOR_B | AOP_FL_SIDE1;
static qint64 ms() { return QDateTime::currentMSecsSinceEpoch(); }
static QString n1(double v) { return QString::number(v, 'f', 1); }
static const char *const kRow[] = {QT_TRANSLATE_NOOP("FloppyTest", "Index pulse"), QT_TRANSLATE_NOOP("FloppyTest", "Motor speed"), QT_TRANSLATE_NOOP("FloppyTest", "Track 0"), QT_TRANSLATE_NOOP("FloppyTest", "Stepping"), QT_TRANSLATE_NOOP("FloppyTest", "Write protect")};

FloppyTest::FloppyTest(FloppyLines *lines, QWidget *parent) : QWidget(parent), l_(lines)
{
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    auto *h = new QHBoxLayout;
    run_ = new QPushButton;
    run_->setObjectName("primary");
    drive_ = new QComboBox;
    disk_ = new QComboBox;
    disk_->addItems({tr("none, or not known"), tr("yes, writable"), tr("yes, write protected")});
    disk_->setToolTip(tr("Speed and index need a disk. Knowing which one is in lets the test judge write protect. Nothing is ever written."));
    copy_ = new QPushButton(tr("Copy result"));
    h->addWidget(run_);
    h->addWidget(drive_);
    h->addWidget(new QLabel(tr("Disk in it")));
    h->addWidget(disk_);
    h->addStretch(1);
    h->addWidget(copy_);
    v->addLayout(h);
    table_ = new QWidget;
    auto *tv = new QVBoxLayout(table_);
    tv->setContentsMargins(0, 0, 0, 0);
    head_ = new QLabel;
    head_->setWordWrap(true);
    tv->addWidget(head_);
    auto *g = new QGridLayout;
    g->setVerticalSpacing(2);
    for (int i = 0; i < ROWS; i++) {
        mark_[i] = new QLabel;
        val_[i] = new QLabel;
        val_[i]->setWordWrap(true);
        g->addWidget(mark_[i], i, 0, Qt::AlignTop);
        g->addWidget(new QLabel(tr(kRow[i])), i, 1, Qt::AlignTop);
        g->addWidget(val_[i], i, 2);
    }
    g->setColumnStretch(2, 1);
    tv->addLayout(g);
    more_ = new QLabel;
    more_->setObjectName("muted");
    more_->setWordWrap(true);
    tv->addWidget(more_);
    v->addWidget(table_);
    table_->hide();
    clock_.setInterval(40);
    connect(&clock_, &QTimer::timeout, this, &FloppyTest::tick);
    connect(run_, &QPushButton::clicked, this, [this] { running() ? stop(tr("Stopped.")) : start(); });
    connect(copy_, &QPushButton::clicked, this, [this] { QGuiApplication::clipboard()->setText(report()); });
    connect(l_, &FloppyLines::news, this, &FloppyTest::news);
    connect(l_, &FloppyLines::cable, this, &FloppyTest::refresh);
    refresh();
}

void FloppyTest::setDisk(int d) { disk_->setCurrentIndex(d); }
void FloppyTest::setDrive(int n) { drive_->setCurrentIndex(n); }
bool FloppyTest::at0() const { return l_->status().lines & AOP_FL_TRACK0; }

void FloppyTest::start()
{
    if (running() || l_->way() != FloppyLines::Drive || !l_->linked()) return;
    const auto &t = l_->type();
    tracks_ = t.tracks; rpm_ = t.rpm; stepMs_ = (t.stepUs + 999) / 1000; shugart_ = t.shugart;
    const int d = std::max(0, drive_->currentIndex());
    static const uint16_t sh[] = {AOP_FL_MOTOR_A, AOP_FL_SELECT_B, AOP_FL_SELECT_A};
    sel_ = shugart_ ? sh[d] : d ? AOP_FL_SELECT_B : AOP_FL_SELECT_A;
    motor_ = shugart_ || d ? AOP_FL_MOTOR_B : AOP_FL_MOTOR_A;
    hunt_ = shugart_ && !d;                                         // the card's own search for track 0 only knows the two select lines of a PC
    for (int i = 0; i < ROWS; i++) { res_[i] = Empty; txt_[i].clear(); }
    advice_.clear(); why_.clear();
    health_ = NoHealth;
    round_ = lost_ = 0; reached_ = -1; inputs_ = 0; dens_ = early_ = false; slow_ = 0;
    took_ = !l_->status().on;
    back_ = l_->status().lines & kHands;
    l_->setBusy(true);
    go(Take);
    if (took_) l_->setOn(true);
    clock_.start();
    refresh();
}

void FloppyTest::stop(const QString &why)
{
    if (!running()) return;
    phase_ = Idle;
    clock_.stop();
    for (int i = 0; i < ROWS; i++) if (res_[i] == Running) { res_[i] = Empty; txt_[i].clear(); }
    if (l_->status().on) { if (took_) l_->setOn(false); else l_->setMany(kHands, back_); }
    l_->setBusy(false);
    if (!why.isEmpty()) { health_ = NoHealth; why_ = why; }
    refresh();
}

void FloppyTest::go(Phase p)
{
    phase_ = p;
    since_ = still_ = ms();
    samples_ = gaps_ = 0;
    lo_ = 99999; hi_ = 0; sum_ = 0;
    const auto run = [this](Row r, const QString &t) { put(r, Running, t); };
    if (p == Spin) run(Index, tr("waiting for the disk to turn"));
    if (p == Measure) run(Speed, tr("measuring"));
    if (p == Home) { count_ = 0; run(Track0, tr("looking for it")); from_ = l_->status().steps; if (!hunt_) l_->home(); else move(0); }
    if (p == In) { run(Steps, tr("across the disk and back, %1 of %2").arg(round_ + 1).arg(kRounds)); move(tracks_ - 1); }
    if (p == Out) move(-(tracks_ - 2));
    if (p == Last) move(-1);
    if (p == More) { count_ = 0; move(-1); }
    if (p == CountIn) { run(Steps, tr("something is wrong, counting the tracks")); move(tracks_ - 1); }
    if (p == CountOut) { count_ = 0; move(-1); }
}

void FloppyTest::put(Row r, Result x, const QString &t) { res_[r] = x; txt_[r] = t; refresh(); }
void FloppyTest::move(int n) { want_ = std::abs(n); from_ = l_->status().steps; since_ = still_ = ms(); if (n) l_->steps(n); }

bool FloppyTest::moved() const { return l_->status().steps - from_ >= uint32_t(want_) && ms() - still_ > 160 + stepMs_; }

void FloppyTest::news()
{
    if (!running()) return;
    const auto &s = l_->status();
    if (phase_ == Take) return;
    if (!s.on) { stop(tr("The card let go of the drive before the test was done.")); return; }
    inputs_ |= uint16_t((s.lines | s.changed) & kFromDrive);
    if (s.steps != stepsSeen_) { stepsSeen_ = s.steps; still_ = ms(); }
    if (phase_ == Measure) {
        if (!s.rpm_x10) { gaps_++; return; }
        samples_++;
        lo_ = std::min(lo_, int(s.rpm_x10)); hi_ = std::max(hi_, int(s.rpm_x10)); sum_ += s.rpm_x10 / 10.0;
    }
}

void FloppyTest::tick()
{
    const auto &s = l_->status();
    const qint64 t = ms() - since_;
    const auto stuck = [&] { if (t > want_ * (stepMs_ + 1) + 3000) { stop(tr("The card did not move the heads. Try again.")); return true; } return false; };
    switch (phase_) {
    case Idle: break;
    case Take:
        if (s.on && t > 150) { l_->setMany(kHands, uint16_t(sel_ | motor_)); stepsSeen_ = s.steps; go(Spin); }
        else if (t > 3000) stop(tr("The card did not take the drive. The line above says why."));
        break;
    case Spin:                                                      // up to speed: the card's number is the mean of the last four turns
        if (!s.rpm_x10) still_ = ms();
        if (s.rpm_x10 && ms() - still_ > 1800) go(Measure);
        else if (t > 6000) { put(Index, Unknown, {}); go(Home); }     // judged at the end, when all lines have been seen
        break;
    case Measure:
        if (t > 2500) judgeSpeed();
        break;
    case Density:
        if (t > 2500) { dens_ = true; go(Measure); }
        break;
    case Home:
        if (hunt_ && !at0() && moved() && s.steps - from_ < 90) {
            const uint32_t f = from_;
            if (count_ < 90) { count_++; l_->steps(-1); from_ = f; want_ = count_; still_ = ms(); }
            break;
        }
        if (at0() && ms() - still_ > 250 + stepMs_) { count_ = int(s.steps - from_); txt_[Track0] = count_ ? tr("found after %1 steps").arg(count_) : tr("the heads were already there"); go(In); }
        else if (s.err == AOP_RX_NO_TRACK0 || (hunt_ && !at0() && moved()) || t > 90 * qint64(hunt_ ? 350 : stepMs_ + 1) + 2500) {
            put(Track0, Fail, tr("not reported after 90 steps towards the edge"));
            advise(tr("Look at the track 0 sensor and its connector, and whether the head carriage moves at all. Old grease on the rails can hold it."));
            put(Steps, Unknown, tr("needs track 0"));
            finish();
        }
        break;
    case In:
        if (stuck() || !moved()) break;
        if (at0()) {
            put(Track0, Fail, tr("the line stays on, also %1 steps away from the edge").arg(tracks_ - 1));
            put(Steps, Unknown, tr("can't be told apart: the heads don't move, or the track 0 sensor is stuck"));
            advise(tr("Watch the head carriage during the test. If it doesn't move, clean and oil the rails and check the step motor. If it moves, the track 0 sensor is dirty or broken."));
            finish();
            break;
        }
        if (res_[Track0] == Running) put(Track0, Pass, txt_[Track0]);
        go(Out);
        break;
    case Out:                                                       // to track 1: track 0 must not be there yet
        if (stuck() || !moved()) break;
        if (at0()) { early_ = true; lost_++; go(CountIn); } else go(Last);
        break;
    case Last:
        if (stuck() || !moved()) break;
        if (at0()) { if (++round_ < kRounds) go(In); else tracksDone(); } else { lost_++; go(More); }
        break;
    case More:                                                      // too few steps out: how many
        if (stuck() || !moved()) break;
        if (at0() || count_ >= 89) { count_++; reached_ = at0() ? -count_ : -1000; tracksDone(); } else { count_++; move(-1); }
        break;
    case CountIn:
        if (stuck() || !moved()) break;
        if (at0()) { reached_ = 0; tracksDone(); } else go(CountOut);
        break;
    case CountOut:
        if (stuck() || !moved()) break;
        count_++;
        if (at0() || count_ >= tracks_ + 8) { reached_ = count_; tracksDone(); } else move(-1);
        break;
    }
}

void FloppyTest::judgeSpeed()
{
    if (!samples_ || gaps_) {
        put(Index, Fail, tr("the pulses come and go"));
        put(Speed, Unknown, tr("needs steady index pulses"));
        advise(tr("Check that the disk sits right and turns freely, then the index sensor and the motor or belt."));
        go(Home);
        return;
    }
    const double v = sum_ / samples_, off = (v - rpm_) / rpm_ * 100, wob = (hi_ - lo_) / 10.0 / v * 100;
    if (rpm_ == 360 && !dens_ && std::abs(v - 300) < 300 * 0.03) {  // many 1.2 MB drives have a second speed on the density line
        slow_ = v;
        l_->setMany(AOP_FL_DENSITY, AOP_FL_DENSITY);
        go(Density);
        return;
    }
    if (std::abs(off) > 30) {
        put(Index, Fail, tr("%1 pulses a minute, %2 expected: pulses are missing, or there are too many").arg(n1(v)).arg(rpm_));
        put(Speed, Unknown, tr("needs one index pulse for each turn"));
        advise(tr("Clean the index sensor. A hard sectored disk, with many index holes, also gives this."));
        go(Home);
        return;
    }
    put(Index, Pass, tr("one for each turn, every %1 ms").arg(n1(60000 / v)));
    const QString is = tr("%1 turns a minute, %2 expected (%3%4 %), changes by %5 %").arg(n1(v)).arg(rpm_).arg(off < 0 ? "" : "+", n1(off), n1(wob)) + (dens_ && slow_ > 0 ? tr("; %1 with the density line off").arg(n1(slow_)) : QString());
    if (rpm_ == 360 && std::abs(v - 300) < 9) {
        put(Speed, Fail, is);
        advise(tr("The drive turns at 300 instead of 360. If it is a 1.2 MB drive, a jumper may be set wrong. If it is another drive, choose the right type and test again."));
    } else {
        const bool bad = std::abs(off) > kSpeedFail, shaky = wob > kWobbleFail;
        put(Speed, bad || shaky ? Fail : std::abs(off) > kSpeedWorn || wob > kWobbleWorn ? Worn : Pass, is);
        if (rpm_ == 300 && std::abs(v - 360) < 11) advise(tr("This is the speed of a 1.2 MB drive. Choose the right drive type above and test again."));
        else if (std::abs(off) > kSpeedWorn && wob <= kWobbleWorn) advise(off < 0 ? tr("Too slow: clean the drive hub, and replace the belt if it has one. Then adjust the speed, if the drive has a trimmer for it.") : tr("Too fast: adjust the speed, if the drive has a trimmer for it. On a belt drive, check that the belt sits right."));
        if (wob > kWobbleWorn) advise(tr("The speed is not steady: try another disk first. Then replace the belt if it has one, and check the motor bearing and the capacitors of the motor board."));
    }
    go(Home);
}

void FloppyTest::tracksDone()
{
    const int far = tracks_ - 1;
    const QString rails = tr("Clean the head rails and the step screw, and put a little fresh oil on them. If steps still get lost, the step motor or its driver is weak.");
    if (!lost_) put(Steps, Pass, tr("%1 tracks in and back to track 0, %2 times, no step lost").arg(far).arg(kRounds));
    else if (!early_) {
        put(Steps, Fail, reached_ == -1000 ? tr("the heads did not come back to track 0") : tr("%1 steps lost on the way back").arg(-reached_));
        advise(rails);
    } else if (tracks_ == 80 && reached_ >= 34 && reached_ <= 44) {
        put(Steps, Unknown, tr("the heads stop at track %1: this looks like a drive with 40 tracks or fewer").arg(reached_));
        advise(tr("Choose the right drive type above and test again. If it really has 80 tracks, something blocks the heads half way."));
    } else {
        put(Steps, Fail, reached_ >= far ? tr("steps lost on the way in, not every time") : tr("the heads only got to track %1 of %2").arg(reached_).arg(far));
        advise(rails);
    }
    finish();
}

void FloppyTest::finish()
{
    const uint16_t in = l_->status().lines;
    const int d = disk_->currentIndex();
    const bool silent = !(inputs_ & kFromDrive), noDisk = !shugart_ && in & AOP_FL_DSKCHG && res_[Track0] == Pass;     // after so many steps this line only stays on without a disk
    if (silent) {
        for (int i = 0; i < ROWS; i++) put(Row(i), Unknown, tr("no answer from the drive"));
        advice_.clear();
    } else {
        if (res_[Index] == Unknown) {
            put(Speed, Unknown, tr("needs a turning disk"));
            if (d == NotKnown || noDisk) put(Index, Unknown, noDisk ? tr("the drive says there is no disk in it: put one in and test again") : tr("no pulses: put a disk in and test again"));
            else {
                put(Index, Fail, tr("no pulses, although there is a disk in the drive"));
                advise(tr("See whether the disk turns. If not: motor, belt or motor board. If it does: the index sensor."));
            }
        }
        const bool wp = in & AOP_FL_WPROT;
        const QString is = wp ? tr("the drive says: write protected") : tr("the drive says: not write protected");
        if (d == NotKnown || noDisk) put(Protect, Unknown, is + ". " + tr("Say which disk is in it to have this judged"));
        else if (wp == (d == Protected)) put(Protect, Pass, is);
        else if (!wp && tracks_ == 35) put(Protect, Unknown, is + ". " + tr("Many drives of this type don't have this line"));
        else { put(Protect, Fail, is + ". " + (wp ? tr("The disk is writable") : tr("The disk is protected"))); advise(wp ? tr("Clean the write protect sensor or switch.") : tr("Clean the write protect sensor or switch. Until it works, this drive can write on protected disks.")); }
    }
    int fails = 0, worn = 0, passed = 0;
    for (Result r : res_) { fails += r == Fail; worn += r == Worn; passed += r == Pass; }
    QStringList bad;
    for (int i = 0; i < ROWS; i++) if (res_[i] == (fails ? Fail : Worn)) bad << tr(kRow[i]);
    health_ = silent ? Incomplete : fails ? Faulty : worn ? WornOut : res_[Speed] == Pass && res_[Track0] == Pass && res_[Steps] == Pass ? Good : Incomplete;
    switch (health_) {
    case Good: why_ = tr("The motor keeps its speed and the heads go where they should. Whether it reads disks without errors is not tested."); break;
    case WornOut: why_ = tr("It works, but it is close to its limits: %1.").arg(bad.join(", ")); break;
    case Faulty: why_ = tr("Not right: %1.").arg(bad.join(", ")); break;
    default:
        why_ = silent ? tr("No drive answers here. Check its power, the cable and which way round it is, the select jumper, and whether the drive is chosen as A or B above.")
                      : passed ? tr("Nothing bad found, but not everything could be tested.") : tr("Too little could be tested.");
    }
    stop();
}

QString FloppyTest::report() const
{
    static const char *const word[] = {"", QT_TR_NOOP("..."), QT_TR_NOOP("PASS"), QT_TR_NOOP("WORN"), QT_TR_NOOP("FAIL"), QT_TR_NOOP("NOT JUDGED")};
    static const char *const how[] = {"", QT_TR_NOOP("GOOD"), QT_TR_NOOP("WORN"), QT_TR_NOOP("FAULTY"), QT_TR_NOOP("NOT COMPLETE")};
    QStringList o{tr("Floppy drive test, %1, %2").arg(tr("drive %1").arg(drive_->currentText()), l_->typeName())};
    if (health_) o << tr("Health: %1").arg(tr(how[health_])) + ". " + why_; else o << why_;
    for (int i = 0; i < ROWS; i++) if (res_[i]) o << tr(kRow[i]) + ": " + tr(word[res_[i]]) + ", " + txt_[i];
    o << advice_;
    if (health_) o << more_->property("limits").toString();
    return o.join('\n');
}

void FloppyTest::refresh()
{
    const bool hand = l_->way() == FloppyLines::Drive;
    if (running() && !hand) { stop(); return; }
    const bool sh = l_->type().shugart;
    if (drive_->count() != (sh ? 3 : 2)) {
        drive_->clear();
        if (sh) drive_->addItems({tr("Select 0"), tr("Select 1"), tr("Select 2")}); else drive_->addItems({"A", "B"});
    }
    drive_->setToolTip(sh ? QString() : tr("A is the plug behind the twist in the cable, B the one before it"));
    run_->setText(running() ? tr("Stop the test") : tr("Test this drive"));
    run_->setEnabled(running() || l_->linked());
    drive_->setEnabled(!running());
    disk_->setEnabled(!running());
    copy_->setVisible(!running() && health_);
    static const char *const word[] = {"", QT_TR_NOOP("..."), QT_TR_NOOP("PASS"), QT_TR_NOOP("WORN"), QT_TR_NOOP("FAIL"), QT_TR_NOOP("NOT JUDGED")};
    static const char *const col[] = {"#8A9099", "#8A9099", "#4CC36A", "#FFC94D", "#FF5050", "#8A9099"};
    for (int i = 0; i < ROWS; i++) {
        mark_[i]->setText(QString("<b style='color:%1'>%2</b>").arg(col[res_[i]], res_[i] ? tr(word[res_[i]]) : QString("-")));
        val_[i]->setText(txt_[i]);
    }
    static const char *const how[] = {"", QT_TR_NOOP("GOOD"), QT_TR_NOOP("WORN"), QT_TR_NOOP("FAULTY"), QT_TR_NOOP("NOT COMPLETE")};
    static const char *const hcol[] = {"", "#4CC36A", "#FFC94D", "#FF5050", "#8A9099"};
    if (running()) head_->setText(tr("Testing. Nothing is written to the disk."));
    else if (health_) head_->setText(tr("Health of this drive: %1").arg(QString("<b style='color:%1'>%2</b>").arg(hcol[health_], tr(how[health_]))) + ". " + why_.toHtmlEscaped() + (advice_.isEmpty() ? QString() : "<br>" + tr("What to do:") + " " + advice_.join(" ").toHtmlEscaped()));
    else head_->setText(why_.toHtmlEscaped());
    const QString limits = tr("Not covered: head alignment, dirty or worn heads, and whether disks read and write without errors. The card can't read a track of a real drive yet. The speed is a mean of four turns, so quick flutter doesn't show.");
    more_->setProperty("limits", limits);
    more_->setText(limits);
    more_->setVisible(!running() && health_);
    table_->setVisible(hand && (running() || !why_.isEmpty()));
}
