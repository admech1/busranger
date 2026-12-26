# ISA Sentinel desktop app

C++17 and Qt 6, for Windows and Linux. You can try it without any hardware.

## Try the demo

1. Start the app and leave Source on **Simulated rig**.
2. Press **Connect**, then **Power ON**. The simulated PC's text screen opens in its own window, marked SIMULATED.
3. Use the **Simulator** menu to inject faults. **Fast capture** has its own source, "Simulated card".

All measurements in the demo are made up. POST codes appear without their meanings until you add a CSV table in the Code library.

## Build it

You need CMake 3.16 or newer, Ninja, a C++17 compiler and Qt 6.5 or newer with the Qt Serial Port module. Qt PDF is optional.
Keep the `protocol` folder beside `app`. On Windows, use the MSVC build of Qt and a Visual Studio command prompt.

    cmake -S app -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build build

- Windows: run `windeployqt build\atxovp.exe` once, then start `build\atxovp.exe`
- Linux: `./build/atxovp`
