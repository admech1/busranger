# Bus Ranger

<p align="center"><img src="images/busranger-logo.png" alt="Bus Ranger" width="320"></p>

**This is an example of mission creep: this started out as a TL431 crowbar board with adjustable trimpots.**

| ISA Debug Card Rev 1 | ISA Debug Card Rev 2 |
|---|---|
| ![ISA Debug Card rev 1](images/isa-debug-card-rev1.jpg) | ![ISA Debug Card rev 2](images/isa-debug-card-rev2.jpg) |

| ISA Debug Card Rev 2 (rear) | ISA Debug Card Rev 21.5 (board, front) | ISA Debug Card Rev 21.5 (board, rear) |
|---|---|---|
| ![ISA Debug Card rev 2 rear](images/isa-debug-card-rev2-rear.jpg) | ![ISA Debug Card rev 21.5 — front of the bare board](images/isa-debug-card-rev21.5-front.png) | ![ISA Debug Card rev 21.5 — rear of the bare board](images/isa-debug-card-rev21.5-rear.png) |

| ISA Debug Card Rev 21.5 (3D view, front) | ISA Debug Card Rev 21.5 (3D view, rear) |
|---|---|
| ![ISA Debug Card rev 21.5 — 3D view of the front](images/isa-debug-card-rev21.5-front-3d.png) | ![ISA Debug Card rev 21.5 — 3D view of the rear](images/isa-debug-card-rev21.5-rear-3d.png) |

| ATX Sense Board Rev 1 | ATX Sense Board Rev 1 (rear) | ATX Sense Board Rev 15.4 (3D view) |
|---|---|---|
| ![ATX Sense board rev 1](images/atx-sense-rev1.jpg) | ![ATX Sense board rev 1 rear](images/atx-sense-rev1-rear.jpg) | ![ATX Sense board rev 15.4 — 3D view](images/atx-sense-rev15.4-3d.png) |

Open hardware for monitoring, driving and recovering vintage x86 PCs from the ISA slot, and for testing other ISA cards such as sound, graphics and I/O cards. The kit is the ISA Debug Card (rev 21.5), the ATX Sense board (rev 15.4), the keyboard module, the BIOS ROM adaptors and the floppy modules. The ISA Debug Card is a 6-layer ENIG PCB with filled and capped via-in-pad (POFV) for CSG324 BGA fanout.

The ISA Debug Card and the ATX Sense board each work on their own: use the card alone in an ISA PC, or the sense board alone with a 20-pin ATX or AT P8/P9 supply, or link them over Cat6 to share power data, time sync and control.

The rev 21.5 ISA card is now being made and has not been tested yet. The rev 15.4 sense board has not been built yet. Features are marked:

| Mark | Meaning |
|---|---|
| ✅ | Worked on real hardware (older rev 2.17 card, not yet repeated on rev 21.5). "(rev 2.17)" after a tick is a reminder that the newer card still needs its own check |
| 🧪 | Written and tested in simulation or on a PC |
| 🔌 | Wired on the board, no software yet |

Host software, desktop app 0.41.0 and the Python and DOS tools, is in [software/](software/). It is a work in progress. Ready-to-run Windows builds are in [Releases](https://github.com/admech1/busranger/releases/latest). See [software/README.md](software/README.md) for the full changelog and how to build it.

## Try the desktop app without hardware

Download the latest `BUSRANGER-app-*-windows-x64.zip` from [Releases](https://github.com/admech1/busranger/releases/latest) (or build 0.41.0 from [software/](software/)), unzip the whole folder and start `atxovp.exe`. Leave the box at the top left on "Simulated rig", press Connect, then PC on (top right).

The simulated PC boots into DOS: its text screen, POST codes with their meanings, the detected BIOS and the supply voltages are shown. Tick what you want to see in the list on the left (or type in the panel filter box). Panels can be side by side, in tabs or in their own windows. Floppy and hard disk images can be made from your own files or folders, BIOS files can be compared, and DOS test utilities are built in. Use the Simulator menu to inject faults, bus faults or faulty floppy drives.

This is a test version. Parts marked "(later)" or "not working yet" only show where a feature will be. All measurements and the PC screen are made up. It has not been used with a real rev 21.5 card, because the first ones are still being made.

Windows 10/11, 64-bit. The program is not signed, so Windows may ask you to confirm the first start. You can also [build it from the source](software/README.md#build-the-desktop-app), on Windows or Linux.

| Screen, POST codes, power and voltages (Simulated rig) | Screen, keyboard and mouse, floppy and hard disk |
|---|---|
| ![BUSRANGER app 0.41.0 main window](images/app-0.41.0-main-window.png) | ![BUSRANGER app with disks, keyboard and mouse](images/app-0.20.2-use-the-pc.png) |

| Logic analyser |
|---|
| ![BUSRANGER app logic analyser](images/app-0.20.2-logic-analyser.png) |

## Main chips

| Chip | Where | What it does |
|---|---|---|
| AMD/Xilinx Spartan-6 `XC6SLX25T-2CSG324C` | ISA card | FPGA wired to the ISA bus: captures it, answers as the emulated devices and acts as the graphics card |
| 2 × Raspberry Pi `RP2350B` | ISA card, on two WeAct RP2350B modules | One runs the card and talks to the desktop app over USB. The other emulates BIOS ROM chips and floppy drives |
| Realtek `RTL8211F-CG` | ISA card | Gigabit Ethernet: sends the graphics card's picture or the bus capture to a PC |
| Microchip `USB3320C-EZK` | ISA card | USB 2.0 High-Speed (480 Mbit/s): sends the bus capture to a PC |
| Lyontek `LY68L6400` | ISA card | 8 MB PSRAM: video memory and video BIOS of the graphics card |
| TI `PCM1808` and `PCM5100A` | ISA card | Stereo audio input and output |
| Espressif `ESP32-C3` | ISA card, on a SuperMini module | Wi-Fi, and the radio link to the keyboard module |
| ST `STM32G474CEU6` | ATX Sense board, on a plug-in WeAct module | Measures the supply rails, switches them and controls the protection |
| Espressif `ESP32-S3` | Keyboard module | Acts as the PC's keyboard, driven by radio from the ISA card |

## Capabilities

**Bus capture and analysis**
- ✅ Port 80h POST codes, live with their meanings and timestamps; ✅ (rev 2.17) side-by-side comparison of the last 8 boots, with the time spent on each code and differing codes highlighted; 🧪 two POST ports at once
- ✅ (rev 2.17) Logic analyser with address trigger, 8-bit ISA lines only: 8,192 changes per capture at 10 ns steps
- 🧪 Full 16-bit ISA logic analyser on a Spartan-6 XC6SLX25T: every I/O, memory, DMA and refresh cycle logged at 10 ns steps, with search, address triggers and VCD/CSV export
- 🧪 External trigger pins on rev 21.5, each a 2-pin header with ground beside the signal:
  - **Trigger In** (up to 5 V): an outside signal, such as an oscilloscope's trigger output, sets the trigger point. The capture stops a chosen number of bus cycles after it, so you see before and after
  - **Trigger Out** (3.3 V): a pulse on any POST code, one chosen POST code, an I/O address match or Trigger In, to start an oscilloscope or another analyser
  - **Probe** (up to 5 V): the level of one signal elsewhere on the motherboard, recorded beside the bus signals
- 🧪 Clock input on the 2x4 expansion header (up to 5 V): measures the frequency of an outside clock
- ✅ Bus health: clock speeds, cycle counts, IRQ and DMA activity
- 🧪 Find bus faults: one-button test that restarts the test PC and identifies stuck-low/high lines, shorted lines, missing clock, halted bus or bad memory reads
- ✅ Listens to what the PC sends to its own COM1–4 and to debug port E9h (listen-only)
- ✅ PC speaker beep codes, with length and pitch

**Active bus control**
- 🔌 16-bit ISA bus mastering: requests the bus via DRQ/DACK, asserts MASTER#, and drives the address, data and command lines itself (for example to test RAM directly)
- 🔌 Independent ISA interrupt and DMA request lines: each of IRQ3–7, 9, 10–12, 14, 15 and DRQ0–3, 5–7 is driven on its own from the Spartan-6 FPGA (`11 IRQ*_LVL` + `7 DRQ*_LVL`) straight into the `74LVC126` `A` inputs, push-pull or tri-stated, with single FPGA clock latency. `U_SR1`/`U_SR2` are the static output-enable mask of which lines the card owns, so the emulated floppy, serial mouse / UARTs, Sound Blaster DMA + IRQ, SCSI/IDE, and network/storage devices can run at the same time without bus contention
- 🧪 Raises IRQ3–7, 9–12, 14, 15 for the emulated serial port, and IRQ6 and DRQ2 for the emulated floppy controller; 🔌 IOCHCK# (NMI), 0WS#, REFRESH#, IOCS16#
- 🧪 Two-way COM port: an emulated 16550 at 3F8h/2F8h/3E8h/2E8h that the PC reads and writes like a real serial port, bridged to a window or TCP port on the host (needs the `card.py` script running on the host)
- 🧪 Option ROM serving (8 KB, D0000h by default)
- ✅ Presses the PC's reset button for automatic reset-and-check loops
- 🔌 Power button circuit for ATX PCs, with the case button still working; 🧪 short press (on or soft off), long press (6 s forced off) and automatic power-cycle loops through the ATX sense board

**BIOS ROM tools** (plug-in adaptors rev E6: DIP24, DIP28, DIP32, PLCC32; 2716 through 27C080 and 28F/29F/39SF flash; software covers 8–256 KB, so 2716, 2732, 27C040 and 27C080 are 🔌)
- ✅ Copies option and system ROMs off the bus while the PC boots (only ROMs whose data reaches the ISA slot)
- 🧪 Live BIOS ROM emulation that disables the real chip, 8–256 KB images, following flash write commands
- 🔌 Live snoop of the real chip through the ROM cable, seeing reads that never reach the ISA slot
- 🔌 Chip compatibility testing: access timing in ~5 ns steps, comparing an original chip with a replacement one after the other in the same PC (design figure, not measured)
- 🧪 Reads the chip through the cable with the PC off

**Hard drive emulation** (🔌 wired, no software yet)
- 🔌 16-bit IDE disk at 1F0h on IRQ14, from images on the host PC
- 🔌 8-bit XT-IDE style disk with its own option ROM for XT-class machines (should also be possible; not yet worked through)
- 🧪 Folder as hard disk in the desktop app (up to 504 MB): the test PC works on a copy so host files stay untouched, and files saved by the test PC land in a separate `<name> from test PC` folder beside yours

**Floppy** (floppy modules on the ROM cable)
- 🧪 Emulate: the card is drive A or B for the PC's own controller, 360 KB to 2.88 MB images (one image at a time; can't run together with BIOS emulation)
- 🧪 Floppy debug and tap/snoop: live indicator for every floppy cable line, waveform recording with trigger (PulseView / GTKWave export), and manual drive control
- 🧪 Automated floppy drive health test (index pulse, motor speed, track 0, stepping across the disk and back, write protect) without writing to the disk
- 🧪 Slot-side 82077 floppy controller at 3F0h/370h, two drives from images, 160 KB to 2.88 MB

**Video**
- ✅ Live text screen from an ISA video card, read off the bus (🧪 colour on rev 21.5)
- 🧪 Acts as the PC's graphics card: a Tseng ET4000AX look-alike with 1 MB in onboard PSRAM. Text 80x25/80x50, standard CGA/EGA/VGA modes and SVGA up to 1024x768 in 256 colours, sent over Gigabit Ethernet to a viewer on another PC. One video BIOS covers every CPU from the 8086/8088 up, 8-bit XT slots included. Every other graphics card must be removed. In simulation, DOS starts on an 8088, 8086, V20 and 486, and Doom runs on the 486. A 286 or 386 has not been tried as a whole PC, and neither has Windows
- 🧪 Debugging and graphics at the same time: one FPGA design does the debug functions, the emulated devices in the slot and the graphics card together. While the picture uses Ethernet, the bus capture goes over USB 2.0. The design meets timing for the rev 21.5 FPGA; separate debug and graphics designs are kept as a fallback
- 🧪 Stereo line input over Ethernet while the graphics card is off, or over USB 2.0 while the picture runs
- No VGA or HDMI connector; for VLB, PCI and AGP video, use an external capture dongle

**Sound card testing**
- 🧪 3.5 mm stereo line input into a 24-bit PCM1808 ADC, streamed to the PC and saved as WAV
- 🔌 3.5 mm stereo line output via a TI `PCM5100A` I²S DAC (up to 32-bit, 384 kHz, ground-referenced 2.1 Vrms line out), sharing `AUD_MCLK`/`AUD_BCK`/`AUD_LRCK` with the PCM1808 ADC and driven by `AUD_DIN` from the Spartan-6 FPGA; supports emulated ISA sound cards (AdLib / OPL2 / OPL3, Sound Blaster / SB16, PC speaker, Covox) and low-latency audio streaming over Gigabit Ethernet or USB
- ✅ DOS Sound Blaster 16 / ViBRA test (DSP, IRQ, DMA, loopback), tested on a CT4170; the loopback used that card's own input

**Power and protection on the card**
- ✅ Slot +5, +12, −5, −12 V; ✅ (rev 2.17) card 5 V, card 3.3 V and rear USB 5 V; 🧪 Cat6 feed and slot +5 V current (INA180)
- 🔌 Hardware circuits, not bench tested: slot +5 V over-voltage cut-off at about 5.5 V, and a 4.38 V monitor that switches the card's supply over when slot power is low
- Runs from the slot, the Cat6 cable or USB

**Host links**
- 🧪 Gigabit Ethernet (RTL8211F) and USB 2.0 High-Speed (USB3320C) capture streams
- ✅ Control USB for the desktop app and firmware updates
- ✅ ESP32-C3 radio: Wi-Fi scan and wireless keyboard data, plus one-place Network setup in the desktop app for Ethernet, Wi-Fi and Bluetooth
- 🧪 Local AI assistant bridge (MCP / `busranger-ai` CLI), off until enabled, with read-only access and E-STOP always available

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
- 🧪 Host app keyboard and mouse capture (Right Ctrl releases) piping the host keyboard to the test PC and host mouse as a Microsoft serial mouse into the emulated 16550 COM port
- 🧪 German UI language (`Settings -> Language -> Deutsch`) and German (QWERTZ) and US keyboard layouts for the test PC
- 🧪 Built-in Adaptors pinout viewer, Test software library with 6 DOS utilities (`software/tools/dos`), and simulated C64 SID chip tester & WAV comparison panel

## Related project

- [SID tester](https://github.com/admech1/sid-tester) — Commodore 64 SID sound chip (6581 and 8580) tester hardware design and Windows chip comparison app (SID-chip-compare.exe in [Releases](https://github.com/admech1/sid-tester/releases/latest))
