// The card's own BIOS in the simulated PC: start-up screens and the X menu, drawn as the card's code shows them (pictures from its simulation).
#pragma once
#include <QImage>
#include <QStringList>
#include <cstdint>

class CardBiosSim {
public:
    struct Set { int video = 0, boot = 0, hdd = 0, serial = 0, floppy = 0, screens = 0; };   // numbers as in the card's menu
    enum Key : uint8_t { X = 'X', Up = 1, Down, Left, Right, Enter, Esc };
    enum Stage { None, First, Video, Late, Menu, Check, Page, Net };
    enum Did { Nothing, Shown, Saved };                // Saved: take set() and restart the PC
    QStringList names;                                 // video BIOSes in the card
    QString foot;                                      // firmware, design, address
    int diskMb = 0;
    bool network = false;
    QString ether, wifi, bluetooth;                    // for the address line and the network page; wifi empty = not joined
    // The video BIOS starts. first / video: which screens come
    void start(uint64_t t, const Set &s, bool first, bool video);
    void late(uint64_t t, const Set &s);               // the PC runs its other boot ROMs
    void stop() { stage_ = None; asked_ = false; }
    Did tick(uint64_t t);
    void key(uint8_t k, uint64_t t);
    bool active() const { return stage_ != None; }
    Stage stage() const { return stage_; }
    bool shown() const { return stage_ != None && stage_ != Late; }
    const Set &set() const { return s_; }
    QImage picture() const;                            // null while there is none
    static QString value(int line, const Set &s, const QStringList &names);
private:
    void go(Stage s, uint64_t t, uint64_t ms) { stage_ = s; until_ = ms ? t + ms * 1000 : 0; }
    void leave(uint64_t t);
    void change(int by);
    Stage stage_ = None, back_ = None;
    uint64_t until_ = 0;
    int line_ = 0, page_ = 0;
    bool video_ = false, save_ = false, asked_ = false;
    Set s_;
};
