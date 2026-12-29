BUSRANGER desktop app - Windows 10/11, 64-bit. Try it without any hardware: nothing to install.

1. Unzip the whole folder. Do not run the app from inside the zip.
2. Start atxovp.exe. It is not signed, so Windows SmartScreen may warn about an unknown publisher:
   More info > Run anyway.
3. Leave the box at the top left on "Simulated rig" and press Connect, then PC on (top right).
   The simulated PC starts: its screen in the middle, its POST codes on the right.

Arranging the window
- Tick what you want to see in the list on the left (Settings menu: put it on the right). "Side by side" shows everything that is ticked together,
  "Tabs" shows one at a time.
- Each panel has "Own window" (for a second monitor), a square (large for now) and a cross.
- Drag a panel's title onto another panel: they change places. Drag the gaps between panels: other sizes.
- "Choose a layout..." has ready-made sets, and saves your own. The app remembers how you left it.

Floppy disks
- New disk... makes an image, empty or filled with the files of a folder. Open image... opens an existing one.
- To make a disk that starts a PC: put FreeDOS's KERNEL.SYS and COMMAND.COM on it (from freedos.org, not included). The app
  adds the start code, for floppies and hard disks. An image of an MS-DOS disk that starts already stays as it is.
- Drag files into the list, or out of it to a folder on this computer.
- With the PC on, "Give drives to the PC": the simulated PC reads drive A. The lights at the bottom and the
  Floppy debug panel show it.

Not working yet
- Panels with "(later)" in the list, and parts marked "not working yet", only show where a feature will be: sound
  and the German texts.

Mouse
- Keyboard and mouse: tick the mouse, then click into the PC's picture. Mouse and keys then belong to the test PC until you
  press Right Ctrl. The test PC needs a mouse driver, as with any serial mouse. The simulated PC counts the movements but
  shows no pointer.
- The card is either a mouse or a serial port, not both at once.

Start-up
- "Start with this every time" keeps the present drives, mouse or serial port in the card. The app connects by itself and
  puts the last disks back in; both can be switched off there.

Serial ports
- Text the PC writes to its own ports is shown above. Below, the card is a serial port itself: text goes both ways, and
  PuTTY can use it. The simulated PC sends back what it gets.

BIOS tools and Video BIOS
- BIOS tools: open one BIOS file for its details and checksums, or two to see every difference. This is real, not
  simulated. "Read from the PC" with the simulated card reads a made-up chip, and only with the PC off.
- Stand-in BIOS: the card takes the place of the BIOS chip. In simulation it only stores the file.
- Video BIOS: a list of video BIOS files; pick one and load it into the card. The simulated card only stores it.

Hard disk
- Makes, opens and fills hard disk images. "Give it to the PC": the simulated PC reads it the next time it starts.
- While the PC uses the disk, its files can't be changed here. Switch the PC off first.

Things to try
- Simulator menu: over-current on a rail, or a BIOS that hangs after code 2A
- Reset: watch the simulated PC boot again
- Logic analyser and Fast capture. Fast capture: pick "Simulated card" as its source, then start

Good to know
- All measurements and the PC screen in simulation are made up. The simulated PC does not react to the keyboard, and
  its DOS listing is not the disk image's.
- No real card has run with this version yet.
- The POST code meanings in the simulation belong to the simulated BIOS. For a real card, the post-codes folder holds
  tables for Award, AMI and Phoenix BIOSes, plus beep codes including IBM; see post-codes\SOURCES.txt.
- Settings are in the registry under HKEY_CURRENT_USER\Software\ATX OVP, shared with older versions of the app, and
  a small database and your video BIOS files in %APPDATA%\ATX OVP. Delete both to remove every trace.
- Licences of the other software in this folder: see the licences folder.
