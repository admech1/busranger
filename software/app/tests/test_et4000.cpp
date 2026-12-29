// Draws a picture for tests/check_et4000.py: memory and registers from a file, pixels to another (or feeds one datagram stream)
#include <cstdio>
#include <fstream>
#include <iterator>
#include "../src/et4000.h"
int main(int argc, char **argv)
{
    if (argc != 4) return 2;
    std::ifstream f(argv[1], std::ios::binary);
    std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), {});
    Et4000 e;
    const size_t N = 1056 + 0;
    for (size_t i = 0; i + N <= b.size(); i += N) if (!e.feed(&b[i], N)) return 3;   // datagrams, 1056 bytes each
    std::vector<uint32_t> o;
    int w, h;
    const int k = argv[3][0] - '0';
    e.draw(o, w, h, k & 1, k & 2);
    std::ofstream g(argv[2], std::ios::binary);
    g.write(reinterpret_cast<const char *>(&w), 4);
    g.write(reinterpret_cast<const char *>(&h), 4);
    g.write(reinterpret_cast<const char *>(o.data()), std::streamsize(o.size() * 4));
    std::puts(e.mode().c_str());
}
