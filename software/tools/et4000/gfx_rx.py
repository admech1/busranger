"""Takes the card's datagrams apart: keeps a copy of the graphics card's memory and registers. Used by gfx_view.py and the simulation tests."""
import struct
import numpy as np

VRAM = 1 << 20


class Picture:
    def __init__(self):
        self.vram = np.zeros(VRAM, np.uint8)      # 256 K dwords, byte n of a dword = plane n
        self.regs = bytes(1024)
        self.have = np.zeros(VRAM // 1024, bool)  # blocks seen since start
        self.enabled = False
        self.frame = self.seq = None
        self.lost = self.datagrams = self.reg_blocks = 0

    def feed(self, p):
        """One UDP payload. Returns "vram", "regs" or None (not ours)."""
        if len(p) != 16 + 65 * 16 or p[:4] != b"ISA5" or p[8:12] != b"\x0f\x41\x80\x00" or p[16:20] != b"ET4K":
            return None
        seq, = struct.unpack_from("<I", p, 4)
        if self.seq is not None and seq != (self.seq + 1) & 0xFFFFFFFF:
            self.lost += (seq - self.seq - 1) & 0xFFFFFFFF if (seq - self.seq) & 0x80000000 == 0 else 0
        self.seq = seq
        self.datagrams += 1
        kind, flags, block, frame = p[22], p[23], *struct.unpack_from("<HH", p, 24)
        self.enabled, self.frame = bool(flags & 1), frame
        if kind == 0 and block < 1024:
            self.vram[block * 1024:block * 1024 + 1024] = np.frombuffer(p, np.uint8, 1024, 32)
            self.have[block] = True
            return "vram"
        if kind == 1:
            self.regs = bytes(p[32:])
            self.reg_blocks += 1
            return "regs"
        return None
