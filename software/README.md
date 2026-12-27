# ISA Sentinel host software

This is the desktop app and the host Python scripts for the ISA Sentinel card. It is heavily a work in progress. Suggestions are welcome.

The desktop app is version 0.12.1. It is C++17 with Qt 6, and it builds on Windows and Linux. The scripts in `tools` are Python 3.

On Windows, you can download the ready-to-run demo zip from [Releases](https://github.com/admech1/isa-sentinel/releases/latest). You can also build the app from the source here.

## Try it without the card

The app has a built-in demo called **Simulated rig**. It pretends to be an ISA card plus a sense board.

1. Start the app.
2. Leave Source on **Simulated rig** and press **Connect**.
3. Press **Power ON**.

You should see power on and off, live rail voltages and currents, POST codes, serial text, and a simulated PC text screen. The **Simulator** menu can inject an over-current on +12 V, +5 V or +3.3 V, or hang the simulated BIOS at POST code 2A.

For the fast capture demo, open **Fast capture** and pick **Simulated card**.

The demo does not include the ET4000 graphics viewer, or the things `card.py` does with a real card (the two-way COM port, floppy images and ROM serving).

POST code meanings are included. `app/post-codes-public` holds tables for Award, AMI and Phoenix POST codes, and beep codes including IBM, with the meanings written for this project (see its `SOURCES.txt`). The app shows each code's meaning and the BIOS it detected from the order of the codes. You can also load your own CSV in the code library.

## Build the desktop app

You need:

- CMake 3.16 or newer
- A C++17 compiler
- Qt 6.5 or newer, with the Qt Serial Port module. Qt PDF is optional.
- On Windows, the MSVC build of Qt, from a Visual Studio command prompt. Ninja is what the commands below use.

From this `software` folder:

```
cmake -S app -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Keep `app` and `protocol` next to each other. The app build uses `../protocol`.

Windows: run `windeployqt build\atxovp.exe` once, then start `build\atxovp.exe`.

Linux: start `./build/atxovp`.

`app/README.md` is an older note and still calls some finished features "Planned". Use this file for how to build and try the app.

## Python scripts

These are in `tools`. Most of them need a real card.

- `tools/rev15/card.py` controls the card. It needs pyserial, and a card.
- `tools/rev15/capture.py` receives the fast capture stream. `python tools/rev15/capture.py --file run.isa` can show a recording without a card, but no sample `.isa` recording is included here.
- `tools/rev15/isa15.py` decodes capture data. USB capture needs pyusb.
- `tools/et4000/gfx_view.py` is the ET4000 picture viewer. It needs numpy, and a card sending pictures.

## What is not here

Firmware, FPGA designs, and the private development notes are not in this folder. There is also no licence file yet, so this code is not offered under an open-source licence.
