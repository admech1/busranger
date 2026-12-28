# ISA Sentinel

**This is an example of mission creep: this started out as a TL431 crowbar board with adjustable trimpots.**

| ISA Debug Card Rev 1 | ISA Debug Card Rev 2 |
|---|---|
| ![ISA Debug Card rev 1](images/isa-debug-card-rev1.jpg) | ![ISA Debug Card rev 2](images/isa-debug-card-rev2.jpg) |

| ISA Debug Card Rev 2 (rear) | ISA Debug Card Rev 6.3 (USB SuperSpeed variant, 3D view) | ISA Debug Card Rev 18.3 (3D view) |
|---|---|---|
| ![ISA Debug Card rev 2 rear](images/isa-debug-card-rev2-rear.jpg) | ![ISA Debug Card rev 6.3 — USB SuperSpeed variant, 3D view](images/isa-debug-card-rev6.3-usb-superspeed-3d.png) | ![ISA Debug Card rev 18.3 — 3D view](images/isa-debug-card-rev18.3-3d.png) |

| ATX Sense Board Rev 1 | ATX Sense Board Rev 1 (rear) | ATX Sense Board Rev 15.4 (3D view) |
|---|---|---|
| ![ATX Sense board rev 1](images/atx-sense-rev1.jpg) | ![ATX Sense board rev 1 rear](images/atx-sense-rev1-rear.jpg) | ![ATX Sense board rev 15.4 — 3D view](images/atx-sense-rev15.4-3d.png) |

Open hardware for monitoring, driving and recovering vintage x86 PCs from the ISA slot, and for testing other ISA cards such as sound, graphics and I/O cards. The kit is the ISA Debug Card (rev 18.3), the ATX Sense board (rev 15.4), the keyboard module, the BIOS ROM adaptors and the floppy modules.

The ISA Debug Card and the ATX Sense board each work on their own: use the card alone in an ISA PC (8-bit functions only in an 8-bit slot), or the sense board alone with a 20-pin ATX or AT P8/P9 supply (AT motherboards need an adaptor cable), or link them over Cat6 to share power data, time sync and control.

None of these revisions has been built yet. Features are marked:

| Mark | Meaning |
|---|---|
| ✅ | Worked on real hardware (older rev 2.17 card, not yet repeated on rev 18.3) |
| 🧪 | Written and tested in simulation or on a PC |
| 🔌 | Wired on the board, no software yet |
| 📋 | Planned idea, nothing written yet |

Host software, desktop app 0.12.1 and the Python scripts, is in [software/](software/). It is a work in progress. A ready-to-run Windows demo is in [Releases](https://github.com/admech1/isa-sentinel/releases/latest). See [software/README.md](software/README.md) for how to build it.

## Try the desktop app without hardware

Download `ISA-Sentinel-demo-0.12.1-windows-x64.zip` from [Releases](https://github.com/admech1/isa-sentinel/releases/latest), unzip it and start `atxovp.exe`. Leave Source on "Simulated rig", press Connect, then Power ON.

You will see simulated supply rails, POST codes with their meanings, the detected BIOS and the text screen of a simulated PC as it boots into DOS. Use the Simulator menu to inject faults. All values and the PC screen are made up. This demo has not been used with a real rev 18.3 card, because none has been built yet.

Windows 10/11, 64-bit. The program is not signed, so Windows may ask you to confirm the first start. To build it yourself, on Windows or Linux, see [software/app/README.md](software/app/README.md).

| Demo main window (Simulated rig) | Simulated PC text screen |
|---|---|
| ![ISA Sentinel demo main window](images/demo-main-window.png) | ![Simulated PC text screen](images/demo-simulated-screen.png) |

| Logic analyser |
|---|
| ![ISA Sentinel logic analyser](images/logic-analyser.png) |

## Capabilities

**Bus capture and analysis**
- ✅ Port 80h POST codes, live with their meanings and timestamps; 🧪 side-by-side comparison of the last 8 boots, with the time spent on each code and differing codes highlighted; 🧪 two POST ports at once
- 🧪 Full 16-bit ISA logic analyser on a Spartan-6 XC6SLX25T: every I/O, memory, DMA and refresh cycle logged at 10 ns steps, with search, address triggers and VCD/CSV export (the 16-bit lines need three hand-soldered SN74LVTH245A chips)
- ✅ Bus health: clock speeds, cycle counts, IRQ and DMA activity
- ✅ Listens to what the PC sends to its own COM1–4 and to debug port E9h (listen-only)
- ✅ PC speaker beep codes, with length and pitch

**Active bus control**
- 🔌 16-bit ISA bus mastering: requests the bus via DRQ/DACK, asserts MASTER#, and drives the address, data and command lines itself (for example to test RAM directly)
- 🧪 Raises IRQ3–7, 9–12, 14, 15 for the emulated serial port, and IRQ6 and DRQ2 for the emulated floppy controller; 🔌 DRQ0, 1, 3, 5–7, IOCHCK# (NMI), 0WS#, REFRESH#, IOCS16#
- 📋 Planned for the next revision: each ISA interrupt line (IRQ3–7, 9, 10–12, 14, 15) and each DMA request line (DRQ0–3, 5–7) driven on its own, so emulated devices no longer have to share interrupt or DMA lines (see below)
- 🧪 Two-way COM port: an emulated 16550 at 3F8h/2F8h/3E8h/2E8h that the PC reads and writes like a real serial port, bridged to a window or TCP port on the host (needs the `card.py` script running on the host)
- 🧪 Option ROM serving (8 KB, D0000h by default)
- 📋 Planned: ISA network card emulation (such as NE2000), bridging the vintage PC onto the LAN over the card's Gigabit Ethernet or ESP32-C3 Wi-Fi
- ✅ Presses the PC's reset button for automatic reset-and-check loops
- 🔌 Power button circuit for ATX PCs, with the case button still working; 📋 short press (on or soft off), long press (forced off) and automatic power-cycle loops; 🧪 power-cycle loops through the ATX sense board

**BIOS ROM tools** (plug-in adaptors rev E6: DIP24, DIP28, DIP32, PLCC32; 2716 through 27C080 and 28F/29F/39SF flash; software covers 8–256 KB, so 2716, 2732, 27C040 and 27C080 are 🔌)
- ✅ Copies option and system ROMs off the bus while the PC boots (only ROMs whose data reaches the ISA slot)
- 🧪 Live BIOS ROM emulation that disables the real chip, 8–256 KB images, following flash write commands
- 🔌 Live snoop of the real chip through the ROM cable, seeing reads that never reach the ISA slot
- 🔌 Chip compatibility testing: access timing in ~5 ns steps, comparing an original chip with a replacement one after the other in the same PC (design figure, not measured)
- 🧪 Reads the chip through the cable with the PC off

**Hard drive emulation** (🔌 wired, no software yet)
- 🔌 16-bit IDE disk at 1F0h on IRQ14, from images on the host PC
- 🔌 8-bit XT-IDE style disk with its own option ROM for XT-class machines (should also be possible; not yet worked through)
- 📋 Planned: a folder in the desktop app that the test PC sees as a hard drive, so files can be dragged and dropped from the host PC straight onto the test PC's disk. A small DOS "disk changed" driver on the test PC makes DOS re-read the directory when files change; without the driver, the app updates the disk and resets the test PC, which works with any DOS. Needs the hard disk mode above first; no files may be open on that drive during a refresh, and the PC can't boot from the driver's drive

**Floppy** (floppy modules on the ROM cable)
- 🧪 Emulate: the card is drive A or B for the PC's own controller, 360 KB to 2.88 MB images (one image at a time; can't run together with BIOS emulation)
- 🔌 Tap/snoop: sits between a controller and drive and records the floppy bus
- 🔌 Controller: drives a real floppy drive from the card, for reading or imaging disks and testing drives
- 🧪 Slot-side 82077 floppy controller at 3F0h/370h, two drives from images, 160 KB to 2.88 MB

**Video**
- ✅ Live text screen from an ISA video card, read off the bus (🧪 colour on rev 18)
- 🧪 Acts as the PC's graphics card: a Tseng ET4000AX look-alike with 1 MB in onboard PSRAM. Text 80x25/80x50, standard CGA/EGA/VGA modes and SVGA up to 1024x768 in 256 colours, sent over Gigabit Ethernet to a viewer on another PC. Its video BIOS needs a 486 or later, every other graphics card must be removed, and the debug functions are off while it runs. DOS and Doom have run on an emulated PC; Windows hasn't been tried
- 📋 Planned: selectable FPGA session profiles, pre-built and timing-checked, loaded on demand by the app, which resets the test PC and greys out features not in the active design: Full debug (everything in the debug design, with a real video card), Video + debug (basic graphics, POST codes, basic capture, keyboard and mouse) and Full graphics (ET4000AX up to 1024x768, keyboard and mouse). Changing session type restarts the test PC; no board change needed
- No VGA or HDMI connector; for VLB, PCI and AGP video, use an external capture dongle

**Sound card testing**
- 🧪 3.5 mm stereo line input into a 24-bit PCM1808 ADC, streamed to the PC and saved as WAV
- 📋 Planned for the next revision: 3.5 mm stereo line output from a PCM5100A DAC (see below)
- ✅ DOS Sound Blaster 16 / ViBRA test (DSP, IRQ, DMA, loopback), tested on a CT4170; the loopback used that card's own input

**Power and protection on the card**
- ✅ Slot +5, +12, −5, −12 V; 🧪 card 5 V and 3.3 V, Cat6 feed, USB 5 V and slot +5 V current (INA180)
- 🔌 Hardware circuits, not bench tested: slot +5 V over-voltage cut-off at about 5.5 V, and a 4.38 V monitor that switches the card's supply over when slot power is low
- Runs from the slot, the Cat6 cable or USB

**Host links**
- 🧪 Gigabit Ethernet (RTL8211F) and USB 2.0 High-Speed (USB3320C) capture streams
- ✅ Control USB for the desktop app and firmware updates
- ✅ ESP32-C3 radio: Wi-Fi scan and wireless keyboard data; 📋 BLE
- 📋 Planned: full card control over local Wi-Fi or Gigabit Ethernet LAN, so USB isn't required

**ATX Sense board rev 15.4** (🧪 firmware tested in simulation)
- Sits between the PSU (20-pin ATX or AT P8/P9) and the motherboard, on an STM32G474
- Measures +12, +5, +3.3, −12 V and 5VSB, and its own −5 V output (made on the board from −12 V), and current on +12, +5, +3.3, −12 V and 5VSB
- Switches +12, +5, +3.3 and −12 V on and off (−5 V follows −12 V; 5VSB is automatic), with PS_ON and power-good control
- Hardware over-voltage and over-current trips on +12, +5 and +3.3 V, adjustable from the app: over-voltage 12–13.2 V, 5–5.75 V and 3.3–3.63 V; over-current 0.5–9 A (+12 V), 0.5–14 A (+5 V) and 0.5–15 A (+3.3 V). The +12 V over-current limit is 7 A with AT supplies; trip settings return to defaults at every restart
- Estimated response times (calculated, not measured): +12 V over-voltage or over-current 15–30 µs; +5 and +3.3 V over-voltage or over-current 5–15 µs; crowbar firing once armed 1–2 ms; 5VSB over-voltage cut 2–3 ms; −12 and −5 V over-voltage about 5 ms; ISA card 5 V feed about 10 ms (2–3 ms to detect, then about 7 ms to switch)
- Under-voltage: +12, +5 and +3.3 V must be within 10 % at power-up or everything switches off. While running, the board switches off if +5 V falls below 4.0 V for about 0.1 s, and cuts 5VSB in the same way. Other rails only raise an alarm in the app, with adjustable limits
- Crowbars on +12, +5 and +3.3 V, armed from the app; fuses on +12, +5, +3.3 V, 5VSB and −12 V
- Manual bring-up of rails one at a time from the app, as well as a programmable power-up sequence of up to 16 steps with time and current limits. Starting rails without +5 V needs ARM in the app, and they switch off after 10 seconds
- Ripple and 1 A load-pulse supply tests, emergency-off input, 95 °C cut-off and watchdog
- Cat6 link to the debug card: 2 Mbaud data, time sync, USB and 5 V (not Ethernet)

**Keyboard module (v7f2)**
- ESP32-S3 module in the PC's keyboard port; 🔌 passthrough for the real keyboard
- ✅ XT (set 1) and AT/PS/2 (set 2) scan codes over the wireless link, tested with a stand-in ESP32-C3; 🔌 typing into the test PC from the host, or from a USB or BLE keyboard, so one keyboard can serve both the host and the PC under test. No mouse port on the module itself
- 📋 Planned: host app capture window (with a release hotkey) that pipes the host keyboard through the keyboard module and the host mouse over USB as a Microsoft serial mouse into the card's emulated 16550 COM port, so one keyboard and mouse can drive both the host and the PC under test
- 📋 Planned: German (QWERTZ) keyboard layout and German UI language in the host app (for Necroware and CPU Galaxy)

## Planned for the next ISA Debug Card revision

Decided on 28 December 2026. These changes are not in rev 18.6 or any earlier revision, and no new revision has been drawn yet.

**Stereo audio output (PCM5100A)**
- 📋 3.5 mm stereo line output from a TI PCM5100A I²S DAC (up to 32-bit, 384 kHz), giving a ground-referenced 2.1 Vrms line output, driven by the Spartan-6 FPGA
- The DAC shares the I²S clocks `AUD_MCLK`, `AUD_BCK` and `AUD_LRCK` with the existing PCM1808 ADC. One of the spare FPGA pins drives the DAC's data input (`AUD_DIN`)
- 📋 Intended uses: hardware-synthesised or emulated ISA sound cards (AdLib / OPL2 / OPL3, Sound Blaster / SB16, PC speaker, Covox and similar), and low-latency audio streamed to and from the host PC over Gigabit Ethernet or USB, alongside the PCM1808 24-bit stereo capture input

**Independent interrupt and DMA request lines**
- On rev 18.3 to 18.6 the interrupt and DMA request outputs are set through the `U_SR1`/`U_SR2` shift registers, and lines share output levels, so two emulated devices can clash. For example, a serial mouse on the emulated COM1/COM2 port can't normally run together with the emulated floppy controller
- 📋 Planned fix: 16 of the 19 spare user I/O pins on `U_FPGA` go straight to the `A` inputs of the `74LVC126` buffers: 11 `IRQ*_LVL` lines and 5 extra `DRQ*_LVL` lines, reusing `DRQ_LVL8` and `DRQ_LVL16` for the other two DRQs. All 11 IRQs (IRQ3–7, 9, 10–12, 14, 15) and all 7 DRQs (DRQ0–3, 5–7) are then driven independently, each push-pull or tri-stated
- `U_SR1`/`U_SR2` stay, but only as the static mask of which IRQs and DRQs this card owns (the buffer output enables)
- An interrupt change then takes one FPGA clock cycle instead of a 16-bit shift register update
- This lets the emulated floppy, serial mouse / UARTs, Sound Blaster DMA and IRQ, SCSI/IDE, and network or storage devices run at the same time without bus contention
- Of the 3 spare FPGA pins left, 1 is used for `AUD_DIN`, leaving 2 spare

**6-layer PCB**
- 📋 The next revision is planned as a 6-layer board with ENIG finish and filled and capped via-in-pad (POFV), for clean fanout of the CSG324 BGA FPGA

## Related project

- [SID tester](https://github.com/admech1/sid-tester) — Commodore 64 SID sound chip (6581 and 8580) tester hardware design and Windows chip comparison app (SID-chip-compare.exe in [Releases](https://github.com/admech1/sid-tester/releases/latest))
