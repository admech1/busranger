"""ISA card rev 15 capture stream: record decoder and the two receivers (Ethernet, USB 2.0). Standard library only,
except that the USB receiver needs pyusb with libusb. Format: protocol/PROTOCOL.md section 7."""
import socket, struct, time
from collections import namedtuple

PORT, REC, MAGIC, SUBSCRIBE = 5015, 16, b"ISA5", b"ISA15SUB" + bytes(8)
VID, PID, EP_IN = 0x1209, 0x0004, 0x81
TICK_NS = 10
KINDS = ["IO RD", "IO WR", "MEM RD", "MEM WR", "DMA>MEM", "MEM>DMA", "REFRESH"]
LINES = ([f"SA{i}" for i in range(20)] + [f"LA{i}" for i in range(17, 24)] + [f"SD{i}" for i in range(16)] +
         "BALE AEN IOR# IOW# SMEMR# SMEMW# MEMR# MEMW# SBHE# MEMCS16# IOCS16# IOCHRDY 0WS# IOCHCK# REFRESH# MASTER# TC RESETDRV BCLK OSC14 "
         "DRQ0 DRQ1 DRQ2 DRQ3 DRQ5 DRQ6 DRQ7 DACK0# DACK1# DACK2# DACK3# DACK5# DACK6# DACK7# IRQ3 IRQ4 IRQ5 IRQ6 IRQ7 IRQ9 IRQ10 IRQ11 "
         "IRQ12 IRQ14 IRQ15 NODRIVE CAT6SYNC SPKA SPKB TRIGIN PROBE TRIGOUT".split())

State = namedtuple("State", "t lines")                       # t = 10 ns ticks since the capture clock started
Time = namedtuple("Time", "t drops")
Uart = namedtuple("Uart", "t data")
Cycle = namedtuple("Cycle", "t kind addr data ticks sbhe_n aen zws wait dack seq")
Audio = namedtuple("Audio", "t left right seq")
Gap = namedtuple("Gap", "t what lost")                       # records missing before this point
Bad = namedtuple("Bad", "t raw")


class Decoder:
    """Feed whole 16-byte records; yields the tuples above. Extends the 28-bit time and reports every gap it can see."""
    def __init__(self):
        self.t = 0; self.synced = False; self.cyc = self.aud = None; self.drops = None

    def _time(self, lo):
        # records can be up to a few ms out of order (a cycle carries its start time), so take the nearest 28-bit wrap
        d = (lo - self.t) & 0xFFFFFFF
        if d >= 1 << 27: return self.t - ((1 << 28) - d)
        self.t += d
        return self.t

    def feed(self, block):
        for o in range(0, len(block) - len(block) % REC, REC):
            w0, w1, w2, w3 = struct.unpack_from("<4I", block, o)
            tag, lo = w0 >> 28, w0 & 0xFFFFFFF
            if tag == 2 and w3 == 0x52455635:
                full = (w1 << 28) | lo
                self.t, self.synced = full, True
                if self.drops is not None and w2 != self.drops: yield Gap(full, "state", (w2 - self.drops) & 0xFFFFFFFF)
                self.drops = w2
                yield Time(full, w2)
                continue
            t = self._time(lo)
            if tag == 1: yield State(t, w1 | w2 << 32 | w3 << 64)
            elif tag == 3 and 1 <= w1 <= 8: yield Uart(t, struct.pack("<II", w2, w3)[:w1])
            elif tag == 4 and (w1 >> 28) <= 6:
                if self.cyc is not None and w3 != self.cyc: yield Gap(t, "cycles", (w3 - self.cyc) & 0xFFFFFFFF)
                self.cyc = (w3 + 1) & 0xFFFFFFFF
                k, f, dma = w1 >> 28, (w1 >> 24) & 15, (w1 >> 28) in (4, 5)
                yield Cycle(t, k, w1 & 0xFFFFFF, w2 & 0xFFFF, w2 >> 16, f >> 3, None if dma else (f >> 2) & 1,
                            None if dma else not (f >> 1) & 1, None if dma else bool(f & 1), f & 7 if dma else None, w3)
            elif tag == 5:
                if self.aud is not None and w3 != self.aud: yield Gap(t, "audio", (w3 - self.aud) & 0xFFFFFFFF)
                self.aud = (w3 + 1) & 0xFFFFFFFF
                l, r = struct.unpack("<ii", struct.pack("<II", w1, w2))
                yield Audio(t, l, r, w3)
            else: yield Bad(t, block[o:o + REC])


class Datagrams:
    """Checks the 16-byte datagram header and counts what the network lost. Returns the records of one datagram."""
    def __init__(self): self.next = None; self.lost = self.bad = self.count = 0; self.drops = self.flags = 0

    def payload(self, d):
        if len(d) > 10 and d[10] & 0x80: return b""                 # the graphics card's picture (tools/et4000)
        if len(d) < 32 or d[:4] != MAGIC or d[8] != 15 or len(d) != 16 + 16 * d[9]: self.bad += 1; return b""
        seq, self.flags, self.drops = struct.unpack_from("<I", d, 4)[0], d[10], struct.unpack_from("<I", d, 12)[0]
        if self.next is not None and seq != self.next:
            miss = (seq - self.next) & 0xFFFFFFFF
            if miss >= 1 << 31: self.bad += 1; return b""        # older than what was already used: late or repeated
            self.lost += miss
        self.next = (seq + 1) & 0xFFFFFFFF; self.count += 1
        return d[16:]


class UdpSource:
    """Subscribes and receives. local = this PC's address on the network the card is plugged into (needed with several cards)."""
    def __init__(self, local="0.0.0.0", card="255.255.255.255", port=PORT):
        self.s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); self.dest = (card, port); self.sub = 0; self.dg = Datagrams()
        self.s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
        self.s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 32 << 20)
        self.s.bind((local, 0)); self.s.settimeout(0.2)

    def blocks(self):
        while True:
            now = time.monotonic()
            if now - self.sub >= 1: self.s.sendto(SUBSCRIBE, self.dest); self.sub = now      # the card forgets us after 5 s
            try: d, _ = self.s.recvfrom(2048)
            except socket.timeout: yield b""; continue
            except ConnectionResetError: continue
            yield self.dg.payload(d)

    def close(self): self.s.close()


class UsbSource:
    def __init__(self):
        import usb.core, usb.util                                 # pyusb
        self.err = usb.core.USBTimeoutError
        self.d = usb.core.find(idVendor=VID, idProduct=PID)
        if self.d is None: raise OSError("no rev 15 capture device on USB (VID 1209 PID 0004)")
        self.d.set_configuration()

    def blocks(self, size=1 << 16):
        while True:
            try: yield bytes(self.d.read(EP_IN, size, 200))
            except self.err: yield b""


def text(r):
    us = f"{r.t * TICK_NS / 1000:14.2f} us "
    if isinstance(r, Cycle):
        x = f" DACK{r.dack}" if r.dack is not None else (" wait" if r.wait else "") + (" 0WS" if r.zws else "") + ("" if r.sbhe_n else " 16")
        return us + f"{KINDS[r.kind]:8}{r.addr:06X} {r.data:04X} {r.ticks * TICK_NS:5d} ns{x}"
    if isinstance(r, State): return us + f"LINES   {r.lines:024X}"
    if isinstance(r, Uart): return us + "SENSE   " + r.data.hex(" ")
    if isinstance(r, Audio): return us + f"AUDIO   {r.left:9d} {r.right:9d}"
    if isinstance(r, Gap): return us + f"LOST    {r.lost} {r.what}"
    if isinstance(r, Time): return us + f"TIME    dropped so far {r.drops}"
    return us + "BAD     " + r.raw.hex()
