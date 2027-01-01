"""Controls the ISA card rev 15 over its normal USB port (the RP2350's serial port): capture stream, Ethernet, bench tests, BIOS ROM emulator.

  python card.py status                               stream, USB 2.0 and Ethernet state
  python card.py check                                first power-on test of a new card, out of the PC, on USB alone: one line per part, PASS or FAIL
  python card.py stream cycles audio --to net         switch the capture stream on (sources: cycles lines sense audio; --to usb net)
  python card.py stream off
  python card.py stream cycles --kinds io dma         only these cycles (io mem dma refresh)
  python card.py ip 192.168.1.50 [port]               the card's address for the stream (until the card restarts)
  python card.py net [auto | fixed IP MASK [GATEWAY [DNS]]] [--name NAME]   the card's own address: from the router (DHCP) or fixed; kept in the card
  python card.py wifi [scan | join NAME [IP MASK [GATEWAY [DNS]]] | on | off | forget]   the card's ESP32; asks for the password, which is never shown again
  python card.py bt [search | pair N | on | off | forget]   Bluetooth LE keyboard for the PC under test; pair N: number N of a new search
  python card.py phy                                  Ethernet chip test
  python card.py trim [ms per step]                   finds the receive clock setting; sends test frames to the card meanwhile
  python card.py design FILE.bin                      put an FPGA design into the card and load it; the one before is kept
  python card.py design switch                        back to the other design (debug <-> graphics)
  python card.py gfx status                           graphics card design (rev 15.1 or later, ET4000_GRAPHICS.md)
  python card.py gfx bios et4000.bin                  store the video BIOS in the card
  python card.py gfx on [--bus8] | off                act as the PC's graphics card, now and at every start; resets the PC.
                                                      Take every other graphics card out first. --bus8: no 16-bit memory cycles
  python card.py gfx bios FILE.bin --place 2 --name "Plain"   keep more than one video BIOS (places 1 to 8, 1 is the one to fall back to)
  python card.py gfx list | use 2 | delete 2          the video BIOSes in the card; use: from the PC's next start on
  python card.py menu on | off                        the card's own start-up screen and menu (X key), kept in the card; needs the design with the hard disk
  python card.py menu keys                            work the menu from this keyboard: x, arrows as u d l r, enter, esc as q
  python card.py slot status | off                    the card as serial port, floppy controller and ROM in the PC (debug design, version 4)
  python card.py slot run [--com 3F8] [--a DISK.img] [--b DISK.img] [--rom ROM.bin --romseg D000 | --hdd DISK.img]
                                                      switches them on and serves them until Ctrl+C; needs this program running for disks and serial.
                                                      Take out or disable the PC's own controller at the same address first.
                                                      --write: the PC may change the image files (otherwise write protected)
                                                      --hdd: image of a hard disk; the PC gets it as C: with the card's own ROM (--behind: after its own disks)
                                                      --hd5: 360 KB image in a drive the PC takes for a 1.2 MB one
                                                      --comirq N, --fdcirq N (0 = none), --fdc370, --fastdma, --no3f7 (old hard disk card in the PC)
                                                      --tcp 2323: serial port on this computer's TCP port instead of this window
  python card.py log [seconds]                        prints the card's messages
  python card.py fdd status | off                     floppy drive emulator: the BIOS module on the floppy emulator adaptor
  python card.py fdd load DISK.img                    image into the module's flash (the drive must be off)
  python card.py fdd on [--unit A] [--write] [--auto] act as the PC's drive A or B; --auto: also after every power-up
  python card.py fdd read OUT.img                     the image as the PC left it
  python card.py floppy watch [seconds]               lines between a PC and its floppy drive (BIOS module on the tap adaptor)
  python card.py floppy try [seconds] [--unit A]      a real drive on the controller adaptor: motor on, track 0, 5 tracks in and back; never writes
  python card.py rom status
  python card.py rom load bios.bin [--kind byte] [--id BF:B5] [--sector 12] [--auto] [--report]
  python card.py rom arm | disarm | save              take the BIOS socket over / give it back / keep the image in the module
  python card.py rom dump out.bin 128                 read the real chip (KB); the PC must be off
  python card.py rom read out.bin                     the emulator's image as it is now
  python card.py rom watch [seconds]                  prints the writes the PC makes

Options: --port COM13 (otherwise found by its USB numbers; --direct uses the BIOS emulator module's own USB port).
Needs pyserial. Receiving the stream: capture.py. Not tried on hardware yet."""
import argparse, mmap, os, socket, struct, sys, threading, time, zlib

HOST, ISA, BIOS = 0, 1, 5
LOG, ACK, TEST_CMD, TEST_RESULT = 3, 4, 0x400, 0x401
STREAM_CFG, STREAM_STATUS = 0x11C, 0x11D
GFX_CMD, GFX_STATUS, FW_BEGIN, FW_CHUNK, FW_END, FW_STATUS = 0x11E, 0x11F, 0x20, 0x21, 0x22, 0x23
SLOT_CFG, SLOT_STATUS, SLOT_ROM, SLOT_COM, DISK_MOUNT, DISK_READ, DISK_DATA, DISK_WRITE, DISK_DONE = range(0x120, 0x129)
HDD_MOUNT, HDD_STATUS, HDD_READ, HDD_DATA, HDD_WRITE, HDD_DONE, MOUSE, SLOT_SAVE, VBIOS_CMD, VBIOS_LIST, MENU_KEY = range(0x12B, 0x136)
S_MOUSE = "<hhB3x"
RADIO, NET_CFG, NET_STATUS = 3, 0x140, 0x141
WIFI_SCAN, WIFI_AP, WIFI_SCAN_DONE, WIFI_CFG, WIFI_NET, BT_CMD, BT_STATUS, BT_DEVICE, BT_DONE = 0x500, 0x501, 0x502, 0x504, 0x505, 0x520, 0x521, 0x522, 0x523
S_NCFG, S_NSTAT = "<B3x4s4s4s4s16s", "<4BB3x4s4s4s4s16s4s4s4s4s4s6s4sI"
S_WCFG, S_WNET, S_AP = "<4B32s64s4s4s4s4s", "<5Bb2B32s4s4s4s4s6s2x", "<HHbBB6sB32s"
S_BCMD, S_BSTAT, S_BDEV, S_BDONE = "<BB6s24s", "<4BIB6sb24s", "<3B6sb24s", "<BB"
NERR = ["", "impossible IP address", "impossible mask", "impossible gateway", "impossible name (letters, digits, -)", "impossible DNS address"]
NSTATE = ["no network while the PC is off", "no cable", "the link is slower than 1000 Mbit/s: this card can't use it", "asking the router for an address", "address from the router (DHCP)",
          "fixed address", "nobody gave an address, so the card chose its own", "FPGA design before version 8: no DHCP", "the Ethernet chip does not answer"]
WSTATE = ["off", "searching", "on, not joined", "joining", "joined"]
WWHY = ["", "network not found", "wrong password", "no address from the router", "connection lost", "impossible values"]
BSTATE = ["off", "on, no keyboard paired", "searching", "waiting for the keyboard", "pairing", "connected"]
BERR = ["", "busy, try again", "no connection to the keyboard", "pairing refused", "not a keyboard this card understands", "Bluetooth does not start"]
FX_CMD, FX_STATUS, FX_DATA, FX_READ = 0x605, 0x606, 0x607, 0x608
RE_CMD, RE_STATUS, RE_DATA, RE_READ, RE_WRITES = 0x600, 0x601, 0x602, 0x603, 0x604
S_CFG, S_STATUS = "<4B12s4sH", "<BBBBBBbBIIHH6s4sH"
S_SCFG, S_SSTAT, S_MOUNT, S_DREAD, S_DDATA = "<6BH", "<BB6BH4BIII", "<6B", "<BBH", "<BBH"
S_HMOUNT, S_HSTAT, S_HREAD, S_HDATA = "<4BHHII", "<4B4BHHIIIIII", "<IHH", "<IB3x"
S_FCMD, S_FSTAT = "<6BHII", "<8BIIIIIHBB"
S_RCMD, S_RSTAT = "<6BHII", "<8BIIIIIHH"
SRC = {"lines": 1, "sense": 2, "cycles": 4, "audio": 8}
KINDS = {"io": 1, "mem": 2, "dma": 4, "refresh": 8}
RKIND = {"rom": 0, "byte": 1, "page": 2, "intel": 3}
RERR = ["ok", "size not possible", "image checksum wrong", "busy (disarm first)", "the PC is on", "no image loaded", "two reads of the chip differ", "flash error",
        "not switched on", "not possible in this mode", "the disk is write protected", "no turning disk seen", "90 steps and no track 0",
        "the lines don't look like the floppy adaptor", "switched off: nothing from this computer for 3 s"]
FO_CMD, FO_LINES, S_FLOPPY, S_FLINES = 0x138, 0x139, "<4B4HI", "<4BHHhHII"
S_GCMD, S_GSTAT = "<BBH", "<4BIIHBB"
GERR = ["ok", "the FPGA does not hold the graphics design (PC off, or debug design loaded)", "no video BIOS stored (gfx bios FILE)", "the video BIOS did not load into the FPGA",
        "the memory chip U_RAM does not hold the video BIOS (rev 15.1 or later, with the chip fitted?)", "the slot drive was refused", "the FPGA stopped answering"]
FWERR = ["ok", "size not possible", "piece out of order", "flash error", "checksum wrong, or not a video BIOS", "not started", "restarting"]
SERR = ["ok", "FPGA not running, or its design is too old (version 4 needed)", "settings not possible", "serial port and floppy interrupt share a level output: use one of IRQ3-9 and one of IRQ10-15",
        "not a valid option ROM", "slot drive refused, or the FPGA stopped answering", "this FPGA design has no hard disk (version 7 needed)"]
HERR = ["", "size or geometry not possible", "the PC is using another image: switch it off or reset it first"]
GEOM = {163840: (40, 1, 8), 184320: (40, 1, 9), 327680: (40, 2, 8), 368640: (40, 2, 9), 737280: (80, 2, 9), 1228800: (80, 2, 15), 1474560: (80, 2, 18), 2949120: (80, 2, 36)}
COMS = {"3F8": 0, "2F8": 1, "3E8": 2, "2E8": 3}
RSTATE = ["idle", "armed, waiting for the PC's power", "answering for the PC's ROM", "reading the chip"]


def crc16(d, c=0xFFFF):
    for b in d:
        c ^= b << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
    return c


def cobs(d):
    out, blk = bytearray(), bytearray()
    for b in d:
        if b == 0:
            out += bytes([len(blk) + 1]) + blk
            blk = bytearray()
        else:
            blk.append(b)
            if len(blk) == 254:
                out += b"\xff" + blk
                blk = bytearray()
    return bytes(out + bytes([len(blk) + 1]) + blk)


def uncobs(b):
    o, i = bytearray(), 0
    while i < len(b):
        c = b[i]
        o += b[i + 1:i + c]
        i += c
        if c < 0xFF and i < len(b):
            o.append(0)
    return bytes(o)


def frame(flags, src, dst, seq, typ, payload):
    raw = bytes([0x10 | flags, src, dst, seq]) + struct.pack("<HH", typ, len(payload)) + payload
    return cobs(raw + struct.pack("<H", crc16(raw))) + b"\0"


def unframe(b):
    """(flags, src, dst, seq, type, payload) or None"""
    r = uncobs(b)
    if len(r) < 10 or r[0] >> 4 != 1:
        return None
    typ, n = struct.unpack_from("<HH", r, 4)
    if len(r) != n + 10 or crc16(r[:-2]) != struct.unpack("<H", r[-2:])[0]:
        return None
    return r[0] & 15, r[1], r[2], r[3], typ, r[8:-2]


class Card:
    def __init__(self, port, show_log=True):
        self.s, self.buf, self.seq, self.show_log = port, bytearray(), 0, show_log
        self.events = []

    def frames(self):
        self.buf += self.s.read(4096)
        while 0 in self.buf:
            i = self.buf.index(0)
            f = unframe(bytes(self.buf[:i]))
            del self.buf[:i + 1]
            if not f:
                continue
            if f[4] == LOG and self.show_log:
                print("card:", f[5][1:].decode(errors="replace"))
            yield f

    def ask(self, dst, typ, payload, answers, timeout=3.0):
        self.seq = (self.seq + 1) & 255
        self.s.write(frame(1, HOST, dst, self.seq, typ, payload))
        end = time.monotonic() + timeout
        got = None
        while got is None:
            if time.monotonic() > end:
                raise TimeoutError("no answer from the " + ("BIOS emulator" if dst == BIOS else "card"))
            for f in self.frames():
                if got is None and f[4] in answers and f[3] == self.seq and f[0] & 2 and f[1] == dst:
                    got = f[4], f[5]
                else:
                    self.events.append(f)
            del self.events[:-1000]
        return got

    # ---- stream
    def stream(self, cfg=b""):
        v = struct.unpack(S_STATUS, self.ask(ISA, STREAM_CFG, cfg, (STREAM_STATUS,))[1])
        return dict(zip(("gateware", "sources", "dest", "kinds", "usb", "net", "phase", "flags", "drops", "datagrams", "good", "bad", "mac", "ip", "port"), v))

    def test(self, name, arg16=0, timeout=5.0, arg8=0):
        ids = {"phy": T_ETH_PHY, "trim": T_ETH_TRIM, "config": T_FPGA_CONFIG, "slot": T_FPGA_SLOT, "adc": T_ADC, "spi": T_FPGA_SPI, "memory": T_MEMORY}
        p = self.ask(ISA, TEST_CMD, struct.pack(S_TCMD, ids[name], arg8, arg16, 0), (TEST_RESULT,), timeout)[1]
        return bool(p[1]), struct.unpack_from("<8i", p, 4)

    # ---- FPGA design (target 1) and video BIOS (target 2)
    def upload(self, target, data, place=0):
        def ok(typ, p):
            r = self.ask(ISA, typ, p, (FW_STATUS,), 10)[1][0]
            if r:
                raise IOError(FWERR[r])
        ok(FW_BEGIN, struct.pack("<BB2xII", target, place, len(data), zlib.crc32(data)))
        for o in range(0, len(data), 1008):
            ok(FW_CHUNK, struct.pack("<I", o) + data[o:o + 1008])
        ok(FW_END, b"")

    def gfx(self, op=0, flags=0):
        v = struct.unpack(S_GSTAT, self.ask(ISA, GFX_CMD, struct.pack(S_GCMD, op, flags, 0), (GFX_STATUS,), 5)[1])
        return dict(zip(("err", "state", "flags", "gateware", "size", "crc", "loaded", "frames"), v))

    def vbios(self, op=0, place=0, name=""):
        p = self.ask(ISA, VBIOS_CMD, struct.pack("<BB2x24s", op, place, name.encode("ascii", "replace")), (VBIOS_LIST,), 5)[1]
        return p[0], p[1], p[2], [(c, n.split(b"\0")[0].decode("ascii", "replace")) for c, n in struct.iter_unpack("<I24s", p[4:])]

    # ---- the card's network, Wi-Fi and Bluetooth
    def net(self, cfg=b""):
        v = struct.unpack(S_NSTAT, self.ask(ISA, NET_CFG, cfg, (NET_STATUS,))[1])
        return dict(zip(("err", "state", "speed", "wifi_state", "mode", "f_ip", "f_mask", "f_gw", "f_dns", "name", "ip", "mask", "gateway", "dns", "server", "mac", "wifi_ip", "lease"), v))

    def wifi(self, cfg=b""):
        v = struct.unpack(S_WNET, self.ask(RADIO, WIFI_CFG, cfg, (WIFI_NET,), 5)[1])
        return dict(zip(("state", "why", "on", "mode", "channel", "rssi", "has_pass", "ssid_len", "ssid", "ip", "mask", "gateway", "dns", "mac"), v))

    def bt(self, op=0, typ=0, addr=bytes(6), name=b""):
        v = struct.unpack(S_BSTAT, self.ask(RADIO, BT_CMD, struct.pack(S_BCMD, op, typ, addr, name), (BT_STATUS,), 5)[1])
        return dict(zip(("err", "state", "paired", "battery", "passkey", "type", "addr", "rssi", "name"), v))

    def collect(self, typ, last, seconds):
        """The messages typ from the radio until the message last."""
        out, end, mine = [], time.monotonic() + seconds, self.events
        self.events = []
        while time.monotonic() < end:
            for f in mine:
                if f[1] == RADIO and f[4] == typ:
                    out.append(f[5])
                if f[1] == RADIO and f[4] == last:
                    return out
            mine = list(self.frames())
        raise TimeoutError("the search did not end")

    # ---- slot devices
    def slot(self, cfg=b""):
        v = struct.unpack(S_SSTAT, self.ask(ISA, SLOT_CFG, cfg, (SLOT_STATUS,), 5)[1])
        return dict(zip(("err", "running", "devices", "options", "com_port", "com_irq", "fdc_irq", "reserved", "rom_seg", "com_lines", "motors", "cyl_a", "cyl_b", "reads", "writes", "errors"), v))

    def slot_rom(self, image):
        for o in range(0, len(image), 1008):
            if self.ask(ISA, SLOT_ROM, struct.pack("<H", o) + image[o:o + 1008], (SLOT_STATUS,))[1][0] == 2:
                raise IOError(SERR[2])

    def mount(self, unit, disk):
        self.ask(ISA, DISK_MOUNT, struct.pack(S_MOUNT, unit, *(disk.mount() if disk else (0, 0, 0, 0)), 0), (SLOT_STATUS,))

    # ---- floppy drive emulator
    def fdd(self, op=0, unit=0, flags=0, geom=(0, 0, 0), size=0, crc=0):
        return fdd_status(self.ask(BIOS, FX_CMD, struct.pack(S_FCMD, op, unit, flags, *geom, 0, size, crc), (FX_STATUS,), 60)[1])

    def fdd_load(self, image):
        s = self.fdd(1, geom=GEOM[len(image)], size=len(image))
        for o in range(0, len(image), 1008):
            if s["err"]:
                break
            s = fdd_status(self.ask(BIOS, FX_DATA, struct.pack("<I", o) + image[o:o + 1008], (FX_STATUS,), 5)[1])
        return s if s["err"] else self.fdd(2, crc=zlib.crc32(image))

    def fdd_read(self, size):
        out = bytearray()
        while len(out) < size:
            t, p = self.ask(BIOS, FX_READ, struct.pack("<II", len(out), min(1008, size - len(out))), (FX_DATA, FX_STATUS))
            if t == FX_STATUS:
                raise IOError(RERR[p[0]])
            out += p[4:]
        return bytes(out)

    # ---- BIOS emulator
    def rom(self, op, kind=0, flags=0, sector=12, mfr=0, dev=0, size=0, crc=0, timeout=5.0):
        p = self.ask(BIOS, RE_CMD, struct.pack(S_RCMD, op, kind, flags, sector, mfr, dev, 0, size, crc), (RE_STATUS,), timeout)[1]
        return rom_status(p)

    def rom_write(self, image):
        for o in range(0, len(image), 1008):
            t, p = self.ask(BIOS, RE_DATA, struct.pack("<I", o) + image[o:o + 1008], (ACK, RE_STATUS))
            if t == RE_STATUS:
                raise IOError(RERR[p[0]])

    def rom_read(self, size):
        out = bytearray()
        while len(out) < size:
            t, p = self.ask(BIOS, RE_READ, struct.pack("<II", len(out), min(1008, size - len(out))), (RE_DATA, RE_STATUS))
            if t == RE_STATUS:
                raise IOError(RERR[p[0]])
            out += p[4:]
        return bytes(out)


# test numbers and layout from protocol/include/atxovp_proto.h (test_card.py compares them with the C header)
T_ETH_PHY, T_ETH_TRIM, T_FPGA_CONFIG, T_FPGA_SLOT, S_TCMD = 20, 21, 8, 14, "<BBHI"
T_ADC, T_FPGA_SPI, T_MEMORY = 7, 17, 22


CHIPS = {0x4002093: "XC6SLX16 (rev 15 to 17)", 0x4024093: "XC6SLX25T (rev 18 to 21)", 0x4001093: "XC6SLX9 (Rev 2.17)"}


def chip_of(design):
    """The FPGA a .bin was built for: ISE writes the chip's ID code near the start (register write 31C2). The top 4 bits are the chip's version."""
    i = design.find(b"\x31\xC2", 0, 256)
    return CHIPS.get(struct.unpack_from(">I", design, i + 2)[0] & 0xFFFFFFF, "an unknown chip") if i > 0 else "an unknown chip"


FL = ["density", "motor A", "select B", "select A", "motor B", "dir", "step", "write data", "write gate", "side 1", "index", "track 0", "write protect", "read data", "disk change"]


def floppy_status(p):
    s = dict(zip(("err", "on", "mode", "supported", "lines", "changed", "cyl", "rpm10", "steps", "pulses"), struct.unpack(S_FLINES, p)))
    if s["err"]:
        raise IOError("floppy: " + RERR[s["err"]])
    return s


def floppy_run(card, tap, seconds, unit):
    """Floppy lines on the screen; with the controller adaptor also a small tour of a real drive. The card lets go by itself after 3 s without us."""
    def cmd(op, mode=0, flags=0, mask=0, lines=0, steps=0, us=0):
        return floppy_status(card.ask(BIOS, FO_CMD, struct.pack(S_FLOPPY, op, mode, flags, 0, mask, lines, steps, us, 0), (FO_LINES,))[1])

    def show(t):
        end = time.monotonic() + t
        while time.monotonic() < end:
            s = cmd(0)
            print(f"track {s['cyl'] if s['cyl'] >= 0 else '?':>2}  {s['rpm10'] / 10:5.1f} rpm  {s['pulses']:6} read pulses  active: {', '.join(n for i, n in enumerate(FL) if s['lines'] >> i & 1) or '-'}", flush=True)
            time.sleep(0.5)
    try:
        cmd(1, 2 if tap else 1)
        if not tap:
            on = (8 | 2, 4 | 16)["AB".index(unit)]
            cmd(3, mask=0x1E, lines=on)
            show(1.5)
            cmd(5)
            show(1.5)
            cmd(4, flags=1, steps=5)
            show(1)
            cmd(4, steps=5)
        show(seconds)
    finally:
        cmd(2)


def fdd_status(p):
    return dict(zip(("err", "on", "unit", "flags", "cyls", "heads", "spt", "cyl", "size", "crc", "reads", "writes", "lost", "dirty", "lines", "reserved"), struct.unpack(S_FSTAT, p)))


def show_fdd(s):
    print(f"floppy drive emulator: {'ON as drive ' + 'AB'[s['unit']] if s['on'] else 'off'}{', write protected' if s['on'] and s['flags'] & 1 else ''}; starts by itself: {'yes' if s['flags'] & 2 else 'no'}")
    print(f"  image: " + (f"{s['size'] // 1024} KB ({s['cyls']} tracks, {s['heads']} sides, {s['spt']} sectors)" if s["size"] else "none"))
    if s["on"]:
        print(f"  head on track {s['cyl']}, motor {'on' if s['lines'] & 2 else 'off'}, sectors written {s['writes']}, writes lost {s['lost']}" + (", NOT SAVED YET: wait for the motor to stop" if s["dirty"] else ""))
    if s["err"]:
        sys.exit("error: " + ("a BIOS socket with a supply is connected, not the floppy adaptor" if s["err"] == 4 else RERR[s["err"]]))


def rom_status(p):
    v = struct.unpack(S_RSTAT, p)
    return dict(zip(("err", "state", "kind", "flags", "sector", "mfr", "dev", "saved", "size", "crc", "writes", "lost", "changed", "socket_mv", "slot_mv"), v))


def show_stream(s):
    if not s["gateware"]:
        print("FPGA not running (is the slot powered and a rev 15 design loaded?)")
    on = lambda table, v: " ".join(k for k, b in table.items() if v & b) or "nothing"
    print(f"stream: {on(SRC, s['sources'])}; to {on({'usb': 1, 'net': 2}, s['dest'])}; cycles: {on(KINDS, s['kinds'])}")
    u = s["usb"]
    print("USB 2.0:", ("high speed" if u & 2 else "full speed") + (", suspended" if u & 4 else "") if u & 1 else "not connected to a PC")
    n = s["net"]
    print("Ethernet:", "chip does not answer" if not n & 8 else "no link" if not n & 1 else ("1000 Mbit/s" if n & 2 else "link below 1000 Mbit/s (no stream)")
          + (", a PC is subscribed" if n & 16 else ""))
    print(f"  {'.'.join(map(str, s['ip']))} port {s['port']}, MAC {s['mac'].hex(':')}, received {s['good']} good {s['bad']} bad, clock step {s['phase']}")
    print(f"sent {s['datagrams']} datagrams, dropped {s['drops']} records" + (", SENSE BYTES LOST" if s["flags"] & 2 else ""))


def show_gfx(s):
    print("graphics card:", ["no FPGA design with the graphics card running", "design loaded, slot not driven", f"RUNNING, {'8' if s['flags'] & 2 else '16'}-bit memory cycles"][s["state"]]
          + f"; starts with the PC: {'yes' if s['flags'] & 1 else 'no'}")
    print(f"  video BIOS stored: {'CRC-32 %08X' % s['crc'] if s['size'] else 'none'}; in the memory chip: {s['loaded']} bytes")
    if s["err"]:
        sys.exit("error: " + GERR[s["err"]])


class Disk:
    """a floppy image file on this computer"""
    def __init__(self, name, write=False, hd5=False):
        self.f = open(name, "r+b" if write else "rb")
        size = self.f.seek(0, 2)
        if size not in GEOM:
            sys.exit(f"{name}: {size} bytes is not the size of a plain floppy image ({' '.join(str(k // 1024) for k in GEOM)} KB)")
        self.geom, self.write, self.sectors = GEOM[size], write, size // 512
        self.hd5 = hd5 and self.geom[0] == 40

    def mount(self):
        return (1 | (not self.write) << 1 | self.hd5 << 2,) + self.geom

    def get(self, lba):
        if lba >= self.sectors:
            return None
        self.f.seek(lba * 512)
        return self.f.read(512)

    def put(self, lba, data):
        if not self.write or lba >= self.sectors or len(data) != 512:
            return False
        self.f.seek(lba * 512)
        self.f.write(data)
        self.f.flush()
        return True


def hdd_mount(flags, cyls, heads, spt, sectors, ident):
    return struct.pack(S_HMOUNT, flags, heads, spt, 0, cyls, 0, sectors, ident)


def hdd_status(p):
    v = struct.unpack(S_HSTAT, p)
    return dict(zip(("err", "running", "in_use", "busy", "flags", "heads", "spt", "r1", "cyls", "r2", "sectors", "id", "reads", "writes", "errors", "last_lba"), v))


def hdd_answer(img, typ, p, write=True):
    """what the card gets back for HDD_READ or HDD_WRITE: list of (type, payload). img: a bytearray or memory map of the whole image"""
    if typ == HDD_READ:
        lba, n, _ = struct.unpack(S_HREAD, p)
        return [(HDD_DATA, struct.pack(S_HDATA, i, (i + 1) * 512 > len(img)) + bytes(img[i * 512:(i + 1) * 512])) for i in range(lba, lba + n)]
    lba = struct.unpack_from(S_HDATA, p)[0]
    ok = write and (lba + 1) * 512 <= len(img) and len(p) == 520
    if ok:
        img[lba * 512:(lba + 1) * 512] = p[8:]
    return [(HDD_DONE, struct.pack(S_HDATA, lba, not ok))]


class HardDisk:
    """an image of a hard disk on this computer: plain sectors, as the desktop app makes it"""
    def __init__(self, name, write=False, behind=False):
        self.f = open(name, "r+b" if write else "rb")
        size = self.f.seek(0, 2) // 512
        self.f.seek(0)
        b = self.f.read(512)
        self.heads, self.spt = 16, 63
        if size and b[510:512] == b"\x55\xAA":            # the partition's last head and sector tell how the image was made
            for i in range(446, 510, 16):
                if b[i + 4] and b[i + 5] and b[i + 6] & 63:
                    self.heads, self.spt = b[i + 5] + 1, b[i + 6] & 63
                    break
        self.cyls = min(1024, size // (self.heads * self.spt))
        if not self.cyls:
            sys.exit(f"{name}: too small for a hard disk image")
        self.write, self.sectors, self.behind = write, size, behind
        self.map = mmap.mmap(self.f.fileno(), size * 512, access=mmap.ACCESS_WRITE if write else mmap.ACCESS_READ)
        self.ident = zlib.crc32(os.path.abspath(name).encode()) ^ size

    def mount(self):
        return hdd_mount(1 | (not self.write) << 1 | self.behind << 2, self.cyls, self.heads, self.spt, self.sectors, self.ident)


class Server:
    """answers the card's disk requests and passes serial bytes on"""
    def __init__(self, card, disks, com_out, hard=None):
        self.hard = hard
        self.card, self.disks, self.com_out, self.out, self.room, self.wait = card, disks, com_out, bytearray(), 0, 0.0

    def send(self, typ, payload):
        self.card.seq = (self.card.seq + 1) & 255
        self.card.s.write(frame(0, HOST, ISA, self.card.seq, typ, payload))

    def handle(self, f):
        typ, p = f[4], f[5]
        if typ == DISK_READ:
            unit, n, lba = struct.unpack(S_DREAD, p)
            for i in range(lba, lba + n):
                d = self.disks[unit].get(i) if self.disks[unit] else None
                self.send(DISK_DATA, struct.pack(S_DDATA, unit, d is None, i) + (d or b""))
        elif typ == DISK_WRITE:
            unit, _, lba = struct.unpack_from(S_DDATA, p)
            ok = self.disks[unit] is not None and self.disks[unit].put(lba, p[4:])
            self.send(DISK_DONE, struct.pack(S_DDATA, unit, not ok, lba))
        elif typ in (HDD_READ, HDD_WRITE) and self.hard:
            for t, q in hdd_answer(self.hard.map, typ, p, self.hard.write):
                self.send(t, q)
        elif typ == SLOT_COM:
            self.room = struct.unpack_from("<H", p)[0]
            if f[0] & 2:                                 # the answer to what we sent last
                self.wait = 0.0
            if len(p) > 2:
                self.com_out(p[2:])

    def poll(self):
        while self.card.events:
            self.handle(self.card.events.pop(0))
        for f in self.card.frames():
            self.handle(f)
        now = time.monotonic()
        if self.out and now >= self.wait:                # one piece at a time; a full card is asked again a little later
            n = min(self.room, 256)
            self.send(SLOT_COM, struct.pack("<H", 0) + self.out[:n])
            del self.out[:n]
            self.wait = now + (0.5 if n else 0.02)


def show_slot(s):
    d = s["devices"]
    names = [n for b, n in ((1, ("serial mouse " if s["options"] & 8 else "serial port ") + [*COMS][s["com_port"] & 3] + (f" IRQ{s['com_irq']}" if s["com_irq"] else " without interrupt")),
                            (2, "floppy controller " + ("370" if s["options"] & 2 else "3F0") + (f" IRQ{s['fdc_irq']}" if s["fdc_irq"] else " without interrupt")),
                            (4, f"ROM at {s['rom_seg']:04X}:0"),
                            (8, f"hard disk, ports {0x300 + 32 * (s['reserved'] & 3):X}, ROM at {s['rom_seg'] or 0xC800:04X}:0"),
                            (16, "card BIOS: start-up screen and menu")) if d & b]
    print("slot devices:", "RUNNING: " + ", ".join(names) if s["running"] else "off" + (" (set up: " + ", ".join(names) + ")" if names else ""))
    if d & 2:
        print(f"  sectors read {s['reads']}, written {s['writes']}, commands with an error {s['errors']}, heads on track {s['cyl_a']} / {s['cyl_b']}")
    if s["err"]:
        sys.exit("error: " + SERR[s["err"]])


def slot_run(card, o, rom):
    disks = [Disk(n, o.write, o.hd5) if n else None for n in (o.a, o.b)]
    floppy = any(disks)
    hard = HardDisk(o.hdd, o.write, o.behind) if o.hdd else None
    dev = bool(o.com) | floppy << 1 | (rom is not None) << 2 | bool(hard) << 3
    com = COMS[o.com] if o.com else 0
    old = o.com and floppy and o.comirq is None and not card.test("spi")[1][3] & 0x10      # before rev 20 the two share a level
    com_irq = o.comirq if o.comirq is not None else 0 if old else (4, 3)[com & 1]
    if old:
        print("serial port without an interrupt: IRQ3/4 cannot be used together with the floppy's IRQ6. --comirq 10 is possible if the PC's program can use it")
    client = []

    def com_out(d):
        if o.tcp:
            for c in client[:]:
                try:
                    c.sendall(d)
                except OSError:
                    client.remove(c)
        else:
            sys.stdout.write(d.decode("cp437"))
            sys.stdout.flush()
    srv = Server(card, disks, com_out, hard)
    if hard:
        s = hdd_status(card.ask(ISA, HDD_MOUNT, hard.mount(), (HDD_STATUS,))[1])
        if s["err"]:
            sys.exit("error: " + HERR[s["err"]])
        print(f"hard disk: {hard.cyls} cylinders, {hard.heads} heads, {hard.spt} sectors, {hard.cyls * hard.heads * hard.spt // 2048} MB. Reset the PC now if it is on")
    if rom is not None:
        card.slot_rom(rom)
    if o.tcp:
        lis = socket.create_server(("127.0.0.1", o.tcp))      # only this computer can connect
        lis.setblocking(False)
        print(f"serial port: connect a terminal to localhost, TCP port {o.tcp}")
    elif o.com and sys.stdin.isatty():
        def keys():
            while True:
                srv.out.extend(sys.stdin.readline().rstrip("\n").encode("cp437", "replace") + b"\r")
        threading.Thread(target=keys, daemon=True).start()
    try:
        for i, d in enumerate(disks):
            card.mount(i, d)
        show_slot(card.slot(struct.pack(S_SCFG, dev, (not o.no3f7) | o.fdc370 << 1 | o.fastdma << 2, com, com_irq, o.fdcirq, 0, int(o.romseg or "D000", 16) if rom is not None else int(o.romseg or "0", 16))))
        print("serving; Ctrl+C switches the slot devices off")
        while True:
            srv.poll()
            if o.tcp:
                try:
                    c, _ = lis.accept()
                    c.setblocking(False)
                    client.append(c)
                except BlockingIOError:
                    pass
                for c in client[:]:
                    try:
                        d = c.recv(1024)
                        if d:
                            srv.out += d
                        else:
                            client.remove(c)
                    except BlockingIOError:
                        pass
                    except OSError:
                        client.remove(c)
    except KeyboardInterrupt:
        pass
    finally:
        show_slot(card.slot(struct.pack(S_SCFG, 0, 0, 0, 0, 0, 0, 0)))


def ip4(b):
    return socket.inet_ntoa(b)


def addresses(words):
    """IP MASK [GATEWAY [DNS]] -> 4 x 4 bytes"""
    b = [socket.inet_aton(w) for w in words]
    return b + [bytes(4)] * (4 - len(b))


def show_net(s):
    if s["err"]:
        print("NOT taken: " + NERR[s["err"]])
    print(f"Ethernet: {NSTATE[s['state']]}" + (f", {ip4(s['ip'])} mask {ip4(s['mask'])} gateway {ip4(s['gateway'])} DNS {ip4(s['dns'])}" if s["ip"] != bytes(4) else ""))
    print(f"  name {s['name'].split(bytes(1))[0].decode('ascii', 'replace') or 'BUSRANGER'}, hardware address {s['mac'].hex(':')}"
          + (f", address lasts {s['lease'] // 60} more minutes" if s["state"] == 4 and s["lease"] != 0xFFFFFFFF else ""))
    if s["wifi_ip"] != bytes(4):
        print(f"Wi-Fi: {ip4(s['wifi_ip'])}")


def show_wifi(s):
    name = s["ssid"][:s["ssid_len"]].decode("utf-8", "replace")
    print(f"Wi-Fi: {WSTATE[s['state']] if s['state'] < 5 else s['state']}" + (f", network {name}" if name else "") + (f", {ip4(s['ip'])}, signal {s['rssi']} dBm, channel {s['channel']}" if s["state"] == 4 else "")
          + (f" ({WWHY[s['why']]})" if s["why"] else ""))


def show_bt(s):
    name = s["name"].split(b"\0")[0].decode("utf-8", "replace")
    print(f"Bluetooth: {BSTATE[s['state']]}" + (f", {name or s['addr'].hex(':')}" if s["paired"] or s["state"] == 4 else "") + (f", battery {s['battery']} %" if s["state"] == 5 and s["battery"] <= 100 else "")
          + (f" ({BERR[s['err']]})" if s["err"] else ""))
    if s["passkey"]:
        print(f"  Type {s['passkey']:06} and Enter on the Bluetooth keyboard")


def bt_search(card):
    s = card.bt(3)
    if s["err"]:
        show_bt(s)
        sys.exit(1)
    return [struct.unpack(S_BDEV, p) for p in card.collect(BT_DEVICE, BT_DONE, 15)]


def run_wifi(card, x):
    op = x[0] if x else ""
    if op == "scan":
        card.s.write(frame(0, HOST, RADIO, 0, WIFI_SCAN, b""))
        for p in sorted(card.collect(WIFI_AP, WIFI_SCAN_DONE, 20), key=lambda p: -struct.unpack(S_AP, p)[2]):
            _, _, rssi, ch, auth, mac, n, ssid = struct.unpack(S_AP, p)
            print(f"{rssi:4} dBm  channel {ch:2}  {'open    ' if not auth else 'password'}  {ssid[:n].decode('utf-8', 'replace') if n else '(hidden)'}")
        return True
    if op == "join":
        import getpass
        name, pw, a = x[1].encode(), getpass.getpass("Password (empty = open network): ").encode(), addresses(x[2:])
        if not 1 <= len(name) <= 32 or (pw and not 8 <= len(pw) <= 63):
            sys.exit("a network name has 1 to 32 characters, a password 8 to 63")
        s = card.wifi(struct.pack(S_WCFG, 1, 1 if x[2:] else 0, len(name), len(pw), name, pw, *a))
        end = time.monotonic() + 30
        while s["state"] != 4 and not s["why"] and time.monotonic() < end:
            time.sleep(0.5)
            s = card.wifi()
    else:
        s = card.wifi(struct.pack(S_WCFG, {"off": 2, "on": 3, "forget": 4}[op], 0, 0, 0, b"", b"", *addresses([])) if op else b"")
    show_wifi(s)
    return not s["why"]


def run_bt(card, x):
    op = x[0] if x else ""
    if op in ("search", "pair"):
        found = [d for d in bt_search(card) if op == "search" or d[1] == 1]
        if op == "search":
            keys = 0
            for _, kind, _, addr, rssi, name in found:
                keys += kind == 1
                print(f"{keys if kind == 1 else '-':>2}  {rssi:4} dBm  {['other   ', 'keyboard', 'mouse   '][min(kind, 2)]}  {name.split(bytes(1))[0].decode('utf-8', 'replace') or addr.hex(':')}")
            print("bt pair N takes keyboard N" if keys else "no keyboard found: put it into pairing mode. Only Bluetooth LE ones work (Bluetooth 4 and later)")
            return True
        n = int(x[1])
        if not 1 <= n <= len(found):
            sys.exit(f"{len(found)} keyboards found this time")
        d = found[n - 1]
        s = card.bt(4, d[2], d[3], d[5])
        end, told = time.monotonic() + 60, 0
        while s["state"] != 5 and not s["err"] and time.monotonic() < end:
            if s["passkey"] and s["passkey"] != told:
                show_bt(s)
                told = s["passkey"]
            time.sleep(0.5)
            s = card.bt()
    else:
        s = card.bt({"": 0, "on": 1, "off": 2, "forget": 5}[op])
    show_bt(s)
    return not s["err"]


def show_rom(s):
    print(f"BIOS emulator: {RSTATE[s['state']]}; image {s['size'] // 1024} KB, CRC-32 {s['crc']:08X}, kept in the module: {'yes' if s['saved'] else 'no'}")
    print(f"  socket supply {s['socket_mv']} mV; writes seen {s['writes']}, bytes changed {s['changed']}, not reported {s['lost']}")
    if s["err"]:
        sys.exit("error: " + RERR[s["err"]])


def open_port(name, direct):
    import serial
    from serial.tools import list_ports
    if not name:
        pid = 5 if direct else 3
        c = [p.device for p in list_ports.comports() if p.vid == 0x1209 and p.pid == pid]
        if len(c) != 1:
            sys.exit(f"{len(c)} ports with USB numbers 1209:{pid:04X} found" + (": " + " ".join(c) if c else "") + "; give --port")
        name = c[0]
    return serial.Serial(name, 115200, timeout=0.05, write_timeout=5)


def trim(card, ms):
    st = card.stream()
    ip = ".".join(map(str, st["ip"]))
    stop = threading.Event()

    def send():                                          # any whole frame counts; broadcast needs no address resolution
        socks = []
        for a in {x[4][0] for x in socket.getaddrinfo(socket.gethostname(), None, socket.AF_INET)}:   # every network port: which one has the card?
            k = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            k.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
            k.bind((a, 0))
            socks.append(k)
        while not stop.is_set():
            for k in socks * 10:
                try:
                    k.sendto(bytes(range(256)) * 4, ("255.255.255.255", 9))
                except OSError:
                    pass                                 # that port has no cable
            time.sleep(0.001)
    t = threading.Thread(target=send, daemon=True)
    t.start()
    try:
        ok, v = card.test("trim", ms, 60)
    finally:
        stop.set()
        t.join()
    print(f"receive clock ({ip}): good from step {v[0]} to {v[1]}, set to {v[2]} ({v[3]} tried): {'ok' if ok else 'NO usable window'}")
    return ok


def first_check(card, wait=1.5):
    """A new card out of the PC, on USB alone. Changes nothing that is kept, and never drives the slot."""
    bad = []

    def line(name, ok, text, hint=""):
        print(f"{'PASS' if ok else 'FAIL'}  {name:22} {text}" + (f"\n      {hint}" if not ok and hint else ""))
        if not ok:
            bad.append(name)
        return ok
    _, v = card.test("adc")
    line("3.3 V supply", 3150 <= v[5] <= 3450, f"{v[5] / 1000:.2f} V (3.15 to 3.45)", "check U_PS")
    line("card 5 V", 4500 <= v[4] <= 5500, f"{v[4] / 1000:.2f} V (4.5 to 5.5)", "weak USB port or cable, or the supply switches")
    line("slot 5 V is dead", v[0] < 500, f"{v[0] / 1000:.2f} V (under 0.5 V with the card out of a PC)", "USB power leaks into the slot, or the card is in a running PC: do not put it into a PC")
    print("      1.2 V and 1.8 V have no sensor: measure TP_1V2 (1.16 to 1.26 V) and TP_1V8 (1.7 to 1.9 V) with a meter")
    ok, v = card.test("config", timeout=10)
    if not line("FPGA loads", ok, f"{v[2]} bytes in {v[1]} ms" if ok else f"code {v[0]}", "no design stored? Load one first: card.py design FILE.bin"):
        return False
    ok, v = card.test("spi")
    if not line("FPGA answers", ok, f"ID {v[1]:02X}, design version {v[2]:02X}, {v[4]} pattern errors", "ID wrong: look for 12 MHz at X_USB pin 3 and 60 MHz at U_USB pin 1, the FPGA runs from it"):
        return False
    st = v[3]
    line("FPGA clocks locked", st & 4, "ok" if st & 4 else "no")
    line("slot not driven", st & 3 == 3, "ok" if st & 3 == 3 else f"status {st:02X}")
    line("rev 20 / 21 design", st & 0x30 == 0x30, ("with" if st & 0x40 else "without") + " graphics card", "this file was built for an older board")
    time.sleep(wait)                                     # the Ethernet chip's set-up
    ok, v = card.test("phy")
    line("Ethernet chip", ok, f"ID {v[0] & 0xFFFFFFFF:08X} (001CC916 expected), its clock output {v[6] / 1000:.2f} MHz", "crystal X_PHY, supplies and reset of U_PHY")
    s = card.stream()
    print(f"      Ethernet cable: {'gigabit link' if s['net'] & 3 == 3 else 'link below gigabit' if s['net'] & 1 else 'none'}; USB 2.0 port: "
          + ("high speed" if s["usb"] & 3 == 3 else "full speed only" if s["usb"] & 1 else "no PC connected") + " (not part of the result)")
    if st & 0x40:
        ok, v = card.test("memory")
        line("memory chip U_RAM", ok, "32 KB written and read back" if ok else GERR[v[0]] if 0 <= v[0] < len(GERR) else f"code {v[0]}")
        line("module memory (PSRAM)", v[2], f"{v[3] // 1024} MB" if v[2] else "not found on RP1's module", "only needed for storing; the card works without it")
    print("RESULT: PASS" if not bad else "RESULT: FAIL: " + ", ".join(bad))
    return not bad


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("cmd", choices=["status", "check", "stream", "ip", "phy", "trim", "log", "rom", "gfx", "design", "slot", "fdd", "menu", "floppy", "net", "wifi", "bt"])
    a.add_argument("args", nargs="*")
    a.add_argument("--port")
    a.add_argument("--direct", action="store_true")
    a.add_argument("--to", nargs="+", choices=["usb", "net"], default=["usb", "net"])
    a.add_argument("--kinds", nargs="+", choices=list(KINDS), default=["io", "mem", "dma"])
    a.add_argument("--kind", choices=list(RKIND), default="rom")
    a.add_argument("--id", default="0:0")
    a.add_argument("--sector", type=int, default=12)
    a.add_argument("--auto", action="store_true")
    a.add_argument("--bus8", action="store_true")
    a.add_argument("--report", action="store_true")
    a.add_argument("--com", type=str.upper, choices=list(COMS))
    a.add_argument("--comirq", type=int)
    a.add_argument("--fdcirq", type=int, default=6)
    a.add_argument("--a")
    a.add_argument("--b")
    a.add_argument("--rom")
    a.add_argument("--romseg")
    a.add_argument("--hdd")
    a.add_argument("--behind", action="store_true")
    a.add_argument("--tcp", type=int)
    a.add_argument("--place", type=int, choices=range(1, 9), default=1)
    a.add_argument("--name", default="")
    a.add_argument("--unit", type=str.upper, choices=["A", "B"], default="A")
    for n in ("write", "hd5", "fdc370", "fastdma", "no3f7"):
        a.add_argument("--" + n, action="store_true")
    o = a.parse_args()
    # check the words before touching the card
    if o.cmd == "stream" and (not o.args or any(x not in SRC and x != "off" for x in o.args)):
        a.error("stream: " + " ".join(SRC) + " or off")
    if o.cmd == "ip" and len(o.args) not in (1, 2):
        a.error("ip: address [port]")
    if o.cmd in ("net", "wifi"):
        ads = {"fixed": o.args[1:], "join": o.args[2:]}.get(o.args[0] if o.args else "", [])
        try:
            good = all(w.count(".") == 3 and socket.inet_aton(w) for w in ads)
        except OSError:
            good = False
        if not good or len(ads) == 1:
            a.error("addresses: IP MASK [GATEWAY [DNS]], such as 192.168.1.50 255.255.255.0 192.168.1.1")
    if o.cmd == "net" and o.args and not (o.args == ["auto"] or o.args[0] == "fixed" and len(o.args) in (3, 4, 5)):
        a.error("net: nothing | auto | fixed IP MASK [GATEWAY [DNS]]")
    if o.cmd == "wifi" and o.args and not (o.args in (["scan"], ["on"], ["off"], ["forget"]) or o.args[0] == "join" and 2 <= len(o.args) <= 6):
        a.error("wifi: nothing | scan | join NAME [IP MASK [GATEWAY [DNS]]] | on | off | forget")
    if o.cmd == "bt" and o.args and not (o.args in (["search"], ["on"], ["off"], ["forget"]) or o.args[0] == "pair" and len(o.args) == 2 and o.args[1].isdigit()):
        a.error("bt: nothing | search | pair N | on | off | forget")
    need = {"status": 0, "load": 1, "arm": 0, "disarm": 0, "save": 0, "dump": 2, "read": 1, "watch": None}
    if o.cmd == "rom" and (not o.args or o.args[0] not in need or (need[o.args[0]] is not None and len(o.args) - 1 != need[o.args[0]])):
        a.error("rom: status | load FILE | arm | disarm | save | dump FILE KB | read FILE | watch [seconds]")
    if o.cmd == "gfx" and (not o.args or {"status": 1, "bios": 2, "on": 1, "off": 1, "list": 1, "use": 2, "delete": 2}.get(o.args[0]) != len(o.args)):
        a.error("gfx: status | bios FILE [--place N --name TEXT] | on [--bus8] | off | list | use N | delete N")
    if o.cmd == "gfx" and o.args[0] in ("use", "delete") and o.args[1] not in list("12345678"):
        a.error("place: 1 to 8")
    if o.cmd == "menu" and o.args not in (["on"], ["off"], ["keys"]):
        a.error("menu: on | off | keys")
    if o.cmd == "design" and len(o.args) != 1:
        a.error("design: FILE.bin | switch")
    if (o.cmd == "gfx" and o.args[0] == "bios") or (o.cmd == "design" and o.args[0] != "switch"):
        new = open(o.args[-1], "rb").read()
        if o.cmd == "gfx" and (len(new) != 32768 or new[:3] != b"\x55\xAA\x40" or sum(new) & 255):
            sys.exit("not a 32 KB video BIOS image")
        if o.cmd == "design" and b"\xAA\x99\x55\x66" not in new[:256]:
            sys.exit("not an FPGA design for this card (.bin from ISE)")
    if o.cmd == "slot" and (len(o.args) != 1 or o.args[0] not in ("status", "off", "run")):
        a.error("slot: status | off | run")
    if o.cmd == "floppy" and not (o.args and o.args[0] in ("watch", "try") and (len(o.args) == 1 or len(o.args) == 2 and o.args[1].isdigit())):
        a.error("floppy: watch [seconds] | try [seconds]")
    if o.cmd == "fdd" and (not o.args or {"status": 1, "off": 1, "on": 1, "load": 2, "read": 2}.get(o.args[0]) != len(o.args)):
        a.error("fdd: status | load DISK.img | on | off | read OUT.img")
    if o.cmd == "fdd" and o.args[0] == "load":
        floppy = open(o.args[1], "rb").read()
        if len(floppy) not in GEOM:
            sys.exit(f"{len(floppy)} bytes is not the size of a plain floppy image")
    oprom = None
    if o.cmd == "slot" and o.args[0] == "run":
        if not (o.com or o.a or o.b or o.rom or o.hdd):
            a.error("slot run: give at least one of --com --a --b --rom --hdd")
        if o.rom:
            oprom = open(o.rom, "rb").read()
            if len(oprom) > 8192 or oprom[:2] != b"\x55\xAA" or not 0 < oprom[2] * 512 <= len(oprom) or sum(oprom[:oprom[2] * 512]) & 255:
                sys.exit("not an option ROM of 8 KB or less (55 AA, size, checksum)")
    image = None
    if o.cmd == "rom" and o.args[0] == "load":
        image = open(o.args[1], "rb").read()
        if len(image) not in [1 << n for n in range(13, 19)]:
            sys.exit(f"{len(image)} bytes: the image must be 8, 16, 32, 64, 128 or 256 KB")
    card = Card(open_port(o.port, o.direct))
    x = o.args
    if o.cmd == "status":
        show_stream(card.stream())
    elif o.cmd == "check":
        sys.exit(0 if first_check(card) else 1)
    elif o.cmd in ("stream", "ip"):
        s = card.stream()
        src, dst, kinds, flags = s["sources"], s["dest"], s["kinds"], 0
        ip, port = s["ip"], s["port"]
        if o.cmd == "stream":
            src = 0 if "off" in x else sum(SRC[k] for k in set(x))
            dst = sum({"usb": 1, "net": 2}[k] for k in set(o.to))
            kinds, flags = sum(KINDS[k] for k in set(o.kinds)), 4
        else:
            ip, port, flags = socket.inet_aton(x[0]), int(x[1]) if len(x) > 1 else port, 2
        show_stream(card.stream(struct.pack(S_CFG, src, dst, kinds, flags, bytes(12), ip, port)))
    elif o.cmd == "net":
        s = card.net()
        if x or o.name:
            old = [s["f_ip"], s["f_mask"], s["f_gw"], s["f_dns"]]
            mode = {"auto": 0, "fixed": 1}[x[0]] if x else s["mode"]
            s = card.net(struct.pack(S_NCFG, mode, *(addresses(x[1:]) if x and mode else old), o.name.encode("ascii", "replace") or s["name"]))
        show_net(s)
        sys.exit(1 if s["err"] else 0)
    elif o.cmd == "wifi":
        sys.exit(0 if run_wifi(card, x) else 1)
    elif o.cmd == "bt":
        sys.exit(0 if run_bt(card, x) else 1)
    elif o.cmd == "phy":
        ok, v = card.test("phy")
        print(f"Ethernet chip ID {v[0] & 0xFFFFFFFF:08X} {'ok' if ok else 'WRONG (001CC916 expected)'}, status {v[1]:04X}, received {v[3]} good {v[4]} bad")
        print(f"clocks: receive {v[5] / 1000:.2f} MHz (125 at gigabit), chip output {v[6] / 1000:.2f} MHz, clock step {v[7]}")
    elif o.cmd == "trim":
        sys.exit(0 if trim(card, int(x[0]) if x else 20) else 1)
    elif o.cmd == "gfx" and x[0] in ("list", "use", "delete"):
        err, chosen, loaded, places = card.vbios({"list": 0, "delete": 2, "use": 3}[x[0]], int(x[1]) - 1 if len(x) > 1 else 0)
        for i, (crc, name) in enumerate(places):
            if name:
                print(f"{i + 1}  {name:24} CRC-32 {crc:08X}{'  chosen' if i == chosen else ''}{'  in use now' if i == loaded else ''}")
        if err:
            sys.exit("error: " + ("no video BIOS in that place" if err == 1 else "that one is in use, or is place 1"))
    elif o.cmd == "menu" and x[0] == "keys":
        print("x opens the menu while the start-up screens stand; then u d l r, Enter alone, q = Esc. End with Ctrl+C")
        try:
            while True:
                for c in input() or "\r":
                    k = {"x": ord("X"), "u": 1, "d": 2, "l": 3, "r": 4, "\r": 5, "q": 6}.get(c.lower())
                    if k:
                        card.s.write(frame(0, HOST, ISA, 0, MENU_KEY, bytes([k])))
        except (KeyboardInterrupt, EOFError):
            pass
    elif o.cmd == "menu":
        s = card.slot()
        if not s["running"] and not s["err"]:
            s["devices"] = 0
        dev = s["devices"] & ~20 | (16 if x[0] == "on" else 0)
        s = card.slot(struct.pack(S_SCFG, dev, s["options"], s["com_port"], s["com_irq"], s["fdc_irq"] or 6, s["reserved"], s["rom_seg"]))
        if not s["err"]:
            card.ask(ISA, SLOT_SAVE, b"\1" if dev else b"\0", (SLOT_STATUS,))
        show_slot(s)
    elif o.cmd == "gfx":
        if x[0] == "bios":
            card.upload(2, new, o.place - 1)
            if o.name:
                card.vbios(1, o.place - 1, o.name)
        show_gfx(card.gfx({"on": 1, "off": 2}.get(x[0], 0), 2 if o.bus8 else 0))
        if x[0] == "bios":
            print("stored; used from the next start (gfx on)")
        if x[0] == "on":
            print("If the PC did not restart by itself, press its reset button. Picture: tools/et4000/gfx_view.py")
    elif o.cmd == "floppy":
        floppy_run(card, x[0] == "watch", int(x[1]) if len(x) > 1 else 10, o.unit)
    elif o.cmd == "fdd":
        if x[0] == "read":
            s = card.fdd()
            if not s["size"]:
                sys.exit("no image in the module")
            open(x[1], "xb").write(card.fdd_read(s["size"]))
        elif x[0] == "load":
            s = card.fdd_load(floppy)
        else:
            s = card.fdd({"on": 3, "off": 4}.get(x[0], 0), "AB".index(o.unit), (not o.write) | o.auto << 1)
        show_fdd(s)
    elif o.cmd == "slot":
        if x[0] == "run":
            slot_run(card, o, oprom)
        else:
            show_slot(card.slot(struct.pack(S_SCFG, 0, 0, 0, 0, 0, 0, 0) if x[0] == "off" else b""))
    elif o.cmd == "design":
        if x[0] == "switch":
            ok, v = card.test("slot", arg8=1)
            if not ok:
                sys.exit("there is no other design in the card")
        else:
            print(f"{len(new)} bytes, built for {chip_of(new)}")
            card.upload(1, new)
        ok, v = card.test("config", timeout=10)
        print("design loaded into the FPGA" if ok else "design stored; the FPGA did not take it now" + (" (no 3.3 V on the card)" if v[0] == 5 else " (refused by the FPGA: is the file for this board's chip?)" if v[0] == 3 else f" (code {v[0]})"))
    elif o.cmd == "log":
        end = time.monotonic() + (float(x[0]) if x else 1e9)
        while time.monotonic() < end:
            for _ in card.frames():
                pass
    elif x[0] == "watch":
        end = time.monotonic() + (float(x[1]) if len(x) > 1 else 1e9)
        while time.monotonic() < end:
            for f in card.frames():
                if f[4] == RE_WRITES:
                    print(" ".join(f"{w & 0xFFFFF:05X}={w >> 24:02X}" for (w,) in struct.iter_unpack("<I", f[5])))
    elif x[0] == "load":
        mfr, dev = (int(v, 16) for v in o.id.split(":"))
        crc = zlib.crc32(image)
        s = card.rom(1, RKIND[o.kind], o.auto | o.report << 1, o.sector, mfr, dev, len(image), crc)
        if not s["err"]:
            card.rom_write(image)
            s = card.rom(0)
            if s["crc"] != crc:
                sys.exit("the image arrived damaged")
        show_rom(s)
    elif x[0] == "arm":
        show_rom(card.rom(2, crc=card.rom(0)["crc"]))
    elif x[0] == "dump":
        s = card.rom(4, sector=12, size=int(x[2]) * 1024, timeout=20)
        if not s["err"]:
            d = card.rom_read(s["size"])
            if zlib.crc32(d) != s["crc"]:
                sys.exit("the copy arrived damaged, nothing written")
            open(x[1], "xb").write(d)                    # never over an existing file
        show_rom(s)
    elif x[0] == "read":
        s = card.rom(0)
        d = card.rom_read(s["size"])
        open(x[1], "xb").write(d)
        show_rom(s)
    else:
        show_rom(card.rom({"status": 0, "disarm": 3, "save": 5}[x[0]], timeout=30))


if __name__ == "__main__":
    main()
