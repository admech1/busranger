"""Shows the picture of the ISA card (rev 15.1, ET4000 gateware) in a window.

  python gfx_view.py [card address]          default 169.254.15.15; needs Python with numpy
  python gfx_view.py --save picture.ppm      waits for a whole picture, writes it and stops
Keys: F11 full screen, F12 saves the picture. Not tried with hardware yet."""
import argparse, socket, threading, time
import numpy as np
from gfx_draw import Mode, draw
from gfx_rx import Picture

SUBSCRIBE = b"ISA15SUB" + bytes(8)


def ppm(img):
    return b"P6 %d %d 255\n" % (img.shape[1], img.shape[0]) + img.tobytes()


class Link(threading.Thread):
    """Asks the card for the picture every 2 s (it stops 5 s after the last one) and takes in what arrives"""
    def __init__(self, ip, port):
        super().__init__(daemon=True)
        self.pic, self.to, self.last, self.stamp = Picture(), (ip, port), 0.0, 0
        self.s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 8 << 20)
        self.s.bind(("", 0))
        self.s.settimeout(0.5)

    def run(self):
        asked = 0.0
        while True:
            if time.monotonic() - asked > 2:
                asked = time.monotonic()
                try:
                    self.s.sendto(SUBSCRIBE, self.to)
                except OSError:
                    pass
            try:
                p, who = self.s.recvfrom(2048)
            except (TimeoutError, OSError):
                continue
            if who[0] == self.to[0] and self.pic.feed(p):
                self.last = time.monotonic()
                self.stamp += 1


def window(link):
    import tkinter as tk
    root = tk.Tk()
    root.title("ISA card picture")
    root.configure(bg="black")
    view = tk.Label(root, bg="black", borderwidth=0)
    view.pack(expand=True)
    state = {"full": False, "stamp": -1, "blink": None, "img": None}

    def full(_):
        state["full"] = not state["full"]
        root.attributes("-fullscreen", state["full"])

    def save(_):
        name = time.strftime("isa_card_%Y%m%d_%H%M%S.ppm")
        with open(name, "wb") as f:
            f.write(ppm(state["img"]))
        root.title("saved " + name)
    root.bind("<F11>", full)
    root.bind("<F12>", save)

    def tick():
        now = time.monotonic()
        blink = int(now * 3.75) % 2 == 0
        if link.stamp != state["stamp"] or blink != state["blink"]:
            state["stamp"], state["blink"] = link.stamp, blink
            img = state["img"] = draw(link.pic, blink=int(now * 1.9) % 2 == 0, cursor=blink)
            if state["full"]:
                z = min(root.winfo_screenwidth() // img.shape[1], root.winfo_screenheight() // img.shape[0])
                img = img.repeat(z, 0).repeat(z, 1) if z > 1 else img
            view.photo = tk.PhotoImage(data=ppm(img))
            view.configure(image=view.photo)
        p = link.pic
        alive = now - link.last < 2
        root.title(f"ISA card: {Mode(p.regs) if p.reg_blocks else 'waiting'}{'' if alive else ', no data from the card'}{f', {p.lost} datagrams lost' if p.lost else ''}")
        root.after(max(1, 16 - int((time.monotonic() - now) * 1000)), tick)
    tick()
    root.mainloop()


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("ip", nargs="?", default="169.254.15.15")
    a.add_argument("--port", type=int, default=5015)
    a.add_argument("--save", metavar="FILE")
    o = a.parse_args()
    link = Link(o.ip, o.port)
    link.start()
    if not o.save:
        return window(link)
    end = time.monotonic() + 10
    while not (link.pic.have.all() and link.pic.reg_blocks) and time.monotonic() < end:
        time.sleep(0.05)
    if not link.pic.reg_blocks:
        raise SystemExit("nothing received from the card in 10 s")
    with open(o.save, "wb") as f:
        f.write(ppm(np.ascontiguousarray(draw(link.pic))))
    print(o.save, Mode(link.pic.regs), f"{int(link.pic.have.sum())}/1024 blocks")


if __name__ == "__main__":
    main()
