ISA Sentinel desktop app - demo for Windows 10/11, 64-bit

No hardware and no installation needed.

1. Unzip the whole folder. Do not run the app from inside the zip.
2. Start atxovp.exe. It is not signed, so Windows SmartScreen may warn about an unknown publisher:
   More info > Run anyway.
3. Leave Source on "Simulated rig" and press Connect.
4. Press Power ON. The rails come up, the simulated PC starts, and its screen opens in its own window:
   BIOS page, memory count, then DOS. (The Screen button brings it back.)

Things to try
- Simulator menu: over-current on a rail, or a BIOS that hangs after code 2A
- Warm reset PC: watch the simulated PC boot again on its screen
- Logic analyser
- Fast capture: pick "Simulated card" as its source, then start
- Trip points: with the PC off, tick "Keep these trip points after a restart" and press Send to board

Good to know
- All measurements and the PC screen in the demo are made up; the screen window says SIMULATED.
  Only text screens are shown, no graphics. None of the current boards has been built yet.
- The POST codes appear without their meanings. Add your own CSV table in the Code library.
- The app keeps settings in the registry under HKEY_CURRENT_USER\Software\ATX OVP and a small database in
  %APPDATA%\ATX OVP. Delete both to remove every trace.
- Licences of the other software in this folder: see the licences folder.
