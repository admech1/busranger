"""Compares the desktop app's record decoder with isa15.py: test_capture.py <raw file written by app/tests/test_capture> (its .csv lies beside it)."""
import os, re, sys
from isa15 import *
raw = open(sys.argv[1], "rb").read(); got = open(sys.argv[1] + ".csv").read().split("\n")[1:-1]
N = ["I/O read", "I/O write", "Mem read", "Mem write", "DMA to mem", "Mem to DMA", "Refresh"]
want = [f"{r.t / 100:.2f},{N[r.kind]},{r.addr:06X},{r.data:04X},{r.ticks * 10},{8 if r.sbhe_n else 16},{'' if r.dack is None else r.dack},"
        f"{int(bool(r.wait))},{int(bool(r.zws))},{r.seq}" for r in Decoder().feed(raw) if isinstance(r, Cycle)]
assert len(want) == len(got) > 1000, (len(want), len(got))
for a, b in zip(want, got): assert a == b, (a, b)
src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../app/src/capture.cpp"), encoding="utf-8").read()
names = re.findall(r'"([^"]*)"', re.search(r"kCapLine\[96\] = \{(.*?)\};", src, re.S)[1])
same = {"0WS": "OWS", "RESETDRV": "RESET", "BCLK": "CLK", "OSC14": "OSC", "NODRIVE": "", "CAT6SYNC": "", "SPKA": "SPK_A", "SPKB": "SPK_B",
        "TRIGIN": "TRIG_IN", "TRIGOUT": "TRIG_OUT"}
assert names == [same.get(n.rstrip("#"), n.rstrip("#")) for n in LINES] + [""] * (96 - len(LINES)), names
print("PASS")
