// BIOS checksums, what a BIOS says about itself, and the comparison of two. Exit code 0 = good.
#include <cstdio>
#include "../src/biosfile.h"
static int bad;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); bad++; } } while (0)
int main()
{
    BiosFile o;                                       // option ROM of 8 KB in a 16 KB chip
    o.data = QByteArray(16384, char(0xFF));
    o.data[0] = 0x55; o.data[1] = char(0xAA); o.data[2] = 16;
    for (int i = 3; i < 8192; i++) o.data[i] = char(i * 31 >> 3);
    o.data[8191] = 0;
    o.data[8191] = char(-o.optionSum());
    CHECK(o.kind() == BiosFile::Option && o.optionLen() == 8192 && o.optionSum() == 0);
    o.data[100] = char(o.data[100] + 1);
    CHECK(o.optionSum() == 1);
    CHECK(o.facts()[4].second.startsWith("BAD"));
    o.data = o.data.left(4096);
    CHECK(o.facts()[4].second.startsWith("BAD"));      // cut off

    BiosFile s;                                       // system BIOS
    s.data = QByteArray(65536, 'x');
    s.data.replace(0x100, 9, "Award.   ");
    s.data.replace(0xFFF0, 13, QByteArray("\xEA\x5B\xE0\x00\xF0" "11/14/94", 13));
    CHECK(s.kind() == BiosFile::System && s.maker() == "Award" && s.date() == "11/14/94" && !s.halvesSame());
    BiosFile t;
    t.data = "123456789";
    CHECK(t.crc32() == 0xCBF43926u && t.sum8() == uint8_t(477) && t.md5() == "25f9e794323b453885f5181f1b624d0b" && t.sha1() == "f7c3bc1d808e04732adf679965ccc34ca7ae3441");

    BiosDiff d = compareBios(s, s);
    CHECK(d.ranges.isEmpty() && d.same == 65536 && !d.differ && !d.onlyOne);
    BiosFile u = s;
    u.data[0x200] = 'y'; u.data[0x203] = 'y'; u.data[0x9000] = 'y';
    d = compareBios(s, u);
    CHECK(d.differ == 3 && d.ranges.size() == 2 && d.ranges[0].from == 0x200 && d.ranges[0].to == 0x203 && d.ranges[1].from == 0x9000);
    BiosFile big = s;
    big.data = QByteArray(65536, 'z') + s.data;       // 128 KB with the same upper half: lined up at the end
    d = compareBios(s, big);
    CHECK(d.offA == 65536 && d.offB == 0 && d.same == 65536 && d.onlyOne == 65536 && d.ranges.size() == 1);
    d = compareBios(t, s);                            // not both system BIOSes: lined up at the start
    CHECK(d.offA == 0 && d.offB == 0 && d.span == 65536);
    u.data = s.data + s.data;
    CHECK(u.halvesSame());
    u.data = QByteArray(8192, char(0xFF));
    CHECK(u.blank() && u.facts().last().first == "Careful");
    CHECK(BiosFile().facts().isEmpty());
    std::printf("BIOS file test: %s\n", bad ? "FAIL" : "ok");
    return bad != 0;
}
