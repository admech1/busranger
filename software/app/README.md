# Bus Ranger desktop app

C++17 and Qt 6, for Windows and Linux. You can try it without any hardware.

## Try the demo

1. Start the app and leave the box at the top left on **Simulated rig**.
2. Press **Connect**, then **PC on** (top right). Tick what you want to see in the list on the left. The simulated PC's screen is marked SIMULATED.
3. Use the **Simulator** menu to inject faults. **Fast capture** has its own source, "Simulated card".

All measurements in the demo are made up. The POST code meanings belong to the simulated BIOS. For real BIOSes, `post-codes-public` holds tables for Award, AMI and Phoenix, plus beep codes including IBM (see its `SOURCES.txt`). Copy that folder next to the program and name it `post-codes`, or add your own CSV in the Code library.

## Build it

You need CMake 3.16 or newer, Ninja, a C++17 compiler and Qt 6.4 or newer with the Qt Serial Port module. Qt PDF is optional.
Keep the `protocol` folder beside `app`. On Windows, use the MSVC build of Qt and a Visual Studio command prompt.

    cmake -S app -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build build

- Windows: run `windeployqt build\atxovp.exe` once, then start `build\atxovp.exe`
- Linux: `./build/atxovp`

## AI assistants
Claude, Grok or any other AI on the same computer can read the card and control the test PC. It is off until you switch it on.

1. Open the panel **AI assistants** and tick "Let AI assistants connect to this app".
2. Choose your assistant there, press Copy, and run or paste the text where the panel says.
3. Ask the assistant something, such as "switch the PC on and tell me where it stops".

Reading and the E-STOP always work. For power, reset, keys and disks the app asks you first, unless you allow them in the panel. "On without asking for" has a time limit
and ends early with an E-STOP or a fault. ARM, trip limits, single voltages, alarms and firmware are never open to an AI.

What an AI is told about the card, and how far each reading can be trusted: [ai/BUSRANGER_FOR_AI.md](ai/BUSRANGER_FOR_AI.md). Without MCP: `busranger-ai describe`,
`busranger-ai tools`, `busranger-ai get_status`. For a chat website: "Copy report for a chat". Test: `python3 tests/test_ai.py BUILD_FOLDER`.
