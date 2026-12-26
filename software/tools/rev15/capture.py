#!/usr/bin/env python3
"""Receive the rev 15 capture stream. Examples:
  capture.py                       bus cycles over Ethernet, as text
  capture.py --usb --raw run.isa   over USB 2.0 into a file
  capture.py --file run.isa        show a recorded file
  capture.py --wav line.wav        write the audio input (start it on the card first)
The card sends only what is switched on in it (card settings, over RP1's USB)."""
import argparse, struct, sys, time, wave
from isa15 import *

def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--usb", action="store_true"); a.add_argument("--local", default="0.0.0.0"); a.add_argument("--card", default="255.255.255.255")
    a.add_argument("--file"); a.add_argument("--raw"); a.add_argument("--wav"); a.add_argument("--quiet", action="store_true")
    a.add_argument("--seconds", type=float, default=0)
    o = a.parse_args()
    if o.file: f = open(o.file, "rb"); blocks = iter(lambda: f.read(1 << 16), b""); src = None
    else: src = UsbSource() if o.usb else UdpSource(o.local, o.card); blocks = src.blocks()
    raw = open(o.raw, "wb") if o.raw else None
    wav = None
    if o.wav: wav = wave.open(o.wav, "wb"); wav.setnchannels(2); wav.setsampwidth(3); wav.setframerate(48828)
    dec, n, total, t0 = Decoder(), {}, 0, time.monotonic()
    try:
        for b in blocks:
            if raw: raw.write(b)
            total += len(b)
            if not (raw and o.quiet and not wav):
                for r in dec.feed(b):
                    k = type(r).__name__; n[k] = n.get(k, 0) + 1
                    if wav and isinstance(r, Audio): wav.writeframesraw(struct.pack("<i", r.left)[:3] + struct.pack("<i", r.right)[:3])
                    if not o.quiet: print(text(r))
            if o.seconds and time.monotonic() - t0 >= o.seconds: break
    except KeyboardInterrupt: pass
    finally:
        if wav: wav.close()
        if raw: raw.close()
    s = time.monotonic() - t0
    print(f"{total} bytes, {total / max(s, 1e-6) / 1e6:.2f} MB/s, {n}", file=sys.stderr)
    if isinstance(src, UdpSource): print(f"datagrams {src.dg.count}, lost {src.dg.lost}, bad {src.dg.bad}, dropped by the card {src.dg.drops}", file=sys.stderr)

if __name__ == "__main__": main()
