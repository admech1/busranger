# ATX OVP wire protocol - v1 DRAFT (2026-11-10)

One protocol for every link: host USB <-> RP2350B, host USB <-> G474, RP2350B UART0 <-> G474 USART3 (Cat6),
RP2350B UART1 <-> C3 radio. All multi-byte fields little-endian. Code: `protocol/include/atxovp_proto.h`.

## 1. Framing
```
raw frame:  ver_flags u8 | src u8 | dst u8 | seq u8 | type u16 | len u16 | payload[len] | crc16 u16
on the wire: COBS(raw frame) followed by 0x00
```
- `ver_flags`: high nibble = protocol version (1); low nibble flags: bit0 `ACK_REQ`, bit1 `RESPONSE`, bit2 `ERROR`.
- `crc16`: CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF, no reflect, no xorout) over header + payload.
- Max payload 1024 bytes (all links). Bad CRC / bad length => frame dropped silently, counter incremented.
- USB: each board is a composite device: interface 0 = vendor bulk (protocol frames, WinUSB/MS OS 2.0 descriptors so
  Windows needs no driver; libusb on Linux), interface 1 = CDC-ACM text console (debug/log, human readable).
- UART (Cat6): 2 Mbaud 8N1, no flow control **(to check on hardware; fall back to 1 Mbaud)**.

## 2. Nodes and routing
| id | node |
|----|------|
| 0x00 | HOST (desktop app) |
| 0x01 | ISA (RP2350B) |
| 0x02 | SENSE (G474) |
| 0x03 | RADIO (ESP32-C3 SuperMini on J_C3, fw-radio) |
| 0x05 | BIOS (rev 15: BIOS ROM emulator, second RP2350B, fw-rom) |
| 0x0F | BROADCAST |

- A node that receives a frame for another node forwards it unchanged toward that node
  (RP: USB <-> UART0 <-> SENSE, UART1 <-> RADIO; G474: USB <-> USART3 <-> ISA).
- The host keeps a route per node: direct USB if that board is plugged in, else via the partner board.
  So one USB cable works (relay, ~150 kB/s over the Cat6 UART) and two cables give full rate to each board.
- `seq` is per sender; responses echo the request's `seq`.

## 3. Identity and pairing
- `DEVICE_INFO` carries the node's unique ID (RP2350 64-bit chip ID / STM32 96-bit UID), hardware and firmware
  versions, capabilities, and the partner's unique ID learned over the Cat6 link (0 if no partner).
  ISA `hw_rev`: 217 = Rev 2.17, 5 = Rev 5.x (software-defined, no straps; value TO CHECK). The app shows ISA values >= 100 as
  "Rev X.YY" and smaller ones as "Rev N".
- The host groups devices whose partner IDs point at each other into one **rig**. Several rigs per PC are allowed.

## 4. Time
- Every node keeps a free-running 64-bit microsecond counter (`ts_us`) from its own boot. All events carry it.
- SENSE is the time master: it drives a 1 Hz edge on CAT6_SYNC (PB9 -> RJ45 pin 7 -> RP GP24), then sends
  `SYNC_MARK {pulse_index, sense_ts_us}` to ISA and HOST. ISA timestamps the edge in hardware and sends
  `SYNC_EDGE {pulse_index, isa_ts_us}` to HOST.
- The host fits isa_ts -> sense_ts (offset + drift, rolling linear fit), so all data lands on one timeline.
  Expected residual < 1 us with crystal-grade clocks at 1 Hz.

## 5. Message types (v1)
`type` high byte = group. Payload structs are in the header; "TBD" ones are reserved, defined when implemented.

| type | name | dir | notes |
|------|------|-----|-------|
| 0x0001 | PING / PONG (RESPONSE flag) | any | payload echoed |
| 0x0002 | DEVICE_INFO_REQ / DEVICE_INFO | host->node / node->host | see struct |
| 0x0003 | LOG_TEXT | node->host | level + UTF-8 text |
| 0x0004 | ACK / NAK | any | status code for an `ACK_REQ` frame |
| 0x0005 | CONFIG_GET / CONFIG_SET | host->node | key (u16) + value bytes; persisted in flash |
| 0x0006 | REBOOT | host->node | 0 = normal, 1 = bootloader (RP BOOTSEL / G474 system DFU) |
| 0x0010 | SYNC_MARK | SENSE->all | pulse_index u32, ts_us u64 |
| 0x0011 | SYNC_EDGE | ISA->host | pulse_index u32, ts_us u64 |
| 0x0020-0x0023 | FW_UPDATE begin/chunk/end/status | host->node | RP firmware, G474 firmware, FPGA bitstream slots A/B (target 1), video BIOS of the graphics design (target 2, reserved[0] = place 0-7) |
| 0x0100 | POST_CODE | ISA->host | ts, port, value (port configurable list, default 0x80) |
| 0x0101 | BUS_VITALS | ISA->host | 10 Hz: CLK/OSC Hz, cycle counts per type, refresh, DMA, IRQ/DRQ activity, RESET, IOCHRDY waits |
| 0x0102 | RESET_EDGE | ISA->host | slot RESET asserted/released with ts |
| 0x0103 | BEEP_EVENT | ISA->host | speaker on/off edges + measured tone Hz |
| 0x0104 | EXEC_TRACE | ISA->host | XT mode: batched memory-read addresses (20-bit) = where the CPU is fetching |
| 0x0105 | IO_MAP | ISA->host | per-port access counters (on request) |
| 0x0116 | IO_WATCH_CFG | host->ISA | aop_io_watch_cfg_t: 4 I/O port matchers (addr, mask, r/w), POST ports, ROM snoop window/on/clear (monitor v8) |
| 0x0117 | IO_WATCH | ISA->host | aop_io_watch_t: one matching I/O cycle (CMOS 70h/71h, LPT, KBC writes...) |
| 0x0118 | ROM_DATA | ISA->host | aop_rom_hdr_t + count x {addr lo, addr hi, data}: first read of each address in the ROM window |
| 0x0119 | SCREEN_CFG | host->ISA | aop_screen_cfg_t: send on, send all again, clear, window B8000 / B0000 (monitor v10) |
| 0x011A | SCREEN_DATA | ISA->host | aop_screen_hdr_t + count x aop_screen_group_t: changed bytes of the text video memory |
| 0x011B | SCREEN_REGS | ISA->host | aop_screen_regs_t: CRT controller registers (size, start, cursor), text / graphics |
| 0x011C | STREAM_CFG | host->ISA | rev 15: aop_stream_cfg_t, sources, destinations, cycle kinds, line mask, IP; empty = only ask |
| 0x011D | STREAM_STATUS | ISA->host | rev 15: aop_stream_status_t, answer to STREAM_CFG |
| 0x011E | GFX_CMD | host->ISA | rev 15.1 graphics design: aop_gfx_cmd_t, status / on / off |
| 0x011F | GFX_STATUS | ISA->host | rev 15.1: aop_gfx_status_t, answer to GFX_CMD |
| 0x0120 | SLOT_CFG | host->ISA | rev 15 debug design from version 4: aop_slot_cfg_t, the card as serial port / floppy controller / ROM in the slot; empty = only ask |
| 0x0121 | SLOT_STATUS | ISA->host | aop_slot_status_t, answer to SLOT_CFG, SLOT_ROM and DISK_MOUNT |
| 0x0122 | SLOT_ROM | host->ISA | offset u16 + bytes of an option ROM up to 8 KB; used from the next SLOT_CFG on |
| 0x0123 | SLOT_COM | host<->ISA | aop_slot_com_t (room) + serial bytes. The card answers every host frame; the next one waits for that answer |
| 0x0124 | DISK_MOUNT | host->ISA | aop_disk_mount_t: disk in or out of drive 0 / 1 of the floppy controller |
| 0x0125 | DISK_READ | ISA->host | aop_disk_read_t: sectors wanted; repeated every 300 ms, given up after 1.5 s |
| 0x0126 | DISK_DATA | host->ISA | aop_disk_data_t + 512 bytes, one frame per sector |
| 0x0127 | DISK_WRITE | ISA->host | aop_disk_data_t + 512 bytes written by the PC |
| 0x0128 | DISK_DONE | host->ISA | aop_disk_data_t: the sector is stored, or not |
| 0x012B | HDD_MOUNT | host->ISA | aop_hdd_mount_t: image of the hard disk in or out; empty = only ask |
| 0x012C | HDD_STATUS | ISA->host | aop_hdd_status_t, answer to HDD_MOUNT |
| 0x012D | HDD_READ | ISA->host | aop_hdd_read_t: up to 64 sectors wanted; repeated every 300 ms, given up after 1.5 s |
| 0x012E | HDD_DATA | host->ISA | aop_hdd_data_t + 512 bytes, one frame per sector |
| 0x012F | HDD_WRITE | ISA->host | aop_hdd_data_t + 512 bytes written by the PC |
| 0x0130 | HDD_DONE | host->ISA | aop_hdd_data_t: the sector is stored, or not |
| 0x0131 | MOUSE | host->ISA | aop_mouse_t: movement and buttons for the serial mouse; no answer |
| 0x0132 | SLOT_SAVE | host->ISA | u8: 1 = switch the present SLOT_CFG on with every start of the card, 0 = no longer |
| 0x0133 | VBIOS_CMD | host->ISA | fw-isa 0.1.30: aop_vbios_cmd_t, the up to 8 video BIOSes kept in the card: list, name, delete, choose; empty = only ask |
| 0x0134 | VBIOS_LIST | ISA->host | aop_vbios_list_t, answer to VBIOS_CMD |
| 0x0135 | MENU_KEY | host->ISA | u8: a key for the card BIOS's menu ('X' opens it, 1-4 arrows, 5 Enter, 6 Esc); no answer |
| 0x0136 | MENU_CFG | host->ISA | fw-isa 0.1.31: aop_menu_cfg_t, start order, place of the card's disk, start-up screens; empty = only ask |
| 0x0137 | MENU_STATUS | ISA->host | aop_menu_status_t, answer to MENU_CFG |
| 0x0140 | NET_CFG | host->ISA | fw-isa 0.1.32: aop_net_cfg_t, the card's Ethernet address by DHCP or fixed (kept); empty = only ask |
| 0x0141 | NET_STATUS | ISA->host | aop_net_status_t, answer to NET_CFG and by itself on changes: what is in use, who gave it, cable, Wi-Fi address |
| 0x0129 | TRIG_CFG | host->ISA | fw-isa 0.1.27: aop_trig_cfg_t, trigger out sources (POST code, I/O matcher, trigger in), pulse length, test pulse, clock reports; empty = only ask |
| 0x012A | TRIG_STATUS | ISA->host | aop_trig_status_t: levels of trigger in, probe and trigger out, measured clock |
| 0x0106 | SLOT_RAILS | ISA->host | RP ADC: +5, +12, -5, -12, card 5 V, 3V3, 5VSB, rear USB VBUS (not the WeAct module USB) in mV |
| 0x0107 | FPGA_STATUS | ISA->host/SENSE | config state, bitstream slot/version, X16 present |
| 0x0110-0x0113 | CAPTURE arm/status/data/abort | host<->ISA | triggered bus capture into RP RAM (SRAM or PSRAM) |
| 0x0115 | SERIAL_DATA | ISA->host | R57 serial snoop: chars written to COM1-4 THR (DLAB 0) or debug port E9, batched per port, first-char timestamp |
| 0x0200 | RAIL_SAMPLES | SENSE->host | streamed V/I per rail (decimated, rate configurable) |
| 0x0201 | POWER_STATE | SENSE->host | state machine state, PSU type (AT/ATX), FET/PG/PS_ON/card-feed states |
| 0x0202 | TRIP_EVENT | SENSE->host | cause (COMP/AWD/E-OFF/crowbar), rail, value, ts |
| 0x0203 | SNAPSHOT_DATA | SENSE->host | frozen pre-trip waveform, chunked |
| 0x0204 | POWERUP_TIMING | SENSE->host | per-rail rise start/10%/90%/done, PSU PG, PG release, ts |
| 0x0205 | RIPPLE_RESULT | SENSE->host | per rail p-p, RMS, dominant frequency |
| 0x0206 | POWER_CMD | host->SENSE | ON / OFF / SAFE_FIRST_POWERUP / CYCLE |
| 0x0207 | ESTOP | host->SENSE | immediate break, highest priority, no ACK wait |
| 0x0208 | THRESHOLDS_GET / SET | host<->SENSE | comparator trip points in pin mV (all zero = read back). Optional 2 more bytes (`aop_thresholds2_t`, fw-sense 0.5.3): keep them after a restart, forget them, and the state of that option |
| 0x0209 | EVENT_LOG_READ | host<->SENSE | flash event log pages |
| 0x020B | SENSE_STATUS | SENSE->host | 1 Hz: Rev A parts fitted (expander, flash), rev ID, ARM switch, NTC temperatures, INA180 zero offsets, card feed voltage, last PG hold time and why it was released |
| 0x020C | CROWBAR_CFG | host<->SENSE | R46 crowbar trip points (PC-side mV, +12/+5/+3.3), per-rail arm mask, default disarmed |
| 0x020D | CALIBRATION | host<->SENSE | R49 per-channel gain (ppm) / offset, write / save to flash / restore defaults |
| 0x020E | RIPPLE_CMD | host->SENSE | R53 burst capture of one rail tap; answer RIPPLE_RESULT (0x0205) + RIPPLE_DATA (0x020F) blocks |
| 0x0210 | SEQUENCE | host->SENSE | R2 programmed rail bring-up (<= 16 steps: rails on with regulation/inrush check, rails off, wait, release / hold PG, wait for ISA_READY); validated in firmware |
| 0x0211 | SEQUENCE_STATUS | SENSE->host | step, running / completed / aborted / refused, reason and value |
| 0x0212 | LOAD_TEST_CMD | host->SENSE | rev 15: pulsed PSU load test, rail mask + ARMED flag; needs the ARM switch closed and the PC off |
| 0x0213 | LOAD_TEST_RESULT | SENSE->host | per rail: status, volts before / lowest under load, calculated load current and source resistance, 1 ms samples |
| 0x0214 | TEMP_SENSORS | SENSE->host | fw-sense 0.6.0: every DS18B20 found on the 1-Wire header (ID, 0.1 C, lost / over limit), bus status, limits in use. After each round, or on an empty request |
| 0x0215 | TEMP_LIMITS | host<->SENSE | fw-sense 0.6.0: over-temperature shutdown limits for the board's own sensors and the DS18B20s; kept over a restart. 0.6.1: option to switch off when a DS18B20 stops answering |
| 0x0300 | ISA_READY ("FPGA running") | ISA->SENSE (+host) | `aop_isa_ready_t`. Sent when slot +5 V is sensed and the FPGA is configured (ready 1), on failure (ready 0 + code) and when slot 5 V goes (ready 0, FPGA cleared). Releases the PG hold (with the 100 ms rule). Decision 29. |
| 0x0301 | ISA_RESET_REQ | host/ISA->ISA | pulse RST_PULL (GP7) for N ms |
| 0x0303 | ISA_PWR_BTN | host->ISA | fw-isa 0.1.27: aop_isa_pwr_btn_t, press the PC's power button for 50 to 10000 ms (0 = let go). The card lets go by itself |
| 0x0304 | ISA_PWR_STATUS | ISA->host | aop_isa_pwr_status_t: pressed or not, or why it was refused; sent again when the button is let go |
| 0x0302 | LINK_HEARTBEAT | ISA<->SENSE | 10 Hz; drives the RJ45 link LED (GP1); loss logged |
| 0x0500 | WIFI_SCAN | host->RADIO | aop_wifi_scan_t (empty = defaults): start one Wi-Fi scan |
| 0x0501 | WIFI_AP | RADIO->host | aop_wifi_ap_t: one network (RSSI, channel, auth, BSSID, SSID) |
| 0x0502 | WIFI_SCAN_DONE | RADIO->host | status (ok / failed / busy), count, ms |
| 0x0503 | WIFI_STATUS | host<->RADIO | empty request; answer aop_wifi_status_t (off / scanning / keyboard link, channel, uptime) |
| 0x0504 | WIFI_CFG | host->RADIO | fw-radio 0.3: aop_wifi_cfg_t, join (kept), on, off, forget, address; empty = only ask. The password goes in and never comes out |
| 0x0505 | WIFI_NET | RADIO->host | aop_wifi_net_t, answer to WIFI_CFG; to the card also by itself on changes |
| 0x0510 | KBD_REPORT | host->RADIO->KBD | aop_kbd_report_t: whole key state (HID usages), scan code set, mode adapter / test |
| 0x0511 | KBD_STATUS | RADIO->host | aop_kbd_status_t: delivered or not, adapter MAC / RSSI, lock LEDs, the scan code bytes |
| 0x0512 | KBD_HELLO | KBD->broadcast | adapter present (ESP-NOW only): firmware, lock LEDs, who is the keyboard, XT or AT |
| 0x0513 | KBD_HERE | RADIO->KBD | u8 channel (ESP-NOW only): answer to KBD_HELLO, so that the adapter finds the channel of the joined Wi-Fi network |
| 0x0520 | BT_CMD | host->RADIO | fw-radio 0.3: aop_bt_cmd_t, on, off, search, pair, forget a Bluetooth LE keyboard; empty = only ask |
| 0x0521 | BT_STATUS | RADIO->host | aop_bt_status_t, answer to BT_CMD; to the card also by itself on changes. passkey not 0 = type it on the keyboard |
| 0x0522 | BT_DEVICE | RADIO->host | aop_bt_device_t: one found device |
| 0x0523 | BT_DONE | RADIO->host | aop_bt_done_t: end of the search |
| 0x0600 | ROMEMU_CMD | host->BIOS | aop_romemu_cmd_t: status, settings, arm, disarm, dump, save, load |
| 0x0601 | ROMEMU_STATUS | BIOS->host | aop_romemu_status_t: answer to every command, and to data or reads it cannot use |
| 0x0602 | ROMEMU_DATA | host<->BIOS | offset u32 + up to 1008 image bytes; answered with ACK |
| 0x0603 | ROMEMU_READ | host->BIOS | offset, length; answered with ROMEMU_DATA |
| 0x0604 | ROMEMU_WRITES | BIOS->host | writes the PC made to the socket: u32 each, address bits 19:0, data bits 31:24 |
| 0x0605 | FDRIVE_CMD | host->BIOS | aop_fdrive_cmd_t: floppy drive emulator, status, begin / end of an image, on, off |
| 0x0606 | FDRIVE_STATUS | BIOS->host | aop_fdrive_status_t: answer to every command and to data |
| 0x0607 | FDRIVE_DATA | host<->BIOS | offset u32 + up to 1008 image bytes, in order from 0 |
| 0x0608 | FDRIVE_READ | host->BIOS | offset, length; answered with FDRIVE_DATA, including what the PC has written |
| 0x0138 | FLOPPY_CMD | host->BIOS | fw-rom 0.3: aop_floppy_cmd_t, a real floppy drive by hand (controller adaptor) or listening between PC and drive (tap); needs a command every 3 s |
| 0x0139 | FLOPPY_LINES | BIOS->host | aop_floppy_lines_t: answer to every FLOPPY_CMD, and every 100 ms while on |
| 0x013A | FLOPPY_REC | host->BIOS | fw-rom 0.4: aop_floppy_rec_t, trigger on a floppy line and record all of them before and after |
| 0x013B | FLOPPY_REC_STATUS | BIOS->host | aop_floppy_rec_status_t: answer, and unasked at the trigger and at the end |
| 0x013C | FLOPPY_REC_READ | host->BIOS | offset, length; answered with FLOPPY_REC_DATA |
| 0x013D | FLOPPY_REC_DATA | BIOS->host | offset u32 + up to 1008 bytes; format in atxovp_proto.h, decoder protocol/src/aop_floppyrec.c |
| 0x013E | FLOPPY_SYNC | ISA->host | fw-isa 0.1.33: aop_floppy_sync_t, trigger out was pulsed for the bus capture |

BIOS link (rev 15): RP1 UART1 GP20/21 <-> RP2 UART0 GP29/28, 2 Mbaud 8N1, same framing. The card relays host frames with dst 0x05;
broadcasts are not relayed. The emulator module's own USB port (PID 0x0005) takes the same frames.

RADIO link: UART1 GP4/GP5 <-> C3 GPIO20/21, 921600 baud 8N1, same framing. The C3 answers on the link a frame came in on
(its own USB port or the card). The card relays host frames with dst 0x03 (max 256 bytes payload) and answers for the host;
broadcasts are not relayed, and the radio cannot command the card. The C3 sends LINK_HEARTBEAT to the card at 1 Hz.

## 6. Rev 5.x USB 3 capture stream (stream v2, DRAFT 2026-12-10, TO CHECK)
The ISA card Rev 5.x sends capture data FPGA -> FT601Q -> PC (D3XX, pipe 0x82). It does not use COBS framing: the stream
is a sequence of 16-byte records, each sent as four little-endian 32-bit words w0..w3. Control (start/stop, masks)
goes through the RP over the normal COBS link and the RP <-> FPGA SPI registers (`fpga/rev5/SPI_REGS.md`).

### 6.1 Records
w0 bits 31:28 = tag, bits 27:0 = time stamp low bits (10 ns ticks of the 100 MHz capture clock).

| Tag | Name | w1 | w2 | w3 |
|---|---|---|---|---|
| 1 | STATE | lines 31:0 | lines 63:32 | lines 95:64 |
| 2 | TIME | time stamp bits 59:28 | dropped STATE records (total) | 0x52455635 ("REV5", resync magic) |
| 3 | SENSE_UART | byte count 1-8 (bits 3:0) | bytes 0-3 (byte 0 in bits 7:0) | bytes 4-7 |
| 0, 4-15 | reserved | | | |

- STATE: written when any unmasked line changes, plus one full snapshot when capture is enabled. Line values are after a
  2-flop synchroniser, so edges are placed to +-10 ns and anything shorter than 10 ns may be missed.
- TIME: sent when capture is enabled and every 2^20 ticks (10.49 ms); the host builds the full 60-bit time from it and
  the 28-bit low bits of the following records (wrap every 2.68 s). A parser that loses sync looks for the magic in w3
  of a tag-2 record on a 16-byte boundary.
- SENSE_UART: raw bytes from the sense board Cat6 UART (2 Mbaud, TO CHECK); the host feeds them to its normal COBS/CRC
  sense-frame parser. Time = arrival of the first byte.
- Overflow: if the FPGA FIFO (2048 records) is full, STATE records are dropped and counted (TIME w2, SPI regs 0x0A-0x0D,
  stream status bit 0).

### 6.2 Line bit order (lines 95:0)
0-19 SA0-SA19; 20-26 LA17-LA23; 27-42 SD0-SD15; 43 BALE; 44 AEN; 45 IOR#; 46 IOW#; 47 SMEMR#; 48 SMEMW#; 49 MEMR#;
50 MEMW#; 51 SBHE#; 52 MEMCS16#; 53 IOCS16#; 54 IOCHRDY; 55 0WS#; 56 IOCHCK#; 57 REFRESH#; 58 MASTER#; 59 TC;
60 RESET DRV; 61 BCLK; 62 OSC14; 63-69 DRQ0,1,2,3,5,6,7; 70-76 DACK0#,1#,2#,3#,5#,6#,7#; 77-87 IRQ3,4,5,6,7,9,10,11,12,14,15;
88 DRIVE_EN_IN (RP drive permit, low = permitted); 89 CAT6_SYNC; 90-95 = 0.
Default mask: all on except 61 BCLK and 62 OSC14 (free-running clocks would fill the FIFO).

## 7. Rev 15 capture stream (USB 2.0 and Ethernet, stream v3)
Same 16-byte records as section 6, from the FPGA over the USB3320 (USB 2.0 high speed) and / or the RTL8211F (gigabit UDP). Switched on
with STREAM_CFG (section 5). Checked in simulation only. PC side: `tools/rev15/isa15.py`.

### 7.1 Records
Tags 1-3 as in 6.1. The 96 lines are those of 6.2 except: 88 = 0 while the card itself drives the data bus (slot devices, design version 4; always 1 before), 90 / 91 = speaker lines A / B
(off in the default mask), 92 / 93 / 94 = trigger in / probe / trigger out (design version 5 on boards with these headers, otherwise 0), 95 = 0.

| Tag | Name | w1 | w2 | w3 |
|---|---|---|---|---|
| 4 | CYCLE | bits 23:0 address; 24 IOCHRDY wait seen; 25 0WS# (0 = used); 26 AEN; 27 SBHE# (0 = 16 bit); 31:28 kind: 0 I/O read, 1 I/O write, 2 memory read, 3 memory write, 4 DMA to memory, 5 DMA from memory, 6 refresh. DMA: bits 26:24 = DACK number | bits 31:16 length in 10 ns ticks, 15:0 data | running number |
| 5 | AUDIO | left, signed 24 bit in 32 | right | running number |

Audio is the PCM1808 input at 48828.125 samples/s. A gap in a running number = records lost.

### 7.2 Ethernet
The card answers ARP for its address (169.254.x.y by default, x and y from the module's serial number). A PC subscribes by sending the
16 bytes `ISA15SUB` + 8 bytes (any) as UDP to port 5015, to the card or as broadcast, and repeats it: without one for 5 s the card stops sending.
Datagrams go to the address and port the subscription came from: a 16-byte header (`ISA5`, sequence number u32, the bytes 0F, record count, flags, 00, then
dropped records u32), then 1-88 records. Gigabit links only. The stream is neither encrypted nor protected: use a direct cable or your own network.

### 7.3 USB 2.0
VID 1209, PID 0004, one vendor interface with bulk IN endpoint 0x81. Windows binds WinUSB by itself (Microsoft OS 2.0 descriptors). The endpoint carries
bare records, no header.
