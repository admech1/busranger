"""The app's drawing of the card's picture against tools/et4000/gfx_draw.py: check_et4000.py <test_et4000 program>. Needs numpy."""
import os, struct, subprocess, sys, tempfile
import numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools", "et4000"))
from gfx_draw import draw, Mode
from gfx_rx import Picture

rng = np.random.default_rng(1)
# (name, CRTC changes, sequencer 1, sequencer 3, GDC 5, ATC 16): the usual modes; everything else is random in every round
BASE = {1: 79, 7: 0x1F, 9: 0x4F, 0x12: 0x8F, 0x13: 40, 0x17: 0xA3, 0x18: 0xFF, 0x0A: 13, 0x0B: 14, 0x14: 0x1F}
MODES = [("text 9 dots", {}, 0, 0, 0x10, 0x0C), ("text 8 dots, 2 fonts, split", {0x18: 100, 7: 0x0F, 9: 0x0F}, 1, 5, 0x10, 0x2C), ("text 40", {1: 39, 0x13: 20}, 8, 0, 0x10, 0x08),
         ("CGA", {1: 39, 9: 0xC1, 0x13: 20, 0x17: 0xA2}, 9, 0, 0x30, 1), ("16 colours 320x200", {1: 39, 9: 0xC0, 0x13: 20, 0x17: 0xE3}, 9, 0, 0, 1),
         ("mode 12h", {7: 0x3E, 9: 0x40, 0x12: 0xDF, 0x17: 0xE3}, 1, 0, 0, 1), ("13h", {9: 0x41, 0x17: 0xA3}, 1, 0, 0x40, 0x41),
         ("640x480x256", {7: 0x3E, 9: 0x40, 0x12: 0xDF, 0x13: 80, 0x17: 0xAB}, 1, 0, 0x40, 1), ("1024x768x256", {1: 127, 7: 0xFD, 9: 0x60, 0x12: 0xFF, 0x13: 128, 0x17: 0xAB}, 1, 0, 0x40, 1)]
bad = n = 0
with tempfile.TemporaryDirectory() as t:
    for rnd in range(4):
        for name, c, s1, s3, g5, a16 in MODES:
            r = np.zeros(1024, np.uint8)
            r[:768] = rng.integers(0, 64, 768)
            for k, v in {**BASE, **c}.items():
                r[768 + k] = v
            r[848 + 1], r[848 + 3], r[832 + 5], r[864 + 16] = s1, s3, g5, a16
            r[864:880] = np.arange(16) if rnd == 0 else rng.integers(0, 64, 16)
            r[864 + 18], r[898], r[899] = 15, 255, 0x20
            if rnd:
                r[864 + 19], r[768 + 0x0D], r[768 + 0x0C], r[768 + 8] = rng.integers(0, 8), rng.integers(0, 256), rng.integers(0, 64), rng.integers(0, 4)
                r[864 + 20], r[768 + 0x33] = rng.integers(0, 16), rng.integers(0, 4)
                r[864 + 18] = rng.integers(0, 16) if rnd == 3 else 15
            r[768 + 0x0E], r[768 + 0x0F] = r[768 + 0x0C], (int(r[768 + 0x0D]) + 5) & 255
            regs, vram = r.tobytes(), rng.integers(0, 256, 1 << 20, dtype=np.uint8)
            if rnd == 0 and g5 == 0x10:
                vram[1::4] &= 0x89                    # underlines, blinking
            head = lambda i, kind, blk: b"ISA5" + struct.pack("<I", i) + b"\x0f\x41\x80\x00" + bytes(4) + b"ET4K\0\0" + bytes([kind, 1]) + struct.pack("<HH", blk, 0) + bytes(4)
            data = [head(i, 0, i) + vram[i * 1024:i * 1024 + 1024].tobytes() for i in range(1024)] + [head(1024, 1, 0) + regs]
            p = Picture()
            for d in data:
                assert p.feed(d)
            with open(t + "/in", "wb") as f:
                f.write(b"".join(data))
            for flags in (0, 3):
                said = subprocess.run([sys.argv[1], t + "/in", t + "/out", str(flags)], check=True, capture_output=True, text=True).stdout.strip()
                raw = open(t + "/out", "rb").read()
                w, h = struct.unpack_from("<II", raw)
                got = np.frombuffer(raw, np.uint8, offset=8).reshape(h, w, 4)[:, :, 2::-1]
                want = draw(p, blink=bool(flags & 1), cursor=bool(flags & 2))
                ok = got.shape == want.shape and (got == want).all()
                n += 1
                bad += not ok
                if not ok:
                    print("DIFFERENT:", name, "round", rnd, "flags", flags, said, got.shape, want.shape, Mode(regs))
print(f"{n - bad} of {n} pictures identical")
sys.exit(bool(bad))
