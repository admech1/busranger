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
