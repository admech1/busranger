// What a BIOS file says about itself, its checksums, and the differences between two of them. QtCore only, so app/tests/test_biosfile.cpp can check it.
#pragma once
#include <QByteArray>
#include <QString>
#include <QVector>
#include <utility>

struct BiosFile {
    QString name;
    QByteArray data;
    bool empty() const { return data.isEmpty(); }

    enum Kind { Unknown, System, Option };
    Kind kind() const;                 // System = a jump at the reset address (16 bytes from the end), Option = 55 AA at the start
    int optionLen() const;             // bytes the option ROM says it has, 0 = not one
    uint8_t sum8() const;              // all bytes; 0 is what a PC wants of an option ROM and many system BIOSes
    uint8_t optionSum() const;         // the bytes the option ROM says it has: must be 0
    uint32_t crc32() const;
    QString sha1() const, md5() const;
    QString maker() const, date() const;
    bool halvesSame() const;           // a small ROM read as a larger chip shows twice
    bool blank() const;                // all bytes the same: nothing was read
    QVector<std::pair<QString, QString>> facts() const;   // name, value - for the table
};

struct BiosDiff {
    struct Range { int from, to; };    // offsets in the longer file, both included
    int same = 0, differ = 0, onlyOne = 0;
    int offA = 0, offB = 0;            // where each file starts in the comparison
    int span = 0;
    QVector<Range> ranges;             // differences closer than 4 bytes are one range
};
// Different sizes: lined up at the end when both are system BIOSes (they end at the same address), else at the start.
BiosDiff compareBios(const BiosFile &a, const BiosFile &b);
