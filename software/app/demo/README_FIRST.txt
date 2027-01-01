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
- Test software (under Disk activity in the list) keeps DOS programs, drivers and images, and makes such disks from what
  you tick. Add KERNEL.SYS and COMMAND.COM there once.
- Drag files into the list, or out of it to a folder on this computer.
- With the PC on, "Give drives to the PC": the simulated PC reads drive A. The lights at the bottom and the
  Floppy debug panel show it.

Not working yet
- Panels with "(later)" in the list, and parts marked "not working yet", only show where a feature will be: sound.
- SID tester (C64 sound chips): works with the simulated card only. The tester board and the card's part for it are not ready.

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

Card BIOS menu
- The simulated PC starts with the card's own BIOS. Click into its picture and press X for the menu: arrows, Enter, and
  "Save and restart". The Card BIOS menu panel has the same settings, and buttons that work the menu from here.
- The card keeps up to 8 video BIOSes. Video BIOS panel: the list in the card at the top, the files on this computer below.

Documentation
- The Documentation menu has a place for each kind of document. They are empty until you import files (PDF, PNG, JPG,
  SVG, Markdown, text). The copies stay on this computer, in %APPDATA%\ATX OVP.

Floppy debug
- "Look at" chooses the lines: the card's own drives, a real drive moved by hand, listening between a PC and its drive, or the
  card as a drive. The last three need the floppy adaptors. The simulated card has a made-up drive with a disk in it:
  choose "A real drive, moved by hand", Take the drive, tick Select A and Motor A, then move the heads.
- "Erase this track..." switches the write gate on for one turn of the disk. On a real drive that destroys the track, so it asks.
- Not possible yet: reading the contents of a track from a real drive.

Deutsch
- Settings, Language, Deutsch, dann neu starten. Das Programm fragt, ob die Tastatur eine deutsche (QWERTZ) ist, und stellt sie
  nur nach einem Ja um. Unter "Tastatur und Maus" steht auch, welche Tastatur der Test-PC erwartet: Deutsch erst, wenn dort
  KEYB GR oder ein deutsches Windows laeuft.
- The German texts were written by an AI and not read by a German speaker yet.

Test a floppy drive
- In Floppy debug choose "A real drive, moved by hand", say which disk is in it, and press "Test this drive". After about
  10 seconds you get the results, the health of the drive and what to do about it. Nothing is written to the disk.
- Simulator menu, "Floppy drive on the cable": faulty drives to try it on.
- Not covered: head alignment, and whether disks read and write without errors.

Record the floppy lines over time
- In Floppy debug, take the drive (or listen). Below the lines, choose what starts the recording, for example "Step comes on" on
  any track, and press Record. Then move the drive. The red T is the trigger. Zoom with the mouse wheel, Save writes a VCD file.
- "Read and write data too" also records every pulse of the disk. "Record the ISA bus as well" starts the logic analyser with it.
- On a real card this needs the software 0.4 of the BIOS module and card software 0.1.33. Tried with the simulated card only.

Disk activity
- The lights A:, B: and Hard disk at the bottom right: hold the mouse over one for its numbers, click it for the Disk activity
  panel with read, written, speed, last place and errors.

Trigger pins in the logic analyser
- TRIG_IN, PROBE and TRIG_OUT are signals like all others, and the capture can start with them. Their levels and the clock
  input's frequency are shown above the picture. Preset "Trigger pins and I/O cycles" is a good start.
- With a rev 15 card or later the logic analyser needs the card's second USB port or Ethernet.

BIOS tools and Video BIOS
- BIOS tools: open one BIOS file for its details and checksums, or two to see every difference. This is real, not
  simulated. "Read from the PC" with the simulated card reads a made-up chip, and only with the PC off.
- Stand-in BIOS: the card takes the place of the BIOS chip. In simulation it only stores the file.
- Video BIOS: a list of video BIOS files; pick one and load it into the card. The simulated card only stores it.

Hard disk
- Makes, opens and fills hard disk images. "Give it to the PC": the simulated PC reads it the next time it starts.
- "Use a folder...": the test PC gets a folder of this computer as a hard disk (up to 504 MB). It works on a copy, so
  your files stay as they are. What it saves lands in a second folder next to yours, "<name> from test PC"; nothing is
  deleted there. Changes in your folder show on the test PC after its next start.
- While the PC uses the disk, its files can't be changed here. Switch the PC off first.

Things to try
- Simulator menu: over-current on a rail, or a BIOS that hangs after code 2A
- Reset: watch the simulated PC boot again
- Logic analyser and Fast capture. Fast capture: pick "Simulated card" as its source, then start

Good to know
- All measurements and the PC screen in simulation are made up. The simulated DOS does not react to the keyboard, and
  its listing is not the disk image's.
- No real card has run with this version yet.
- The POST code meanings in the simulation belong to the simulated BIOS. For a real card, the post-codes folder holds
  tables for Award, AMI and Phoenix BIOSes, plus beep codes including IBM; see post-codes\SOURCES.txt.
- Settings are in the registry under HKEY_CURRENT_USER\Software\ATX OVP, shared with older versions of the app, and
  a small database and your video BIOS files in %APPDATA%\ATX OVP. Delete both to remove every trace.
- Licences of the other software in this folder: see the licences folder.
