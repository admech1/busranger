# Bus Ranger host software

This is the desktop app and the host Python scripts for the Bus Ranger card. It is heavily a work in progress. Suggestions are welcome.

The desktop app is version 0.42.0. It is C++17 with Qt 6, and it builds on Windows and Linux. The scripts in `tools` are Python 3.

On Windows, you can download the latest ready-to-run build from [Releases](https://github.com/admech1/busranger/releases/latest). You can also build the app from the source here.

## Try it without the card

The app has a built-in demo called **Simulated rig**. It pretends to be an ISA card plus a sense board.

1. Start the app.
2. Leave the box at the top left on **Simulated rig** and press **Connect**.
3. Press **PC on** (top right).

Tick what you want to see in the list on the left: the simulated PC's text screen, POST codes, voltages, serial ports, floppy and hard disk images and more. The **Simulator** menu can inject an over-current on +12 V, +5 V or +3.3 V, or hang the simulated BIOS at POST code 2A. Parts marked "(later)" or "not working yet" only show where a feature will be.

New in 0.42.0:

- While the app is not connected, it looks for serial ports every 2 seconds and updates the port list by itself. Settings, "Connect again by itself when the card is plugged in again" (off at first, remembered) connects to the BUSRANGER card when it is plugged in again.
- Events: toggles ALARM, CMD, LINK, BIOS, SERIAL and OTHER above the event log show or hide each kind of event. The choice is remembered. Export and the diagnostic bundle always contain every event.
- File, "Save diagnostic bundle..." (Ctrl+Shift+B): saves the POST log (CSV), the events and a summary with the voltages and the power-up timing into one ZIP file.
- View: Dark theme (as before) or Light theme. The choice is remembered and used from the next start.
- Font sizes in the app's style are in points instead of pixels, so the text follows the screen scaling and the Windows text size.

New in 0.41.0:

- Sidebar panel filter: type in the filter box above the checkbox list (or press Ctrl+F) to narrow down the 30 panels without changing the checkbox sidebar layout.
- USB unplug handling: unplugging a connected card now disconnects cleanly, refreshes the port list and reports the disconnect instead of staying stuck in "Connected" state.
- Preserved settings: refreshing serial ports keeps the selected port, and the app remembers the last serial port, rail reading rate and alarm sound setting between sessions.
- Events panel toolbar: added Find, Copy, Export and Clear controls right above the event log.
- Export fixes: POST log CSV export now properly quotes descriptions containing commas, and both POST and Events exports report errors and confirm when saved.
- Toolbar and shortcuts: power buttons (PC on, PC off, Reset) disable while disconnected (E-STOP stays active), and added keyboard shortcuts (Ctrl+Shift+C, Ctrl+Shift+R, Ctrl+F, Ctrl+Shift+L, Ctrl+Shift+E, Ctrl+Q) with a Help > Keyboard shortcuts reference.

New in 0.40.0:

- A panel in its own window was black. It is drawn now.
- SID tester: Esc in the question about 12 V is E-STOP too and switches the SID off. The app also watches the voltage while the question waits. Opening another panel, or moving the page to its own window, no longer ends a running test. The mouse wheel no longer changes the marking or the switch setting while you scroll.

New in 0.39.0:

- SID tester: matched to the tester board rev 3.0, where the chip sits the other way round (notch on the left, pin 1 at the lower left). The page has a picture of it. Do not use app 0.38 or older with that board.

New in 0.38.0:

- SID tester: E-STOP also switches the SID off. The app switches off faster when the voltage is too low, and says which USB supply the tester board needs. The simulated chips have the right filter capacitors for their type.

New in 0.37.0:

- SID tester: matched to the tester board with a DIP switch for the supply and the filter. The page shows how the four levers belong for the chosen chip and asks how they are set, because the card cannot read them. It does not start with 12 V allowed unless you say that the chip is a 6581. Still for the simulated card only.

New in 0.36.0:

- SID tester: compare chips. Every chip plays the same 33 second list of sounds, the app says in plain words what differs, and you can switch between both while they play. Works now with WAV recordings and with backup files of [SID chip compare](https://github.com/admech1/sid-tester), where the list and the analysis come from. Six simulated demo chips are included. Before a recording the app asks which filter capacitors are fitted, because the card cannot read them.
- SID tester: before it switches on, the app looks for a backwards chip with a weak test voltage. It can miss one, so you still confirm pin 1. The limits are calculated, not tried on a real chip.
- Testing and recording a chip in the tester board still work with the simulated card only.
- The top bar no longer says "Not connected" when it is connected and the PC is off.

New in 0.35.0:

- SID tester: before it switches on, the app checks that the card is plugged into the tester board the right way round. The chip can't be checked without power, so you confirm its pin 1 yourself. Still for the simulated card only.

New in 0.34.0:

- SID tester: the app switches the chip's power on for the test and off after it, and checks with the card's meter that it is off. For the tester board with a supply switch. Still for the simulated card only.

New in 0.33.0:

- SID tester: warnings and test order for the simpler tester board. The chip has power as long as the board's USB plug is in, so the page says when to pull it. Still for the simulated card only.

New in 0.32.0:

- SID tester: a page for testing C64 sound chips (6581, 8580, 6582) in a tester board, with warnings about the 9 and 12 V supplies. It works with the simulated card only: the tester board is being designed, and the card's part for it is not written yet.
- The ticks in the feature list are drawn again when the window moves to a screen with another scaling.

New in 0.31.0:

- Find bus faults: one button restarts the test PC, watches the bus for some seconds and names what is wrong: a line held low or high, two lines that touch, a missing clock, a PC that stops, or wrong data from memory. The card only listens. Tested with a simulated card, not yet on a real motherboard.

New in 0.30.0:

- Test software: a place in the app for DOS programs, drivers and disk images. Tick what the test PC needs, and the app makes a floppy or a hard disk from it and puts it in.
- Six DOS programs come with it (source in `tools/dos`). BRDISK is new: it looks for the card's hard disk driver and reads from every disk. FreeDOS is not included. Add its KERNEL.SYS and COMMAND.COM once, and the disks start the PC by themselves.

New in 0.29.0:

- **Adaptors** menu: a picture of each adaptor board with the pinout of every connector, pin 1, the direction of the cables, and which BIOS chips fit. The right picture also comes up by itself the first time a feature needs that adaptor.

New in 0.28.0:

- **Floppy debug**, "A real drive, moved by hand", **Test this drive**: one button checks the index pulse, motor speed, track 0, stepping across the disk and back, and write protect. It ends with a health evaluation (good, worn or faulty), the reason and what to do about it. It never writes to the disk. It does not cover head alignment or whether disks read without errors. The **Simulator** menu has faulty drives to try it on.

New in 0.27.0:

- The test PC can save files on the hard disk made from your folder. New and changed files land in a second folder next to yours, "<name> from test PC", and your own files are never touched. The app never deletes anything there. If a file is in both folders, the test PC gets the one it saved.

New in 0.26.0:

- **Hard disk**, **Use a folder...**: a folder of your computer becomes a hard disk for the test PC, up to 504 MB. The test PC works on a copy, so nothing it does can change your files. When the folder changes, the app makes a new copy, and the test PC sees it after its next start.

New in 0.25.0:

- **German**: Settings, Language, Deutsch. The app asks whether your keyboard is a QWERTZ one and changes nothing without a yes. After changing texts, run `app/i18n/update.sh`.
- German and US keyboards for the test PC, under **Keyboard and mouse**.

New in 0.24.0:

- **Floppy debug** records all lines of the floppy cable over time. Start the recording on Index, Step, Track 0, Write gate or any other line, and save it for PulseView or GTKWave.
- **Disk activity**: lights and numbers for drives A and B and the hard disk.
- **Network**: one set-up box for Ethernet, Wi-Fi and Bluetooth.

New in 0.22.0:

- The simulated PC starts with the card's own BIOS. Press X in its picture for the menu. The **Card BIOS menu** panel has the same settings.
- **Floppy debug** has a light for every line of the floppy cable, and moves a real drive by hand (drive select, motor, side, density, heads). For now it needs the simulated card, or a card with the floppy adaptor.
- Trigger in, probe and trigger out are signals of the **Logic analyser**.
- **AI assistants**: Claude, Grok or another AI on the same computer can read the card and control the test PC. It is off until you switch it on. See `app/ai/BUSRANGER_FOR_AI.md`.
- **Documentation** menu with a place for your own files.
- Windows always open fully on a screen that is there.

For the fast capture demo, open **Fast capture** and pick **Simulated card**.

This version has been tested with the simulated card only, never with a real one.

POST code meanings are included. `app/post-codes-public` holds tables for Award, AMI and Phoenix POST codes, and beep codes including IBM, with the meanings written for this project (see its `SOURCES.txt`). The app shows each code's meaning and the BIOS it detected from the order of the codes. You can also load your own CSV in the code library.

## Build the desktop app

You need:

- CMake 3.16 or newer
- A C++17 compiler
- Qt 6.4 or newer, with the Qt Serial Port module. Qt PDF is optional.
- On Windows, the MSVC build of Qt, from a Visual Studio command prompt. Ninja is what the commands below use.

From this `software` folder:

```
cmake -S app -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Keep `app` and `protocol` next to each other. The app build uses `../protocol`.

Windows: run `windeployqt build\atxovp.exe` once, then start `build\atxovp.exe`.

Linux: start `./build/atxovp`.

## Python scripts

These are in `tools`. Most of them need a real card.

- `tools/rev15/card.py` controls the card. It needs pyserial, and a card.
- `tools/rev15/capture.py` receives the fast capture stream. `python tools/rev15/capture.py --file run.isa` can show a recording without a card, but no sample `.isa` recording is included here.
- `tools/rev15/isa15.py` decodes capture data. USB capture needs pyusb.
- `tools/et4000/gfx_view.py` is the ET4000 picture viewer. It needs numpy, and a card sending pictures.

## What is not here

Firmware, FPGA designs, board files and the private development notes are not in this folder. The licence is in the [LICENSE](../LICENSE) file.
