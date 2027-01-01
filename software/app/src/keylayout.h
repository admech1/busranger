// US and German keyboards: which character a key gives, and which key gives a character. HID usages; mods as in the HID report.
#pragma once
#include <QChar>
#include <cstdint>

namespace kl {
enum Layout { US, German };
Layout mine();                                          // what is printed on this computer's keyboard
Layout testPc();                                        // what the test PC takes its keyboard for (BIOS and DOS alone: US)
void set(Layout mine, Layout testPc);                   // kept in the settings
QChar character(Layout l, uint8_t usage, bool shift, bool altGr);           // 0 = none
bool key(Layout l, QChar c, uint8_t &mods, uint8_t &usage);
}
