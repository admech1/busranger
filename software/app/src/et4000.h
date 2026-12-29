// The picture of the ISA card's own graphics card (ET4000 design): takes the card's datagrams and draws what its display side would.
// Same rules as tools/et4000/gfx_rx.py and gfx_draw.py; tests/check_et4000.py compares the two. No Qt.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

class Et4000 {
public:
    Et4000() : vram(1 << 20), regs(1024), have(1024) {}
    int feed(const uint8_t *p, size_t n);             // one datagram: 1 = picture memory, 2 = registers, 0 = not ours
    // Colours as 0xFFrrggbb, line by line. Lines as the monitor gets them; pictures under 400 dots are doubled in width.
    void draw(std::vector<uint32_t> &out, int &w, int &h, bool blink, bool cursor) const;
    std::string mode() const;                         // "640x480, 256 colours"
    std::vector<uint8_t> vram, regs;
    std::vector<bool> have;
    bool enabled = false;
    uint32_t lost = 0, regBlocks = 0;
private:
    bool seqSeen_ = false;
    uint32_t seq_ = 0;
};
