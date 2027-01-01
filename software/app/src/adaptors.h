// Pictures of the adaptor boards with their pinouts: once when a feature first needs one, and always in the Adaptors menu.
#pragma once
#include <QDialog>
#include <QVector>
#include <functional>

struct AdBoard;
class QLabel;
class QPushButton;
class QScrollArea;

class AdaptorBox : public QDialog {
    Q_OBJECT
public:
    enum Which { Dip24, Dip28, Dip32, Plcc32, Keyboard, Controller, Tap, Emulator, COUNT };
    static QString name(int which);
    static void show(QWidget *parent, int which);                            // from the menu, or a button in a panel
    // Shows the picture if this adaptor's has not been seen yet, then goes on. Without a picture it goes on at once. go may be empty.
    static void first(QWidget *parent, int which, std::function<void()> go = {});
    static int forChip(int bytes) { return bytes <= 65536 ? Dip28 : Dip32; }
    static bool seen(int which);
    static void forget();                                                    // every picture once more
    static bool quiet;                                                       // automatic tests: no boxes by themselves
    int which() const { return which_; }
    void set(int which);
    static QString check();                                                  // for the test: what is wrong with the data, empty = nothing
private:
    AdaptorBox(QWidget *parent, int which, std::function<void()> go);
    int which_ = 0;
    std::function<void()> go_;
    QVector<QPushButton *> tabs_;
    QLabel *title_, *what_, *how_;
    QWidget *picture_;
    QScrollArea *area_;
    QWidget *pins_ = nullptr;
};
