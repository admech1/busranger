// Fast capture without a window or a card: decoder, filter, stop condition, files, and the network receiver against a stand-in card.
// test_capture <raw file>  also writes the simulated records, so tools/rev15/test_capture.py can compare this decoder with isa15.py.
#include "../src/capture.h"
#include <cstdio>
#include <cstring>
#include <sstream>
#ifdef _WIN32
#include <winsock2.h>
using SL = int;
#else
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#define closesocket close
using SL = socklen_t;
#endif

static int bad = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); bad++; } } while (0)

static void put(std::vector<uint8_t> &o, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
    for (uint32_t v : {a, b, c, d}) for (int i = 0; i < 4; i++) o.push_back(uint8_t(v >> (8 * i)));
}

int main(int argc, char **argv)
{
    std::vector<uint8_t> raw;
    CapSim sim;
    for (int i = 0; i < 10; i++) sim.block(raw, 2000000, true, true);
    CapStore s;
    s.feed(raw.data(), raw.size());
    const uint64_t n = s.cyc.end();
    CHECK(n == 160000 && s.lost == 0 && s.bad == 0 && s.shown.size() == n);
    CHECK(s.kinds[CK_IOW] == 40 && s.st.end() == 3 * n);
    CapFilter f;
    f.kinds = 1 << CK_IOW; f.lo = f.hi = 0x80;
    s.setFilter(f);
    CHECK(s.shown.size() == 40 && (s.cyc.at(s.shown[2]).data & 0xFF) == 0x05);
    std::ostringstream csv, vcd;
    CHECK(s.writeCsv(csv) && csv.str().find("I/O write,000080,FF05,480,8,,0,0,") != std::string::npos);
    CHECK(s.writeVcd(vcd) && vcd.str().find("$var wire 1 ! SA0 $end") != std::string::npos);
    const uint64_t k = s.firstState(s.cyc.at(s.shown[5]).t);
    CHECK(!s.st.at(k).bit(46) && s.st.at(k - 1).bit(46) && s.st.at(k + 1).bit(46));      // IOW# goes low exactly there

    // stop condition: POST code 0Dh, then 100 more cycles
    CapStore t(1 << 12, 1 << 12);
    f.data = 0x0D;
    t.setStop(true, f, 100);
    t.feed(raw.data(), raw.size());
    CHECK(t.frozen && t.cyc.end() == t.hit + 101 && (t.cyc.at(t.hit).data & 0xFF) == 0x0D);
    CHECK(t.cyc.end() - t.cyc.begin() == 1 << 12 && t.shown.size() == 1 << 12 && t.shown.front() == t.cyc.begin());   // ring has gone round

    // stop at trigger in (line 92): the input is high at the start, falls, rises after the second cycle; 1 more cycle
    {
        CapStore g;
        g.setStop(false, f, 0);
        g.setStopTrig(true, 1);
        std::vector<uint8_t> q;
        put(q, 1u << 28 | 10, 0, 0, 1u << 28);
        put(q, 4u << 28 | 20, 1u << 28 | 0xA000080, 48u << 16 | 0x12, 0);
        put(q, 1u << 28 | 30, 0, 0, 0);
        put(q, 4u << 28 | 40, 1u << 28 | 0xA000080, 48u << 16 | 0x13, 1);
        g.feed(q.data(), q.size());
        CHECK(!g.frozen && g.hit == UINT64_MAX);
        q.clear();
        put(q, 1u << 28 | 50, 0, 0, 1u << 28);
        for (uint32_t i = 2; i < 5; i++) put(q, 4u << 28 | (40 + 20 * i), 1u << 28 | 0xA000080, 48u << 16 | i, i);
        g.feed(q.data(), q.size());
        CHECK(g.frozen && g.hit == 2 && g.cyc.end() == 3);
    }

    // lost records of every kind, time wrap, damaged records
    CapStore l;
    std::vector<uint8_t> r;
    put(r, 2u << 28 | 0xFFFFF00, 3, 7, 0x52455635);
    put(r, 4u << 28 | 0xFFFFF80, 1u << 28 | 0xA000080, 48u << 16 | 0x12, 5);
    put(r, 4u << 28 | 0x0000010, 4u << 28 | 0xA012345, 60u << 16 | 0x34, 9);             // 3 cycles missing, DMA on channel 2
    put(r, 4u << 28 | 0xFFFFFF0, 0u << 28 | 0x9000060, 60u << 16 | 0x34, 10);            // started before the one above
    put(r, 2u << 28 | 0x0000100, 4, 9, 0x52455635);                                      // 2 states dropped by the card
    put(r, 9u << 28, 1, 2, 3);
    l.feed(r.data(), r.size());
    CHECK(l.cyc.end() == 5 && l.lost == 5 && l.bad == 1);
    CHECK(l.cyc.at(0).t == (3ull << 28 | 0xFFFFF80) && l.cyc.at(2).t == (4ull << 28 | 0x10) && l.cyc.at(3).t == (3ull << 28 | 0xFFFFFF0));
    CHECK(l.cyc.at(1).kind == CK_LOST && l.cyc.at(1).addr == 3 && l.cyc.at(2).dack == 2 && l.cyc.at(0).dack == 0xFF);
    CHECK(l.cyc.at(3).flags == (CF_WAIT | CF_ZWS | CF_SBHE_N) && l.cyc.at(0).flags == CF_SBHE_N && l.cyc.at(4).data == CL_CARD);

    // network receiver: a stand-in card on this PC sends the simulated records, leaves out one datagram and repeats another
    {
        CapStore ns;
        CapEngine e(ns);
#ifdef _WIN32
        WSADATA wd;
        WSAStartup(MAKEWORD(2, 2), &wd);
#endif
        const auto c = socket(AF_INET, SOCK_DGRAM, 0);
        sockaddr_in a{};
        a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        CHECK(!bind(c, reinterpret_cast<sockaddr *>(&a), sizeof a));
        SL al = sizeof a;
        getsockname(c, reinterpret_cast<sockaddr *>(&a), &al);
        CapEngine::Setup u;
        u.card[0] = 127; u.card[3] = 1; u.port = ntohs(a.sin_port);
        u.record = std::filesystem::temp_directory_path() / "test_capture.isa";
        e.start(u);
        uint8_t q[64];
        sockaddr_in from{};
        SL fl = sizeof from;
        CHECK(recvfrom(c, reinterpret_cast<char *>(q), sizeof q, 0, reinterpret_cast<sockaddr *>(&from), &fl) == 16 && !std::memcmp(q, "ISA15SUB", 8));
        const size_t total = 88 * 16 * 300;
        for (uint32_t k = 0; k < 300; k++) {
            uint8_t d[16 + 88 * 16] = {'I', 'S', 'A', '5', uint8_t(k), uint8_t(k >> 8), 0, 0, 15, 88, 0, 0, 0, 0, 0, 0};
            std::memcpy(d + 16, raw.data() + k * 88 * 16, 88 * 16);
            for (int j = 0; j < (k == 200 ? 2 : k == 100 ? 0 : 1); j++) sendto(c, reinterpret_cast<char *>(d), sizeof d, 0, reinterpret_cast<sockaddr *>(&from), sizeof from);
            if (k % 20 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        for (int i = 0; i < 200 && e.datagrams < 299; i++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        e.stop();
        CHECK(e.datagrams == 299 && e.netMissing == 1 && e.bytes == total - 88 * 16 && e.recorded == e.bytes);
        CHECK(ns.lost > 1 && ns.bad == 0 && !e.running());
        closesocket(c);
        // the recording read back gives the same cycles; it has no mark for the lost datagram itself
        CapStore fs;
        CapEngine fe(fs);
        CapEngine::Setup v;
        v.source = CapEngine::File; v.file = u.record;
        fe.start(v);
        for (int i = 0; i < 500 && fe.running(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        fe.stop();
        CHECK(fs.cyc.end() + 1 == ns.cyc.end() && fs.st.end() == ns.st.end());
        std::error_code ec;
        std::filesystem::remove(u.record, ec);
    }
    if (argc > 1) {
        std::ofstream(argv[1], std::ios::binary).write(reinterpret_cast<char *>(raw.data()), std::streamsize(raw.size()));
        CapFilter all;
        s.setFilter(all);
        std::ofstream o(std::string(argv[1]) + ".csv", std::ios::binary);
        s.writeCsv(o);
    }
    std::printf("fast capture test: %s\n", bad ? "FAIL" : "ok");
    return bad != 0;
}
