#include "biosfile.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QRegularExpression>
#include <algorithm>
#include "atxovp_proto.h"


int BiosFile::optionLen() const
{
    if (data.size() < 512 || uchar(data[0]) != 0x55 || uchar(data[1]) != 0xAA) return 0;
    return uchar(data[2]) * 512;
}

BiosFile::Kind BiosFile::kind() const
{
    if (optionLen()) return Option;
    if (data.size() >= 8192) {
        const uchar c = uchar(data[data.size() - 16]);
        if (c == 0xEA || c == 0xE9 || c == 0xEB) return System;
    }
    return Unknown;
}

static uint8_t sum(const QByteArray &d, int n) { uint8_t s = 0; for (int i = 0; i < n; i++) s = uint8_t(s + uchar(d[i])); return s; }
uint8_t BiosFile::sum8() const { return sum(data, int(data.size())); }
uint8_t BiosFile::optionSum() const { return sum(data, std::min(optionLen(), int(data.size()))); }
uint32_t BiosFile::crc32() const { return aop_crc32(reinterpret_cast<const uint8_t *>(data.constData()), size_t(data.size()), 0); }
QString BiosFile::sha1() const { return QCryptographicHash::hash(data, QCryptographicHash::Sha1).toHex(); }
QString BiosFile::md5() const { return QCryptographicHash::hash(data, QCryptographicHash::Md5).toHex(); }
bool BiosFile::halvesSame() const { const int h = int(data.size() / 2); return h >= 4096 && data.left(h) == data.mid(h); }
bool BiosFile::blank() const { return !data.isEmpty() && data.count(data[0]) == data.size(); }

QString BiosFile::maker() const
{
    static const struct { const char *key, *name; } k[] = {
        {"American Megatrends", "American Megatrends (AMI)"}, {"AMIBIOS", "American Megatrends (AMI)"}, {"Award", "Award"}, {"Phoenix", "Phoenix"},
        {"Quadtel", "Quadtel"}, {"Chips & Technologies", "Chips & Technologies"}, {"COMPAQ", "Compaq"}, {"Tseng", "Tseng"}, {"Cirrus", "Cirrus Logic"},
        {"Trident", "Trident"}, {"ATI ", "ATI"}, {"S3 ", "S3"}, {"Oak ", "Oak"}, {"XT-IDE", "XT-IDE"}, {"XTIDE", "XT-IDE"}, {"reinVGA", "reinVGA"}, {"IBM", "IBM"}};
    for (const auto &e : k) if (data.contains(e.key)) return e.name;
    return {};
}

QString BiosFile::date() const
{
    static const QRegularExpression re("^\\d\\d/\\d\\d/\\d\\d");
    if (kind() == System) {            // the PC standard: FFFF5
        const auto m = re.match(QString::fromLatin1(data.right(11)));
        if (m.hasMatch()) return m.captured();
    }
    static const QRegularExpression any("(?<!\\d)\\d\\d/\\d\\d/\\d\\d(\\d\\d)?(?!\\d)");
    return any.match(QString::fromLatin1(data)).captured();
}

QVector<std::pair<QString, QString>> BiosFile::facts() const
{
    QVector<std::pair<QString, QString>> f;
    if (empty()) return f;
    const auto hex = [](uint v, int n) { return QString("%1h").arg(v, n, 16, QChar('0')).toUpper().replace('H', 'h'); };
    f.append({QCoreApplication::translate("BiosFile", "Size"), QCoreApplication::translate("BiosFile", "%1 bytes (%2 KB)").arg(data.size()).arg(data.size() / 1024.0)});
    f.append({QCoreApplication::translate("BiosFile", "Type"), kind() == System ? QCoreApplication::translate("BiosFile", "system BIOS") : kind() == Option ? QCoreApplication::translate("BiosFile", "option ROM, says it has %1 KB").arg(optionLen() / 1024.0) : QCoreApplication::translate("BiosFile", "not recognised")});
    f.append({QCoreApplication::translate("BiosFile", "Maker"), maker().isEmpty() ? QCoreApplication::translate("BiosFile", "not found") : maker()});
    f.append({QCoreApplication::translate("BiosFile", "Date"), date().isEmpty() ? QCoreApplication::translate("BiosFile", "not found") : date()});
    if (kind() == Option)
        f.append({QCoreApplication::translate("BiosFile", "ROM checksum"), optionLen() > data.size() ? QCoreApplication::translate("BiosFile", "BAD: the file is shorter than the ROM says") : optionSum() ? QCoreApplication::translate("BiosFile", "BAD: sum is %1, must be 00h").arg(hex(optionSum(), 2)) : QCoreApplication::translate("BiosFile", "good (00h)")});
    f.append({QCoreApplication::translate("BiosFile", "8-bit sum"), hex(sum8(), 2)});
    uint16_t w = 0;
    for (char c : data) w = uint16_t(w + uchar(c));
    f.append({QCoreApplication::translate("BiosFile", "16-bit sum"), hex(w, 4)});
    f.append({"CRC32", QString("%1").arg(crc32(), 8, 16, QChar('0')).toUpper()});
    f.append({"MD5", md5()});
    f.append({"SHA-1", sha1()});
    if (blank()) f.append({QCoreApplication::translate("BiosFile", "Careful"), QCoreApplication::translate("BiosFile", "every byte is %1: nothing was read").arg(hex(uchar(data[0]), 2))});
    else if (halvesSame()) f.append({QCoreApplication::translate("BiosFile", "Careful"), QCoreApplication::translate("BiosFile", "both halves are the same: probably a smaller chip")});
    return f;
}

BiosDiff compareBios(const BiosFile &a, const BiosFile &b)
{
    BiosDiff d;
    const int na = int(a.data.size()), nb = int(b.data.size());
    d.span = std::max(na, nb);
    if (a.kind() == BiosFile::System && b.kind() == BiosFile::System) { d.offA = d.span - na; d.offB = d.span - nb; }
    for (int i = 0; i < d.span; i++) {
        const int ia = i - d.offA, ib = i - d.offB;
        const bool ha = ia >= 0 && ia < na, hb = ib >= 0 && ib < nb;
        if (ha && hb && a.data[ia] == b.data[ib]) { d.same++; continue; }
        if (ha && hb) d.differ++; else d.onlyOne++;
        if (!d.ranges.isEmpty() && i - d.ranges.last().to <= 4) d.ranges.last().to = i;
        else d.ranges.append({i, i});
    }
    return d;
}
