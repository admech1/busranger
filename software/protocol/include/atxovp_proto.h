/* ATX OVP wire protocol v1 - shared by FPGA host firmware (RP2350B), sense firmware (G474) and the desktop app.
 * Spec: protocol/PROTOCOL.md. Plain C99, no allocation, little-endian targets only (RP2350, STM32, x86/ARM hosts). */
#ifndef ATXOVP_PROTO_H
#define ATXOVP_PROTO_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AOP_VERSION          1u
#define AOP_HDR_LEN          8u
#define AOP_CRC_LEN          2u
#define AOP_MAX_PAYLOAD      1024u
#define AOP_MAX_RAW          (AOP_HDR_LEN + AOP_MAX_PAYLOAD + AOP_CRC_LEN)
/* COBS worst case: one overhead byte per 254 data bytes, plus one, plus the 0x00 delimiter */
#define AOP_MAX_WIRE         (AOP_MAX_RAW + AOP_MAX_RAW / 254u + 2u)

/* ver_flags low nibble */
#define AOP_F_ACK_REQ        0x01u
#define AOP_F_RESPONSE       0x02u
#define AOP_F_ERROR          0x04u

enum aop_node {
    AOP_NODE_HOST  = 0x00,
    AOP_NODE_ISA   = 0x01,
    AOP_NODE_SENSE = 0x02,
    AOP_NODE_RADIO = 0x03,
    AOP_NODE_KBD   = 0x04,   /* keyboard adapter: only on the radio (ESP-NOW) link, never on USB */
    AOP_NODE_BIOS  = 0x05,   /* rev 15: BIOS ROM emulator (U_RP2), on its own USB or behind the ISA card's UART1 */
    AOP_NODE_BCAST = 0x0F
};

enum aop_type {
    /* common */
    AOP_PING              = 0x0001,
    AOP_DEVICE_INFO       = 0x0002,
    AOP_LOG_TEXT          = 0x0003,
    AOP_ACK               = 0x0004,
    AOP_CONFIG            = 0x0005,
    AOP_REBOOT            = 0x0006,
    AOP_LINK_STATS        = 0x0007,
    AOP_SYNC_MARK         = 0x0010,
    AOP_SYNC_EDGE         = 0x0011,
    AOP_FW_BEGIN          = 0x0020,
    AOP_FW_CHUNK          = 0x0021,
    AOP_FW_END            = 0x0022,
    AOP_FW_STATUS         = 0x0023,
    /* ISA card */
    AOP_POST_CODE         = 0x0100,
    AOP_BUS_VITALS        = 0x0101,
    AOP_RESET_EDGE        = 0x0102,
    AOP_BEEP_EVENT        = 0x0103,
    AOP_EXEC_TRACE        = 0x0104,
    AOP_IO_MAP            = 0x0105,
    AOP_SLOT_RAILS        = 0x0106,
    AOP_FPGA_STATUS       = 0x0107,
    AOP_CAPTURE_ARM       = 0x0110,
    AOP_CAPTURE_STATUS    = 0x0111,
    AOP_CAPTURE_DATA      = 0x0112,
    AOP_CAPTURE_ABORT     = 0x0113,
    AOP_EDGE_STREAM       = 0x0114,
    AOP_SERIAL_DATA       = 0x0115,
    AOP_IO_WATCH_CFG      = 0x0116,
    AOP_IO_WATCH          = 0x0117,
    AOP_ROM_DATA          = 0x0118,
    AOP_SCREEN_CFG        = 0x0119,
    AOP_SCREEN_DATA       = 0x011A,
    AOP_SCREEN_REGS       = 0x011B,
    AOP_STREAM_CFG        = 0x011C,
    AOP_STREAM_STATUS     = 0x011D,
    AOP_GFX_CMD           = 0x011E,
    AOP_GFX_STATUS        = 0x011F,
    AOP_SLOT_CFG          = 0x0120,
    AOP_SLOT_STATUS       = 0x0121,
    AOP_SLOT_ROM          = 0x0122,
    AOP_SLOT_COM          = 0x0123,
    AOP_DISK_MOUNT        = 0x0124,
    AOP_DISK_READ         = 0x0125,
    AOP_DISK_DATA         = 0x0126,
    AOP_DISK_WRITE        = 0x0127,
    AOP_DISK_DONE         = 0x0128,
    AOP_TRIG_CFG          = 0x0129,
    AOP_TRIG_STATUS       = 0x012A,
    AOP_HDD_MOUNT         = 0x012B,
    AOP_HDD_STATUS        = 0x012C,
    AOP_HDD_READ          = 0x012D,
    AOP_HDD_DATA          = 0x012E,
    AOP_HDD_WRITE         = 0x012F,
    AOP_HDD_DONE          = 0x0130,
    AOP_MOUSE             = 0x0131,
    AOP_SLOT_SAVE         = 0x0132,
    AOP_VBIOS_CMD         = 0x0133,
    AOP_VBIOS_LIST        = 0x0134,
    AOP_MENU_KEY          = 0x0135,
    AOP_MENU_CFG          = 0x0136,
    AOP_MENU_STATUS       = 0x0137,
    AOP_NET_CFG           = 0x0140,   /* 0138 / 0139: node BIOS, see below */
    AOP_NET_STATUS        = 0x0141,
    /* sense board */
    AOP_RAIL_SAMPLES      = 0x0200,
    AOP_POWER_STATE       = 0x0201,
    AOP_TRIP_EVENT        = 0x0202,
    AOP_SNAPSHOT_DATA     = 0x0203,
    AOP_POWERUP_TIMING    = 0x0204,
    AOP_RIPPLE_RESULT     = 0x0205,
    AOP_POWER_CMD         = 0x0206,
    AOP_ESTOP             = 0x0207,
    AOP_THRESHOLDS        = 0x0208,
    AOP_EVENT_LOG_READ    = 0x0209,
    AOP_RAIL_CMD          = 0x020A,
    AOP_SENSE_STATUS      = 0x020B,
    AOP_CROWBAR_CFG       = 0x020C,
    AOP_CALIBRATION       = 0x020D,
    AOP_RIPPLE_CMD        = 0x020E,
    AOP_RIPPLE_DATA       = 0x020F,
    AOP_SEQUENCE          = 0x0210,
    AOP_SEQUENCE_STATUS   = 0x0211,
    AOP_LOAD_TEST_CMD     = 0x0212,
    AOP_LOAD_TEST_RESULT  = 0x0213,
    AOP_TEMP_SENSORS      = 0x0214,
    AOP_TEMP_LIMITS       = 0x0215,
    /* BIOS ROM emulator (rev 15) */
    AOP_ROMEMU_CMD        = 0x0600,
    AOP_ROMEMU_STATUS     = 0x0601,
    AOP_ROMEMU_DATA       = 0x0602,
    AOP_ROMEMU_READ       = 0x0603,
    AOP_ROMEMU_WRITES     = 0x0604,
    AOP_FDRIVE_CMD        = 0x0605,
    AOP_FDRIVE_STATUS     = 0x0606,
    AOP_FDRIVE_DATA       = 0x0607,
    AOP_FDRIVE_READ       = 0x0608,
    AOP_FLOPPY_CMD        = 0x0138,   /* node BIOS: a real floppy drive by hand */
    AOP_FLOPPY_LINES      = 0x0139,
    AOP_FLOPPY_REC        = 0x013A,   /* trigger on a floppy line, record all of them */
    AOP_FLOPPY_REC_STATUS = 0x013B,
    AOP_FLOPPY_REC_READ   = 0x013C,
    AOP_FLOPPY_REC_DATA   = 0x013D,
    AOP_FLOPPY_SYNC       = 0x013E,   /* node ISA: the bus capture was marked */
    /* ISA <-> sense link */
    AOP_ISA_READY         = 0x0300,
    AOP_ISA_RESET_REQ     = 0x0301,
    AOP_LINK_HEARTBEAT    = 0x0302,
    AOP_ISA_PWR_BTN       = 0x0303,
    AOP_ISA_PWR_STATUS    = 0x0304,
    /* hardware test (docs/hardware-test) */
    AOP_TEST_CMD          = 0x0400,
    AOP_TEST_RESULT       = 0x0401,
    AOP_SLOT_SNAPSHOT     = 0x0402,
    /* radio (ESP32-C3 on J_C3) */
    AOP_WIFI_SCAN         = 0x0500,
    AOP_WIFI_AP           = 0x0501,
    AOP_WIFI_SCAN_DONE    = 0x0502,
    AOP_WIFI_STATUS       = 0x0503,
    AOP_WIFI_CFG          = 0x0504,
    AOP_WIFI_NET          = 0x0505,
    AOP_KBD_REPORT        = 0x0510,
    AOP_KBD_STATUS        = 0x0511,
    AOP_KBD_HELLO         = 0x0512,
    AOP_KBD_HERE          = 0x0513,
    AOP_BT_CMD            = 0x0520,
    AOP_BT_STATUS         = 0x0521,
    AOP_BT_DEVICE         = 0x0522,
    AOP_BT_DONE           = 0x0523
};

/* Rail indices used in every sense-board message */
enum aop_rail {
    AOP_RAIL_P12 = 0, AOP_RAIL_P5, AOP_RAIL_P33, AOP_RAIL_N12, AOP_RAIL_N5, AOP_RAIL_5VSB, AOP_RAIL_COUNT
};

/* ---- payload structs (packed, little-endian) ---- */
#pragma pack(push, 1)

typedef struct {
    uint8_t  ver_flags, src, dst, seq;
    uint16_t type, len;
} aop_hdr_t;

/* DEVICE_INFO capability bits */
#define AOP_CAP_PSRAM        0x0001u  /* ISA: PSRAM fitted (big capture buffer) */
#define AOP_CAP_X16          0x0002u  /* ISA: 16-bit extension detected */
#define AOP_CAP_RADIO        0x0004u  /* ISA: C3 radio answering on UART1 */
#define AOP_CAP_PARTNER_LINK 0x0008u  /* Cat6 partner answering */
#define AOP_CAP_USB_HOST     0x0010u  /* this node has a host on its own USB */

typedef struct {
    uint8_t  node;            /* enum aop_node */
    uint8_t  hw_rev;          /* ISA: 217 = Rev 2.17, 5 = Rev 5.x (TO CHECK), 15 = rev 15 to 16.1, 17, 18; SENSE: 1 = Rev A */
    uint16_t fw_major, fw_minor, fw_patch;
    uint8_t  uid[12];         /* RP2350: 8 bytes + zero pad; STM32: 96-bit UID */
    uint8_t  partner_uid[12]; /* all zero = no partner seen */
    uint32_t caps;            /* AOP_CAP_* */
    uint32_t capture_bytes;   /* ISA: capture buffer size; SENSE: snapshot buffer size */
    char     fw_build[16];    /* git short hash, NUL padded */
} aop_device_info_t;

typedef struct { uint32_t pulse_index; uint64_t ts_us; } aop_sync_t;

typedef struct {
    uint64_t ts_us;
    uint16_t port;            /* I/O port written (0x80, 0x84, 0x300, ...) */
    uint8_t  value;
    uint8_t  flags;           /* bit0: repeat of previous value */
} aop_post_code_t;

typedef struct {
    uint64_t ts_us;           /* end of the measurement window */
    uint32_t window_us;
    uint32_t clk_hz, osc_hz;
    uint32_t io_rd, io_wr, mem_rd, mem_wr;   /* cycle counts in the window */
    uint32_t refresh, dma_cycles, iochrdy_waits;
    uint16_t irq_seen;        /* bit n = IRQn toggled in the window */
    uint8_t  drq_seen;        /* bit n = DRQn toggled */
    uint8_t  state;           /* bit0 RESET asserted, bit1 AEN seen, bit2 IOCHCK asserted, bit3 OSC present, bit4 CLK present */
} aop_bus_vitals_t;

typedef struct {
    uint64_t ts_us;
    uint8_t  rail;            /* enum aop_rail */
    uint8_t  cause;           /* 1 COMP OV, 2 COMP OC, 3 AWD OV, 4 AWD UV, 5 AWD OC, 6 E-OFF, 7 host ESTOP, 8 crowbar fired,
                                 9 partial-rail time limit, 10 over-temperature, 11 backfeed, 12 host link lost,
                                 13 sequence abort */
    int32_t  value;           /* mV or mA at the trip */
    uint32_t snapshot_id;     /* 0 = none */
} aop_trip_event_t;

enum aop_power_cmd { AOP_PWR_OFF = 0, AOP_PWR_ON = 1, AOP_PWR_SAFE_FIRST = 2, AOP_PWR_CYCLE = 3 };

/* SLOT_RAILS (ISA -> host, ~4/s): the ISA card's own ADC - the rail readings when no sense board is fitted.
 * mv[] order: AOP_SR_* below. No currents, no PSU side; 3V3 is not on the 8-bit slot (mv[AOP_SR_CARD_3V3] is the
 * card's own regulator). */
enum aop_slot_rail { AOP_SR_P5 = 0, AOP_SR_P12, AOP_SR_N5, AOP_SR_N12, AOP_SR_CARD_5V, AOP_SR_CARD_3V3, AOP_SR_5VSB,
                     AOP_SR_VBUS /* rear USB-C/USB-B VBUS (not the WeAct module USB) */, AOP_SR_COUNT };
#define AOP_SRF_N5_OPEN   0x01u  /* -5 V pin open (ATX supplies have no -5 V) */
#define AOP_SRF_N12_OPEN  0x02u
#define AOP_SRF_SLOT_ON   0x04u  /* slot +5 V present (monitor running) */
typedef struct {
    uint64_t ts_us;
    int32_t  mv[AOP_SR_COUNT];
    uint8_t  flags;           /* AOP_SRF_* */
    uint8_t  reserved[3];
} aop_slot_rails_t;

/* RAIL_SAMPLES: one sample set (PC-side voltage, current; PSU-side voltage) */
typedef struct {
    uint64_t ts_us;
    int32_t  mv[AOP_RAIL_COUNT];       /* PC side */
    int32_t  ma[AOP_RAIL_COUNT];
    int32_t  mv_psu[AOP_RAIL_COUNT];   /* PSU side of fuse/FET */
} aop_rail_samples_t;

enum aop_power_state_e {
    AOP_PS_IDLE = 0, AOP_PS_CARD_FEED, AOP_PS_RAMP, AOP_PS_PG_HOLD, AOP_PS_RUNNING, AOP_PS_TRIPPED, AOP_PS_OFF_WAIT,
    AOP_PS_MANUAL,           /* individual rails under host control */
    AOP_PS_SEQUENCE,         /* a programmed rail sequence is running (R2) */
    AOP_PS_LOAD_TEST         /* pulsed PSU load test, PC off (rev 15) */
};

/* RAIL_CMD: manual per-rail control (R2). Bits = 1 << enum aop_rail (-5 V follows -12 V, 5VSB not switchable). */
#define AOP_RC_ARMED       0x01u  /* non-standard rail combination confirmed by the user (ARM, valid 30 s) */
#define AOP_RC_RELEASE_PG  0x02u  /* release PG to the board while in manual mode */
#define AOP_RC_OVERRIDE    0x04u  /* R3 expert override: lifts the ARM rule and the partial-rail time limit only.
                                     Hardware OV/OC trips, E-OFF, E-STOP, temperature and link-loss stops stay. */
typedef struct {
    uint8_t  on_mask;         /* rails that should be on after this command */
    uint8_t  flags;           /* AOP_RC_* */
    uint16_t partial_timeout_s;  /* auto-off for a non-standard partial state, 0 = firmware default (10 s) */
} aop_rail_cmd_t;

/* LINK_STATS: once per second from each board (R40) */
typedef struct {
    uint64_t ts_us;
    uint8_t  usb_speed;       /* 0 none, 1 full speed, 2 high speed */
    uint8_t  cat6_up;         /* partner heartbeat seen in the last second */
    uint8_t  relaying;        /* forwarding partner traffic to/from USB */
    uint8_t  reserved;
    uint32_t cat6_baud;
    uint32_t cat6_frames_ok, cat6_bad_crc, cat6_dropped;
    uint32_t usb_frames_tx;
    uint16_t cat6_rtt_us;     /* heartbeat round trip */
    int16_t  reserved2;
    int32_t  sync_offset_us;  /* ISA only: own clock minus sense clock at the last pulse */
    int32_t  sync_drift_ppb;
} aop_link_stats_t;

/* POWER_STATE flags */
#define AOP_PSF_ATX          0x0001u  /* else AT supply */
#define AOP_PSF_PSU_PG       0x0002u  /* rev 15: only valid while PG_RELEASED is set (R7-32) */
#define AOP_PSF_PG_RELEASED  0x0004u
#define AOP_PSF_PS_ON_IN     0x0008u
#define AOP_PSF_CARD_FEED    0x0010u
#define AOP_PSF_ISA_READY    0x0020u
#define AOP_PSF_FET_P12      0x0100u
#define AOP_PSF_FET_P5       0x0200u
#define AOP_PSF_FET_P33      0x0400u
#define AOP_PSF_FET_N12      0x0800u

typedef struct {
    uint64_t ts_us;
    uint8_t  state;           /* enum aop_power_state_e */
    uint8_t  reserved;
    uint16_t flags;           /* AOP_PSF_* */
} aop_power_state_t;

/* POWERUP_TIMING: times relative to the power-on command, us; -1 = not seen */
typedef struct {
    uint64_t ts_us;           /* power-on command time */
    int32_t  t10[AOP_RAIL_COUNT];
    int32_t  t90[AOP_RAIL_COUNT];
    int32_t  monotonic_mask;  /* bit n = rail n rose monotonically */
    int32_t  psu_pg;
    int32_t  pg_release;
    int32_t  first_post;      /* first POST code after release (from ISA, filled by host if 0) */
} aop_powerup_timing_t;

/* ---- firmware update over the normal USB link (REQUESTS R1) ----
 * Host sends REBOOT{1} to the running firmware -> it restarts into the bootloader, which enumerates as its own
 * USB serial device (VID 0x1209 PID 0x0002) and speaks this protocol with fw_build "boot".
 * FW_BEGIN -> FW_CHUNK... -> FW_END; every request is answered with FW_STATUS (same seq). The bootloader writes the
 * image's first page LAST, after the CRC over the whole image checks out, so an interrupted update leaves the board
 * in the bootloader (never a half-valid application). */
#define AOP_USB_VID          0x1209u
#define AOP_USB_PID_APP      0x0001u   /* pid.codes test ids - to replace with registered ones */
#define AOP_USB_PID_BOOT     0x0002u
#define AOP_USB_PID_ISA      0x0003u
#define AOP_USB_PID_STREAM   0x0004u   /* rev 15 capture stream (USB3320) */
#define AOP_USB_PID_BIOS     0x0005u   /* rev 15 BIOS ROM emulator */
#define AOP_FW_CHUNK_MAX     1008u     /* data bytes per FW_CHUNK, multiple of 8 */
typedef struct { uint8_t target; uint8_t reserved[3]; uint32_t size; uint32_t crc32; } aop_fw_begin_t;   /* target 0 = sense app, 1 = FPGA bitstream, 2 = video BIOS (rev 15.1) */
typedef struct { uint32_t offset; /* followed by data, length = hdr.len - 4, multiple of 8 */ } aop_fw_chunk_t;
enum aop_fw_status_e { AOP_FWS_OK = 0, AOP_FWS_BAD_SIZE, AOP_FWS_BAD_OFFSET, AOP_FWS_FLASH_ERR, AOP_FWS_CRC_ERR,
                       AOP_FWS_NOT_STARTED, AOP_FWS_DONE_REBOOTING };
typedef struct { uint8_t status; uint8_t reserved[3]; uint32_t offset; uint32_t detail; } aop_fw_status_t;

/* CROWBAR_CFG (R46): crowbar trip points, PC-side volts (mV) for +12, +5, +3.3 V. The firmware fires a rail's
 * TRIAC when that rail is still above its level for 2 ms in a row (i.e. the OV trip + FETs did not bring it down).
 * enable_mask bit n = rail n armed. Default: all disarmed. Levels must be above the OV threshold. A request with
 * flags bit0 = 0 is a read-back. Firing blows the rail's fuse - the app asks for ARM + confirmation. */
typedef struct { uint16_t level_mv[3]; uint8_t enable_mask; uint8_t flags; } aop_crowbar_cfg_t;

/* CALIBRATION (R49): per channel gain (ppm, 1000000 = 1.0) and offset (mV or mA), applied as
 * value = raw * gain / 1e6 + offset. Channels: 0-5 PC-side volts, 6-11 PSU-side volts, 12-17 currents (rail order
 * = enum aop_rail). flags bit0 = write, bit1 = save to flash, bit2 = restore defaults. Reply = current table. */
#define AOP_CAL_CHANNELS 18
typedef struct { int32_t gain_ppm[AOP_CAL_CHANNELS]; int16_t offset[AOP_CAL_CHANNELS]; uint8_t flags; uint8_t saved;
                 uint16_t reserved; } aop_calibration_t;

/* RIPPLE (R53): RIPPLE_CMD starts a burst capture of one rail tap (blocks the sense main loop for its length; the
 * hardware trips stay active). Reply RIPPLE_RESULT (0x0205) with the statistics, then RIPPLE_DATA blocks. */
/* side: 0 = PC side, 1 = PSU side (rev 15; rails without a PC-side ripple tap use the PSU side). Old firmware ignores it. */
typedef struct { uint8_t rail; uint8_t side; uint16_t samples; uint32_t period_ns; } aop_ripple_cmd_t;
typedef struct {
    uint64_t ts_us;
    uint8_t  rail;            /* enum aop_rail */
    uint8_t  status;          /* 0 ok, 1 rail not supported, 2 busy */
    uint16_t samples;
    uint32_t period_ns;       /* actual sample spacing */
    int32_t  mean_mv, pp_mv, rms_ac_mv;   /* rail-scaled; RMS of the AC part */
    uint32_t freq_hz;         /* dominant frequency from mean crossings, 0 = none */
    uint32_t corner_hz;       /* the tap's RC corner (Rev A) - readings above it are attenuated */
} aop_ripple_result_t;
typedef struct { uint16_t offset; uint16_t count; /* followed by count x int16 rail mV minus mean */ } aop_ripple_data_t;

/* SEQUENCE (R2): programmed rail bring-up, validated and run by the sense firmware.
 * cmd 1 = load + run, 2 = abort, 0 = status. Steps run in order; any trip, E-OFF/E-STOP, host link loss, over-temperature
 * or backfeed aborts and turns everything off. Rails on without +5 V need flags ARMED (or OVERRIDE). */
enum aop_seq_op {
    AOP_SEQ_END = 0,
    AOP_SEQ_RAILS_ON = 1,     /* rail_mask on; wait up to ms for each to reach +/-10 % of nominal (0 = no wait);
                                 limit = max current during the ramp in mA (0 = none) -> abort if exceeded */
    AOP_SEQ_RAILS_OFF = 2,    /* rail_mask off */
    AOP_SEQ_WAIT = 3,         /* ms */
    AOP_SEQ_RELEASE_PG = 4,
    AOP_SEQ_HOLD_PG = 5,      /* PG to the board low again */
    AOP_SEQ_WAIT_ISA = 6      /* wait up to ms for ISA_READY; limit 1 = abort on timeout, 0 = continue */
};
#define AOP_SEQ_MAX_STEPS 16
typedef struct { uint8_t op; uint8_t rail_mask; uint16_t ms; uint16_t limit; uint16_t reserved; } aop_seq_step_t;
typedef struct {
    uint8_t cmd;
    uint8_t nsteps;
    uint8_t flags;            /* AOP_RC_ARMED / AOP_RC_OVERRIDE */
    uint8_t reserved;
    aop_seq_step_t step[AOP_SEQ_MAX_STEPS];
} aop_sequence_t;
enum aop_seq_reason { AOP_SEQR_NONE = 0, AOP_SEQR_REGULATION, AOP_SEQR_INRUSH, AOP_SEQR_TRIP, AOP_SEQR_HOST_LOST,
                      AOP_SEQR_USER, AOP_SEQR_INVALID, AOP_SEQR_NEEDS_ARM, AOP_SEQR_ISA_TIMEOUT, AOP_SEQR_TEMP,
                      AOP_SEQR_BACKFEED, AOP_SEQR_BUSY };
typedef struct {
    uint64_t ts_us;
    uint8_t  running;         /* 1 while steps execute */
    uint8_t  step;            /* current / last step index */
    uint8_t  result;          /* 0 running, 1 completed, 2 aborted, 3 refused */
    uint8_t  reason;          /* enum aop_seq_reason */
    int32_t  value;           /* mV or mA that caused an abort */
} aop_sequence_status_t;

/* LOAD_TEST (rev 15, board feature C-26): about 1 A for about 22 ms from +12 / +5 / +3.3 V on the PSU side, one rail after
 * the other. Runs only with flags ARMED, the board's ARM switch closed and the PC off. One result per rail; the samples
 * are PSU-side volts (before the fuse), 1 ms apart, load applied after AOP_LT_BASE samples. The load current is
 * calculated from the resistor value: the board cannot measure it (the load sits before the shunts). */
#define AOP_LT_BASE    10u
#define AOP_LT_SAMPLES 70u
enum aop_load_test_status { AOP_LT_OK = 0, AOP_LT_NOT_ARMED, AOP_LT_SWITCH_OPEN, AOP_LT_PC_ON, AOP_LT_NO_EXPANDER,
                            AOP_LT_PSU_NOT_UP, AOP_LT_ABORTED, AOP_LT_BUSY, AOP_LT_INVALID };
typedef struct { uint8_t rail_mask; uint8_t flags; /* AOP_RC_ARMED */ uint16_t reserved; } aop_load_test_cmd_t;
typedef struct {
    uint64_t ts_us;
    uint8_t  rail;            /* enum aop_rail, 0xFF = the whole request (refused / aborted) */
    uint8_t  status;          /* enum aop_load_test_status */
    uint16_t samples;         /* int16 mV values that follow */
    int32_t  base_mv, min_mv; /* mean before the load; lowest reading under load */
    uint32_t load_ma;         /* calculated */
    uint32_t source_mohm;     /* (base - min) / load */
} aop_load_test_result_t;

/* SENSE_STATUS: once per second from the sense board (Rev A): fitted parts, temperatures, card feed. */
#define AOP_SPART_EXP     0x01u   /* TCA9554 expander answered (mux, PS_ON_OUT, ARM, rev ID usable) */
#define AOP_SPART_FLASH   0x02u   /* SPI flash answered */
#define AOP_SPART_EXP2    0x04u   /* rev 15: second expander (PS_ON_IN, test loads, link LEDs) */
#define AOP_SPART_INA     0x08u   /* rev 15: all three INA180 outputs present */
#define AOP_SSF_5VSB_ON   0x01u   /* SENSE_STATUS flags (rev 15): 5VSB output switch on */
#define AOP_SSF_5VSB_FLT  0x02u   /* 5VSB switched off by a fault, latched until Power OFF */
#define AOP_SSF_EOFF      0x04u   /* E-OFF open: pressed, unplugged or broken lead */
#define AOP_SSF_CARD_PWR  0x08u   /* ISA card is powered (Cat6 feed or slot): link pins driven */
#define AOP_SSF_PSU_BAD   0x10u   /* supply unstable at start-up (may need a minimum load); until the next start or Power OFF */
#define AOP_SSF_THR_BAD   0x20u   /* stored trip points are damaged or out of range: defaults in use (fw 0.5.3) */
#define AOP_SSF_VALID     0x80u   /* this firmware fills in the flags */
#define AOP_TEMP_NONE     (-32768) /* temperature not available (NTC missing / no expander) */
typedef struct {
    uint64_t ts_us;
    uint8_t  hw_rev;          /* 1 = Rev A, 15 = rev 15 (same circuit as r7 v2b), 0 = unknown */
    uint8_t  rev_bits;        /* expander P7..P5 raw, 0xFF = no expander */
    uint8_t  parts;           /* AOP_SPART_* */
    int8_t   arm_switch;      /* 1 closed, 0 open, -1 unknown */
    int16_t  temp_c10[2];     /* 0.1 C. Rev A: FET pour, shunt pour. Rev 15: +5 V area, +12 V area */
    int16_t  ina_zero_mv[3];  /* INA180 offsets taken at boot (+12, +5, +3.3), mV at the pin */
    uint16_t card_feed_mv;    /* RJ45 pin 4 (mux ch6) */
    uint16_t vdda_mv;
    uint32_t flash_id;        /* JEDEC ID, 0 = none */
    uint16_t pg_hold_ms;      /* how long the last PG hold lasted (rails on -> PG release) */
    uint8_t  pg_release_cause;/* 0 none yet, 1 ISA_READY, 2 no-card timeout, 3 manual */
    uint8_t  flags;           /* AOP_SSF_*; 0 from older firmware */
} aop_sense_status_t;

/* TEMP_LIMITS (fw-sense 0.6.0): over-temperature shutdown. At or above a limit the sense board switches the PC side off by
 * itself, also without an app. host->SENSE: cmd 1 = set both, cmd 0 = read. Answer: the limits in use. They are kept over a
 * restart; with the PC side on they are used at once and stored when it is off. */
#define AOP_TL_BOARD_MIN  400     /* 0.1 C, the board's own two sensors; can be lowered, not switched off */
#define AOP_TL_BOARD_MAX  950     /* default */
#define AOP_TL_PROBE_MIN  300     /* DS18B20 sensors; AOP_TEMP_NONE = no shutdown */
#define AOP_TL_PROBE_MAX  1200
#define AOP_TL_PROBE_DEF  850
#define AOP_TLS_VALID     0x80u
#define AOP_TLS_STORED    0x01u   /* the limits in use are stored */
#define AOP_TLS_PENDING   0x02u   /* will be stored when the PC side is off */
#define AOP_TLS_FAILED    0x04u   /* flash error: only until the next restart */
#define AOP_TLS_BAD       0x08u   /* the stored limits were damaged: defaults in use */
#define AOP_TLS_REFUSED   0x10u   /* this request was out of range: nothing changed */
#define AOP_TLS_OPTIONS   0x20u   /* the firmware knows the options (0.6.1) */
#define AOP_TLO_LOST_OFF  0x0001u /* a DS18B20 that stops answering switches the PC side off, unless the DS18B20 shutdown is off.
                                     Trip cause 10 with value AOP_TEMP_NONE */
#define AOP_TLO_SET       0x8000u /* in a request: use its options. Without it they stay as they are (older apps) */
typedef struct { uint8_t cmd; uint8_t state; int16_t board_c10; int16_t probe_c10; uint16_t options; /* AOP_TLO_* */ } aop_temp_limits_t;

/* TEMP_SENSORS (fw-sense 0.6.0): DS18B20 sensors on the 1-Wire header, after every round (1 s with one, about 3 s with 16).
 * Found by themselves, sorted by ID; they can be added and removed at any time. Empty request = send it now. */
#define AOP_TEMP_SENSORS_MAX 16
#define AOP_TS_NOPOWER    0x01u   /* board not powered by a supply: neither is the header */
#define AOP_TS_LINE_LOW   0x02u   /* data line stuck low */
#define AOP_TS_MORE       0x04u   /* more than AOP_TEMP_SENSORS_MAX */
#define AOP_TS_PARASITE   0x08u   /* a sensor has no supply on its 3V3 pin */
#define AOP_TS_ERRORS     0x10u   /* disturbed answers in this round */
#define AOP_TSF_LOST      0x01u   /* was there, does not answer now (c10 = AOP_TEMP_NONE) */
#define AOP_TSF_OVER      0x02u   /* at or above the limit */
typedef struct { uint8_t rom[8]; /* family code first, check sum last */ int16_t c10; uint8_t flags; uint8_t reserved; } aop_temp_sensor_t;
typedef struct {
    uint64_t ts_us;
    uint8_t  status;          /* AOP_TS_* */
    uint8_t  count;
    uint8_t  others;          /* 1-Wire devices that are not temperature sensors of this kind */
    uint8_t  reserved;
    aop_temp_limits_t lim;    /* the limits in use */
} aop_temp_sensors_t;         /* + count x aop_temp_sensor_t */

/* ISA_READY (ISA -> sense, copy to host): the FPGA power policy result (decision 29).
 * ready 1 = FPGA configured and running -> sense board may release reset / PG. ready 0 = not running (code = FPGA
 * configure error, 0 = slot +5 V gone and FPGA cleared to low power). */
typedef struct { uint8_t ready; uint8_t code; uint16_t reserved; uint32_t config_ms; } aop_isa_ready_t;

/* ISA_PWR_BTN (host -> ISA, fw-isa 0.1.27): press the PC's front-panel power button for ms milliseconds (AOP_PB_MIN_MS to AOP_PB_MAX_MS;
 * 0 = let go now). The card lets go by itself after that time. Rev 5 and later have an output for it. Rev 2.17 has only the reset output:
 * AOP_PBF_LEAD_MOVED says that its lead now sits on the motherboard's POWER header; until the card restarts it then never pulls that output for
 * a reset. Answered with ISA_PWR_STATUS, which is sent once more when the button is let go. */
#define AOP_PB_MIN_MS 50u
#define AOP_PB_MAX_MS 10000u
#define AOP_PBF_LEAD_MOVED 0x01u
typedef struct { uint16_t ms; uint8_t flags; uint8_t reserved; } aop_isa_pwr_btn_t;
enum aop_pwr_btn_err { AOP_PBE_OK = 0, AOP_PBE_RANGE, AOP_PBE_BUSY /* still pressed */, AOP_PBE_NO_OUTPUT /* Rev 2.17 without the flag */ };
typedef struct { uint8_t pressed, err; uint16_t ms; } aop_isa_pwr_status_t;

/* ---- hardware test (ISA Rev 2.17 test plan) ---- */
enum aop_test_id {
    AOP_T_LED = 1,          /* arg8 = 0/1: GP1 link LED */
    AOP_T_RST_PULL,         /* arg8 = 0/1: GP7 reset-header MOSFET */
    AOP_T_C3_EN,            /* arg8 = 0/1: GP6 */
    AOP_T_UART1_LOOP,       /* arg16 = frames: J_TEST T1->R4 jumper */
    AOP_T_UART0_LOOP,       /* arg16 = frames: RJ45 pin 1->2 loopback plug */
    AOP_T_SYNC_LOOP,        /* RJ45 pin 1->7 plug: UART0 TX sends 1 Hz pulses, count GP24 edges for arg16 s */
    AOP_T_ADC,              /* read all 8 rail ADCs -> v[] in mV at the divider tap and scaled */
    AOP_T_FPGA_CONFIG,      /* load the stored bitstream: v[0] status, v[1] ms, v[2] bytes, v[3] INIT_B errors */
    AOP_T_LINK_WALK,        /* FPGA test mode 1: v[0] = seen-high mask, v[1] = seen-low mask (10 lines) */
    AOP_T_LINK_ECHO,        /* FPGA test mode 2: ACK/CMD echoed: v[0] pass mask */
    AOP_T_LINK_PRBS,        /* FPGA test mode 4: arg16 = seconds (max 30); v[0] bytes, v[1] errors, v[2] KiB/s,
                               v[3] PIO FIFO overflow, v[4] FPGA clock kHz, v[5] slips (marker misplaced) */
    AOP_T_SNAPSHOT_STREAM,  /* arg8 = 1 start / 0 stop: FPGA mode 3 -> SLOT_SNAPSHOT 20x/s (touch test, clocks) */
    AOP_T_FALLBACK_CLK,     /* arg32 = Hz on CCLK (GP8) after config, 0 = off */
    AOP_T_FPGA_SLOT,        /* arg8 0 = report, 1 = roll back: v[0] active slot (0 A / 1 B / -1 none),
                               v[1]/v[2] size A/B, v[3]/v[4] sequence A/B, v[5] rollback result (0 ok) */
    AOP_T_ADC_CAL,          /* rail ADC gain cal (positive rails only), kept in flash on the RP module.
                               arg16 0 = report, 1 = set channel arg8 from meter value arg32 (mV),
                               2 = clear channel arg8, 3 = clear all. v[0..7] = gain per channel in ppm
                               (1000000 = none). pass 0 = refused (negative rail, no signal, or > +-5 %) */
    AOP_T_LOAD,             /* bench load steps for USB current: arg8 level 0-6 (fw-isa/src/load.h), arg16 = flash
                               slot + 1 for the test design (0 = B). v[0] level, v[1] FPGA clock kHz, v[2] DONE,
                               v[3] card 3V3 mV, v[4] P5V_CARD mV, v[5] configure result, v[6] core 1 on, v[7] USB VBUS mV */
    /* ---- Rev 5.x (hw_rev 5) only; Rev 2.17 answers pass 0 ---- */
    AOP_T_FPGA_SPI,         /* SPI register link check: v[0] link enabled, v[1] ID (0xA5 expected), v[2] version,
                               v[3] status, v[4] scratch pattern errors (0 ok), v[5] IRQ flags, v[6] FPGA_IRQ_N pending */
    AOP_T_SPK_LOAD,         /* arg8 = 0/1: speaker dummy load (220R) off/on */
    AOP_T_BIOS_RESET,        /* arg16 = ms (min 300, max 5000): hold the BIOS RP (U_RP2) off via BIOS_RUN, then release */
    /* ---- rev 15 (hw_rev 15) only ---- */
    AOP_T_ETH_PHY,          /* v[0] PHY ID (001CC916 expected), v[1] PHYSR, v[2] link state (STREAM_STATUS.net), v[3] / v[4] good / bad
                               frames received, v[5] receive clock kHz, v[6] PHY CLKOUT kHz, v[7] receive clock phase step */
    AOP_T_ETH_TRIM,         /* sweep the receive clock phase while the PC sends (tools/rev15/card.py trim), arg16 = ms per step:
                               v[0] first and v[1] last good step, v[2] step chosen, v[3] steps tried */
    AOP_T_MEMORY            /* U_RAM through the FPGA (a design with the graphics card, switched off): 32 KB of test pattern written and read back, the slot is not
                               driven. v[0] aop_gfx_err, v[1] bytes the FPGA took, v[2] / v[3] PSRAM of RP1's module: found, KB of capture memory, v[4] design version */
};
typedef struct { uint8_t test; uint8_t arg8; uint16_t arg16; uint32_t arg32; } aop_test_cmd_t;
typedef struct { uint8_t test; uint8_t pass; uint16_t reserved; int32_t v[8]; } aop_test_result_t;
typedef struct {
    uint64_t ts_us;
    uint32_t fpga_bits[3];  /* FPGA inputs in the order of fpga/rev217_test/README (slot, X16, speaker) */
    uint16_t rp_bits;       /* bit0-5 IRQ3,4,5,6,7,9  bit6-8 DRQ1,2,3  bit9 IOCHCK  (levels as seen, active low lines raw) */
    uint8_t  frame_ok;      /* 1 = FPGA frame received and valid */
    uint8_t  fpga_done;
    uint32_t osc_count;     /* OSC edges per window */
    uint32_t clk_count;     /* bus CLK edges per window */
    uint32_t window_clocks; /* FPGA clock cycles in the window (fallback clock) */
} aop_slot_snapshot_t;

/* THRESHOLDS: comparator trip levels at the MCU pin (DAC value, mV), COMP1..COMP6 =
 * OV +12, OV +5, OV +3.3, OC +12, OC +5, OC +3.3 (sense board pin map). The host converts rail volts/amps to pin mV
 * with the divider / INA180 scaling. All zero in a request = read back only. */
typedef struct { uint16_t comp_mv[6]; } aop_thresholds_t;
/* Same message with the "keep after a restart" option (fw-sense 0.5.3). An older app sends only the first 12 bytes, which
 * changes the values and leaves the option alone; older firmware ignores the two extra bytes and answers with 12.
 * Without the option the firmware starts with its default trip points, as before. */
enum aop_thr_cmd { AOP_THC_NONE = 0, AOP_THC_KEEP = 1 /* store the trip points, use them at every start */,
                   AOP_THC_FORGET = 2 /* erase the stored ones: defaults at the next start */ };
#define AOP_THS_VALID   0x80u   /* this firmware has the option */
#define AOP_THS_KEEP    0x01u   /* trip points are stored and are used at every start */
#define AOP_THS_MATCH   0x02u   /* the trip points in use are the stored ones */
#define AOP_THS_FAILED  0x04u   /* this request's KEEP / FORGET was not done: PC side on, load test running or flash error */
#define AOP_THS_BAD     0x08u   /* the stored set is damaged or out of range: the defaults were used at the start */
typedef struct { uint16_t comp_mv[6]; uint8_t cmd; uint8_t state; } aop_thresholds2_t;

/* BEEP_EVENT: one tone burst on the motherboard speaker (FPGA times SPK_A/SPK_B) */
typedef struct {
    uint64_t ts_us;           /* burst start */
    uint32_t dur_us;          /* tone on time */
    uint16_t freq_hz;         /* measured tone frequency, 0 = unknown */
    uint8_t  line;            /* 0 SPK_A, 1 SPK_B */
    uint8_t  reserved;
} aop_beep_t;

/* SERIAL_DATA (R57): characters the PC under test wrote to a COM port transmit register (DLAB = 0) or to the debug
 * port E9, captured passively on the ISA bus. Batched per port (<= 64 chars or 20 ms). Receive data is not visible. */
enum aop_serial_port { AOP_SER_COM1 = 0, AOP_SER_COM2, AOP_SER_COM3, AOP_SER_COM4, AOP_SER_E9, AOP_SER_PORTS };
typedef struct { uint64_t ts_us; uint8_t port; uint8_t count; uint16_t reserved; /* + count bytes */ } aop_serial_hdr_t;

/* ---- I/O watch + ROM snoop (monitor design v8+, fw-isa 0.1.20+) ----
 * IO_WATCH_CFG host->ISA (also sets the two POST ports). 4 matchers: a cycle matches when
 * ((SA9-0 ^ addr) & mask) == 0 and its strobe is enabled in rw (b0 reads, b1 writes); mask 0 = matcher off.
 * Defaults at every monitor start: 0 = CMOS 70h/71h r+w, 1 = LPT1 378h w, 2 = KBC 60h/64h w, 3 = LPT2 278h w;
 * POST ports 80h/80h; ROM snoop off (window F). rom_flags: b0 on, b1 clear the seen-map (one-shot).
 * IO_WATCH ISA->host: one matching cycle. ROM_DATA ISA->host: first reads of addresses in the window, batched. */
#define AOP_IOW_MATCHERS 4
typedef struct {
    uint16_t addr[AOP_IOW_MATCHERS], mask[AOP_IOW_MATCHERS];
    uint8_t  rw[AOP_IOW_MATCHERS];
    uint16_t post_port[2];
    uint8_t  rom_window;   /* A19-16 of the 64 KB window (0xF = F0000-FFFFF, 0xC = C0000-CFFFF) */
    uint8_t  rom_flags;
    uint8_t  rom_lmask, rom_lval;   /* v9: only addresses with ((A3-0 ^ lval) & lmask) == 0 (phase of a multi-boot dump) */
    uint16_t reserved;
} aop_io_watch_cfg_t;               /* fw 0.1.21 also accepts the 26-byte form without rom_lmask/lval */
typedef struct { uint64_t ts_us; uint16_t addr; uint8_t data; uint8_t flags; /* b0 read, b2:1 matcher */ } aop_io_watch_t;

/* ---- trigger in / out, 5 V probe, clock in (fw-isa 0.1.27) ----
 * Needs a board with these headers (TO CHECK: rev 21), or Rev 2.17 with monitor design v11, where J_X16 stands in, 3.3 V ONLY:
 * pin 1 clock in, 2 trigger in, 3 probe, 4 trigger out. TRIG_CFG host->ISA (empty = only ask); answered with TRIG_STATUS, which also comes about
 * once a second while AOP_TRF_REPORT is set. The I/O matchers and POST ports are those of IO_WATCH_CFG. */
#define AOP_TRS_POST_ANY   0x01u
#define AOP_TRS_POST_VALUE 0x02u  /* POST code equal to post_value */
#define AOP_TRS_IO(k)      (0x04u << (k))   /* I/O matcher k = 0-3 */
#define AOP_TRS_TRIG_IN    0x40u  /* trigger in rises */
#define AOP_TRS_INVERT     0x80u  /* output idles high */
#define AOP_TRF_OUTPUT     0x01u  /* output on (Rev 2.17: the pin is released otherwise; other boards: the output stays idle) */
#define AOP_TRF_REPORT     0x02u
#define AOP_TRF_FIRE       0x04u  /* one test pulse now */
typedef struct { uint8_t sources, post_value; uint16_t len_us; uint8_t flags, reserved[3]; } aop_trig_cfg_t;
#define AOP_TRL_TRIG_IN    0x01u  /* levels now */
#define AOP_TRL_PROBE      0x02u
#define AOP_TRL_TRIG_OUT   0x04u
#define AOP_TRL_PULSING    0x08u  /* the probe changed in the last second */
#define AOP_TRL_CLOCK      0x10u  /* clk_hz is a measurement */
typedef struct {
    uint8_t  supported;       /* 0 = this board or FPGA design has no trigger */
    uint8_t  levels;          /* AOP_TRL_* */
    uint16_t reserved;
    uint32_t clk_hz;          /* 0 = no clock; counted over one second */
    aop_trig_cfg_t cfg;       /* in use */
} aop_trig_status_t;
typedef struct { uint8_t window; uint8_t count; uint16_t reserved; /* + count x {addr lo, addr hi, data} */ } aop_rom_hdr_t;

/* ---- screen mirror (R9, monitor v10): text video memory rebuilt from the writes on the bus ----
 * SCREEN_CFG host->ISA. The card collects all the time; it sends only after a SCREEN_CFG with "send" set, until the host goes.
 * SCREEN_DATA ISA->host: header + count x group (only what changed). SCREEN_REGS ISA->host: CRT controller, on a change. */
enum aop_screen_cfg_flags { AOP_SCF_SEND = 1, AOP_SCF_RESEND = 2 /* all of it once more */, AOP_SCF_CLEAR = 4,
                            AOP_SCF_X16 = 8 /* odd bytes from SD8-15 / SBHE# on the 16-bit header */ };
typedef struct { uint8_t flags; uint8_t window; /* 0 = B8000 colour, 1 = B0000 mono */ uint16_t reserved; } aop_screen_cfg_t;
typedef struct { uint8_t window; uint8_t count; uint16_t reserved; } aop_screen_hdr_t;
#pragma pack(push, 1)
typedef struct { uint16_t group; /* byte offset / 4 */ uint8_t mask; /* b0-3: byte known */ uint8_t data[4]; } aop_screen_group_t;
#pragma pack(pop)
enum { AOP_SCR_K_GC6 = 25 };
enum aop_screen_flags { AOP_SCS_ON = 1 /* monitor v10+ is collecting */, AOP_SCS_MONO = 2 /* last CRTC write was 3B4/3B5 */ };
typedef struct {
    uint8_t  flags, window, crtc[25], gc6;   /* CRT controller registers 0-18h, graphics controller register 6 */
    uint32_t known;                          /* b0-24 crtc, b25 gc6: written since the monitor started */
} aop_screen_regs_t;

/* ---- fast capture stream (rev 15: USB 2.0 and Ethernet, format in PROTOCOL.md section 7) ----
 * STREAM_CFG host->ISA sets it up; an empty payload only asks. Answer: STREAM_STATUS. */
enum aop_stream_src { AOP_STS_LINES = 1 /* every change of the masked lines */, AOP_STS_SENSE = 2 /* sense board UART */, AOP_STS_CYCLES = 4,
                      AOP_STS_AUDIO = 8 };
enum aop_stream_dst { AOP_STD_USB = 1, AOP_STD_NET = 2 };
enum aop_stream_flags { AOP_STF_MASK = 1 /* use mask[] */, AOP_STF_IP = 2 /* use ip[] and port */, AOP_STF_CLEAR = 4 /* clear the overflow flags */ };
typedef struct {
    uint8_t  sources, dest, kinds;   /* kinds: b0 I/O, b1 memory, b2 DMA, b3 refresh cycles */
    uint8_t  flags;
    uint8_t  mask[12];               /* lines 0-95, bit 0 of byte 0 = SA0 (PROTOCOL.md 6.2) */
    uint8_t  ip[4];
    uint16_t port;
} aop_stream_cfg_t;
typedef struct {
    uint8_t  gateware;               /* 0 = FPGA not running */
    uint8_t  sources, dest, kinds;
    uint8_t  usb;                    /* b0 set up by a PC, b1 high speed, b2 suspended */
    uint8_t  net;                    /* b0 link, b1 1000 Mbit/s, b2 full duplex, b3 PHY answers, b4 a PC is subscribed */
    int8_t   rx_phase;
    uint8_t  flags;                  /* b0 records dropped, b1 sense bytes lost */
    uint32_t drops, datagrams;
    uint16_t rx_good, rx_bad;
    uint8_t  mac[6], ip[4];
    uint16_t port;
} aop_stream_status_t;

/* ---- the card's own Ethernet address (firmware 0.1.32, FPGA design 8) ----
 * NET_CFG (empty = only ask) sets and keeps it; answered with NET_STATUS (same seq), which also comes by itself when something changes. Until DHCP has
 * answered, and when nobody does, the card uses 169.254.x.y from its serial number, so a direct cable works without any setup.
 * On the network: the 16 bytes "ISA15ASK" + 8 (any) as UDP to the card's port, broadcast or not, are answered with "ISA15IAM" + aop_net_status_t. Only
 * asking is possible that way: nothing on the network can change the card. */
enum aop_net_mode { AOP_NM_AUTO = 0 /* DHCP */, AOP_NM_FIXED = 1 };
typedef struct {
    uint8_t mode, reserved[3];               /* enum aop_net_mode */
    uint8_t ip[4], mask[4], gateway[4], dns[4];   /* used with AOP_NM_FIXED; gateway and dns 0 = none */
    char    name[16];                        /* given to the DHCP server: letters, digits, '-'; NUL terminated, empty = BUSRANGER */
} aop_net_cfg_t;
enum aop_net_state { AOP_NS_OFF = 0 /* PC off or no FPGA design */, AOP_NS_NO_CABLE, AOP_NS_SLOW /* link below 1000 Mbit/s: this card can't use it */, AOP_NS_ASKING /* DHCP */,
                     AOP_NS_DHCP /* address from the network */, AOP_NS_FIXED, AOP_NS_SELF /* nobody answered: 169.254.x.y, still asking now and then */,
                     AOP_NS_OLD /* FPGA design before 8: no DHCP, address as set or 169.254.x.y */, AOP_NS_NO_PHY };
enum aop_net_err { AOP_NE_OK = 0, AOP_NE_IP, AOP_NE_MASK, AOP_NE_GATEWAY, AOP_NE_NAME, AOP_NE_DNS };   /* not taken, nothing changed */
typedef struct {
    uint8_t  err, state, speed /* 0 none, 1 = 10, 2 = 100, 3 = 1000 Mbit/s */, wifi_state /* enum aop_wifi_state, FF = no radio */;
    aop_net_cfg_t cfg;
    uint8_t  ip[4], mask[4], gateway[4], dns[4], server[4];   /* in use now; server = who gave the address */
    uint8_t  mac[6], wifi_ip[4];
    uint32_t lease_s;                        /* left, FFFFFFFF = for ever or not from DHCP */
} aop_net_status_t;

/* ---- graphics card design (rev 15.1, docs/software/ET4000_GRAPHICS.md) ----
 * GFX_CMD host->ISA, answered with GFX_STATUS (same seq). The video BIOS image arrives with FW_BEGIN / CHUNK / END, target 2. */
#define AOP_GFX_BIOS_SIZE 32768u
enum aop_gfx_op { AOP_GX_STATUS = 0, AOP_GX_ON /* start now and with the PC from now on; resets the PC */, AOP_GX_OFF };
enum aop_gfx_flags { AOP_GXF_ON = 1 /* starts with the PC (kept in flash) */, AOP_GXF_BUS8 = 2 /* no 16-bit memory cycles (kept) */,
                     AOP_GXF_DRIVE = 4 /* status only: the slot may be driven now */ };
enum aop_gfx_state { AOP_GXS_NO_DESIGN = 0 /* PC off, or the FPGA holds another design */, AOP_GXS_OFF, AOP_GXS_RUNNING };
enum aop_gfx_err { AOP_GXE_OK = 0, AOP_GXE_NO_DESIGN, AOP_GXE_NO_IMAGE, AOP_GXE_LOAD, AOP_GXE_MEMORY /* U_RAM missing or faulty */, AOP_GXE_DRIVE,
                   AOP_GXE_LOST /* stopped by itself: the FPGA no longer answered */ };
typedef struct { uint8_t op, flags; uint16_t reserved; } aop_gfx_cmd_t;
typedef struct {
    uint8_t  err, state, flags, gateware;
    uint32_t size, crc32;                    /* stored video BIOS image, 0 = none */
    uint16_t loaded;                         /* bytes in the card's memory chip */
    uint8_t  frames, reserved;               /* counts vertical retraces */
} aop_gfx_status_t;
/* The card keeps up to 8 video BIOSes. FW_BEGIN's reserved[0] = place to store in (0-7, older programs send 0). Place 0 must be filled: it is the one to
 * fall back to. VBIOS_CMD (empty = only ask) is answered with VBIOS_LIST (same seq). A chosen one gets one start: if the PC does not get as far as its
 * option ROMs with it, the earlier one is back at the next power-on. Only with the card's boot ROM on (AOP_SD_HDD or AOP_SD_CARDBIOS), which reports it;
 * without it the choice simply stays. */
#define AOP_VBIOS_PLACES 8u
enum aop_vbios_op { AOP_VB_LIST = 0, AOP_VB_NAME, AOP_VB_DELETE, AOP_VB_CHOOSE };
typedef struct { uint8_t op, slot, reserved[2]; char name[24]; } aop_vbios_cmd_t;
typedef struct {
    uint8_t err /* 1 = no such image, 2 = in use */, chosen, loaded /* FF = none */, places;
    struct { uint32_t crc32; char name[24]; } slot[AOP_VBIOS_PLACES];   /* crc32 and name 0 = empty */
} aop_vbios_list_t;
/* The lines of the card BIOS's menu that no other message has. MENU_CFG (empty = only ask) sets and keeps them, from the PC's next start on; answered with
 * MENU_STATUS (same seq). */
typedef struct {
    uint8_t boot;     /* 0 A: then the card's disk, 1 the card's disk then A:, 2 as the PC's BIOS decides */
    uint8_t place;    /* card's disk: 0 as HDD_MOUNT says, 1 first, 2 behind the PC's own */
    uint8_t screens;  /* b0 no card BIOS screen, b1 no video BIOS screen */
    uint8_t reserved;
} aop_menu_cfg_t;
enum aop_menu_flags { AOP_MF_ON = 1 /* card BIOS on (AOP_SD_CARDBIOS) */, AOP_MF_BACK = 2 /* the video BIOS chosen last did not start the PC: the earlier one is back */,
                      AOP_MF_TRIAL = 4 /* the chosen one has not started the PC yet */ };
typedef struct { uint8_t err /* 1 = value not possible, nothing changed */, flags, reserved[2]; aop_menu_cfg_t cfg; } aop_menu_status_t;
/* MENU_KEY {key u8} (host -> ISA, no answer): for the card BIOS's menu, 'X' opens it, 1 up, 2 down, 3 left, 4 right, 5 Enter, 6 Esc. Only taken until a
 * key comes from the PC's own keyboard port. */

/* ---- slot devices of the rev 15 debug design: the card as a serial port, floppy controller and ROM ----
 * They DRIVE the slot. Off until SLOT_CFG switches them on, and off again when RP1 restarts; a PC power cycle keeps them.
 * SLOT_CFG (empty = only ask), SLOT_ROM and DISK_MOUNT are answered with SLOT_STATUS (same seq). Disk images stay on the host: the card asks for
 * sectors with DISK_READ (answer: one DISK_DATA per sector) and hands over written ones with DISK_WRITE (answer: DISK_DONE). It repeats an
 * unanswered request, and gives up after AOP_DISK_TIMEOUT_MS. */
#define AOP_DISK_TIMEOUT_MS 1500u
#define AOP_SLOT_ROM_SIZE   8192u
enum aop_slot_dev { AOP_SD_COM = 1, AOP_SD_FLOPPY = 2, AOP_SD_ROM = 4, AOP_SD_HDD = 8 /* hard disk with its own option ROM; not together with AOP_SD_ROM */,
                    AOP_SD_CARDBIOS = 16 /* start-up picture and menu, in the same option ROM; not together with AOP_SD_ROM either */ };
enum aop_slot_opt { AOP_SO_DIR3F7 = 1 /* also answer reads of 3F7 (disk change). Off if an old hard disk card answers there too */,
                    AOP_SO_FDC370 = 2 /* floppy controller at 370 instead of 3F0 */, AOP_SO_FASTDMA = 4 /* 2 us per byte instead of 15 */,
                    AOP_SO_MOUSE = 8 /* the serial port is a Microsoft mouse, moved with MOUSE; SLOT_COM does nothing then */ };
typedef struct {
    uint8_t  devices, options;               /* enum aop_slot_dev, aop_slot_opt */
    uint8_t  com_port;                       /* 0 = 3F8, 1 = 2F8, 2 = 3E8, 3 = 2E8 */
    uint8_t  com_irq, fdc_irq;               /* 3-7, 9 or 10-12, 14, 15; 0 = none. Not both in one of these two groups (they share a level) */
    uint8_t  hdd_port;                       /* hard disk mailbox, 4 ports: 0 = 300, 1 = 320, 2 = 340, 3 = 360 */
    uint16_t rom_seg;                        /* C800-EE00 in steps of 200 (8 KB); with the hard disk 0 = C800 */
} aop_slot_cfg_t;
enum aop_slot_err { AOP_SE_OK = 0, AOP_SE_NO_DESIGN /* PC off, FPGA not loaded or an older design */, AOP_SE_BAD, AOP_SE_IRQ /* both in one group */,
                    AOP_SE_ROM /* no valid ROM image loaded */, AOP_SE_DRIVE /* slot drive refused */,
                    AOP_SE_OLD /* this FPGA design has no hard disk: version 7 needed */ };
typedef struct {
    uint8_t  err;
    uint8_t  running;                        /* 1 = the card drives the slot when it is addressed */
    aop_slot_cfg_t cfg;                      /* what was asked for */
    uint8_t  com_lines;                      /* b0 DTR, b1 RTS, b3 interrupt on: set by the PC program */
    uint8_t  motors;                         /* b0-3: motor of the drive on */
    uint8_t  cyl[2];                         /* where the heads are */
    uint32_t reads, writes, errors;          /* sectors since the start; commands that ended in an error */
} aop_slot_status_t;
/* SLOT_ROM {offset u16, bytes}: image into the card's RAM, offset 0 starts a new one; needs 55 AA, a size of 8 KB or less and checksum 0. */
/* SLOT_COM both ways: aop_slot_com_t + bytes. ISA->host: room = bytes the card can take now.
 * The card answers every host frame (same seq); the host sends the next one only after that answer and never more bytes than its room. */
typedef struct { uint16_t room; } aop_slot_com_t;
/* MOUSE (host -> ISA, no answer): movement since the last one, right and down are positive. The card adds up what the PC has not fetched yet.
 * It works once a mouse driver runs in the PC: com_lines b0 and b1 in SLOT_STATUS are then both 1. */
typedef struct { int16_t dx, dy; uint8_t buttons /* b0 left, b1 right */, reserved[3]; } aop_mouse_t;
/* SLOT_CFG: a device whose own settings stay the same goes on without a break when another one is changed. Refused settings change nothing:
 * err is set, and running and cfg show what is still on. */
/* SLOT_SAVE {on u8}, answered with SLOT_STATUS: 1 = keep the present SLOT_CFG in the card and switch it on with every start, 0 = forget it.
 * With a hard disk in it, the PC then waits at its start up to 20 s for the host to mount the image (a key skips that). */
enum aop_disk_flags { AOP_DF_PRESENT = 1, AOP_DF_READONLY = 2, AOP_DF_40IN80 = 4 /* 40-track disk in an 80-track (1.2 MB) drive */ };
typedef struct { uint8_t unit /* 0, 1 */, flags, cyls, heads, spt, reserved; } aop_disk_mount_t;
typedef struct { uint8_t unit, count; uint16_t lba; } aop_disk_read_t;
typedef struct { uint8_t unit, status /* 0 = good, then 512 bytes follow */; uint16_t lba; } aop_disk_data_t;   /* DISK_DATA, DISK_WRITE and DISK_DONE */

/* ---- hard disk of the slot devices (FPGA design version 7 on) ----
 * The PC sees it through the card's option ROM as a BIOS drive (INT 13h). The image stays on the host, as with the floppies.
 * HDD_MOUNT (empty = only ask) is answered with HDD_STATUS (same seq). The card asks with HDD_READ (answer: one HDD_DATA per sector, any order) and hands
 * over written sectors with HDD_WRITE (answer: HDD_DONE each, sent only when the sector is safe with the host). It repeats an unanswered request every
 * 300 ms and gives up after AOP_DISK_TIMEOUT_MS. The PC's write ends only after every HDD_DONE.
 * DOS keeps parts of the disk in memory: never change or swap an image while in_use is 1. */
enum aop_hdd_flags { AOP_HF_PRESENT = 1, AOP_HF_READONLY = 2, AOP_HF_BEHIND = 4 /* after the PC's own hard disks; without it the disk is C: and the others move up */,
                     AOP_HF_FORCE = 8 /* swap even if in use */ };
enum aop_hdd_err { AOP_HE_OK = 0, AOP_HE_BAD /* size or geometry not possible */, AOP_HE_IN_USE /* another image is in use by the PC */ };
typedef struct {
    uint8_t  flags, heads, spt, reserved;    /* 1-255 heads, 1-63 sectors per track */
    uint16_t cyls, reserved2;                /* 1-1024 */
    uint32_t sectors;                        /* size of the image; at least cyls * heads * spt, which is what the PC sees of it */
    uint32_t id;                             /* any number that stands for this image: the same one may be mounted again while in use (host program restarted) */
} aop_hdd_mount_t;
typedef struct {
    uint8_t  err, running;                   /* running: the mailbox and the option ROM answer in the slot (SLOT_CFG) */
    uint8_t  in_use;                         /* the PC has read or written since it started */
    uint8_t  busy;                           /* a command is going on now: activity light */
    aop_hdd_mount_t disk;
    uint32_t reads, writes, errors;          /* sectors since the start of the card; commands that ended in an error */
    uint32_t last_lba;
} aop_hdd_status_t;
typedef struct { uint32_t lba; uint16_t count, reserved; } aop_hdd_read_t;
typedef struct { uint32_t lba; uint8_t status /* 0 = good */, reserved[3]; } aop_hdd_data_t;    /* HDD_DATA and HDD_WRITE: then 512 bytes; HDD_DONE */

/* ---- BIOS ROM emulator (rev 15, node BIOS) ----
 * Every ROMEMU_CMD, ROMEMU_DATA (host -> emulator: image bytes) and an unusable ROMEMU_READ is answered with ROMEMU_STATUS (same seq).
 * ROMEMU_READ {offset, len} is answered with ROMEMU_DATA {offset, bytes}. ROMEMU_WRITES: writes the PC made to the socket (event). */
enum aop_romemu_op {
    AOP_RE_STATUS = 0,
    AOP_RE_CONFIG,          /* size, kind, flags, sector_log2, mfr, dev */
    AOP_RE_ARM,             /* take the socket over as soon as the PC's ROM supply is there; needs an image whose CRC-32 = crc32 */
    AOP_RE_DISARM,          /* outputs off, the real chip answers again */
    AOP_RE_DUMP,            /* PC off only: power the real chip from the card and read `size` bytes into the image */
    AOP_RE_SAVE,            /* image and settings to the module's flash */
    AOP_RE_LOAD             /* and back */
};
enum aop_romemu_kind { AOP_RK_ROM = 0 /* writes are ignored */, AOP_RK_BYTE /* 29F / 39SF: AA 55 A0, one byte */,
                       AOP_RK_PAGE /* 29C / 29EE: AA 55 A0, 128 bytes */, AOP_RK_INTEL /* 28F */ };
enum aop_romemu_flags { AOP_RF_AUTO = 1 /* load and arm at power-up */, AOP_RF_REPORT = 2 /* report writes */ };
enum aop_romemu_state { AOP_RS_IDLE = 0, AOP_RS_WAIT /* armed, no supply on the socket */, AOP_RS_ON, AOP_RS_DUMPING };
enum aop_romemu_err { AOP_RX_OK = 0, AOP_RX_SIZE, AOP_RX_CRC, AOP_RX_BUSY, AOP_RX_PC_ON /* socket has a supply */, AOP_RX_NO_IMAGE, AOP_RX_UNSTABLE /* two reads differ */,
                      AOP_RX_FLASH,
                      /* only from FLOPPY_CMD: */
                      AOP_RX_NOT_ON /* send ON first */, AOP_RX_REFUSED /* not in this mode, line or key */, AOP_RX_PROTECTED /* disk is write protected */,
                      AOP_RX_NO_INDEX /* no turning disk seen */, AOP_RX_NO_TRACK0 /* 90 steps and no track 0 */, AOP_RX_ADAPTOR /* lines don't look like the adaptor */,
                      AOP_RX_SILENT /* switched off: no command for 3 s */ };
#define AOP_ROMEMU_MAX (256u * 1024u)
typedef struct {
    uint8_t  op, kind, flags, sector_log2;   /* sector 12 = 4 KB, 16 = 64 KB */
    uint8_t  mfr, dev;                       /* what the flash ID command answers */
    uint16_t reserved;
    uint32_t size;                           /* 8 KB - 256 KB, power of two */
    uint32_t crc32;
} aop_romemu_cmd_t;
typedef struct {
    uint8_t  err, state;
    uint8_t  kind, flags, sector_log2, mfr, dev, saved;
    uint32_t size, crc32;                    /* crc32: of the image now (writes by the PC change it) */
    uint32_t writes, lost, changed;          /* write cycles seen, not reported, image bytes changed */
    uint16_t socket_mv, slot_mv;
} aop_romemu_status_t;
typedef struct { uint32_t offset; /* followed by data, max 1008 bytes */ } aop_romemu_data_t;
typedef struct { uint32_t offset; uint32_t len; } aop_romemu_read_t;
/* ROMEMU_WRITES payload: uint32_t each, address in bits 19:0, data in bits 31:24 */

/* ---- floppy drive emulator (rev 15, node BIOS, with the floppy emulator adaptor instead of a BIOS plug) ----
 * Excludes the ROM emulator: both use the same memory. The image is kept in the module's flash; sectors the PC writes go there when the motor stops.
 * FDRIVE_CMD and FDRIVE_DATA (offset u32 + bytes, in order from 0) are answered with FDRIVE_STATUS. FDRIVE_READ {offset, len}: answer FDRIVE_DATA.
 * err: enum aop_romemu_err. AOP_RX_PC_ON = a BIOS socket with a supply is connected, not the floppy adaptor. */
enum aop_fdrive_op { AOP_FX_STATUS = 0, AOP_FX_BEGIN /* cyls, heads, spt, size */, AOP_FX_END /* crc32 */, AOP_FX_ON /* unit, flags */, AOP_FX_OFF };
enum aop_fdrive_flags { AOP_FF_READONLY = 1, AOP_FF_AUTO = 2 /* on at power-up; set and cleared with ON, cleared with OFF */ };
typedef struct {
    uint8_t  op, unit /* 0 = A (after the cable twist), 1 = B */, flags, cyls, heads, spt;
    uint16_t reserved;
    uint32_t size, crc32;
} aop_fdrive_cmd_t;
typedef struct {
    uint8_t  err, on, unit, flags, cyls, heads, spt;
    uint8_t  cyl;                            /* where the heads are */
    uint32_t size, crc32;                    /* as uploaded, 0 = no image */
    uint32_t reads, writes, lost;            /* tracks prepared; sectors written by the PC; writes that could not be understood or came too early */
    uint16_t dirty;                          /* 4 KB blocks not in flash yet */
    uint8_t  lines, reserved;                /* b0 selected, b1 motor */
} aop_fdrive_status_t;

/* ---- floppy drive by hand (rev 15 and later, node BIOS, fw-rom 0.3) ----
 * Module on Board 2: controller adaptor rev B (mode 1, the card drives a real drive) or tap rev B (mode 2, the card only listens between a PC and
 * its drive). Excludes the ROM emulator and the floppy drive emulator. Every FLOPPY_CMD is answered with FLOPPY_LINES; the same message also comes
 * unasked every 100 ms while on, and once more when it switched itself off. err: enum aop_romemu_err; in the unasked messages it is the
 * result of the last STEP / TRACK0 / WRITE, which go on after their answer (BUSY for commands that would disturb them).
 * While on, any FLOPPY_CMD (STATUS is enough) has to come every 3 s, or all lines are released. */
enum aop_floppy_op { AOP_FO_STATUS = 0, AOP_FO_ON /* mode */, AOP_FO_OFF, AOP_FO_SET /* mask, lines */, AOP_FO_STEP /* steps 1-90, step_us, flags */,
                     AOP_FO_TRACK0 /* step_us; gives up after 90 steps */, AOP_FO_WRITE /* key; write gate from index to index: ERASES the track */ };
enum aop_floppy_mode { AOP_FM_OFF = 0, AOP_FM_CONTROLLER = 1, AOP_FM_TAP = 2 };
enum aop_floppy_flags { AOP_FLF_IN = 1 /* STEP: towards the middle, higher track numbers */ };
enum aop_floppy_line {   /* bits of lines, mask, changed; 1 = active (the wire is low). 0-9 to the drive, 10-14 from it */
    AOP_FL_DENSITY = 1 << 0, AOP_FL_MOTOR_A = 1 << 1, AOP_FL_SELECT_B = 1 << 2, AOP_FL_SELECT_A = 1 << 3, AOP_FL_MOTOR_B = 1 << 4,
    AOP_FL_DIR = 1 << 5, AOP_FL_STEP = 1 << 6, AOP_FL_WDATA = 1 << 7, AOP_FL_WGATE = 1 << 8, AOP_FL_SIDE1 = 1 << 9,
    AOP_FL_INDEX = 1 << 10, AOP_FL_TRACK0 = 1 << 11, AOP_FL_WPROT = 1 << 12, AOP_FL_RDATA = 1 << 13, AOP_FL_DSKCHG = 1 << 14 };
#define AOP_FLOPPY_WRITE_KEY 0x45544952u
typedef struct {
    uint8_t  op, mode, flags, pct /* 0 */;
    uint16_t mask, lines;                    /* SET: WDATA and WGATE are refused */
    uint16_t steps, step_us;                 /* step_us 1000-65535, 0 = 6000 */
    uint32_t key;
} aop_floppy_cmd_t;
typedef struct {
    uint8_t  err, on, mode, supported;       /* supported: b0 controller, b1 tap */
    uint16_t lines, changed;                 /* changed: any edge since the last FLOPPY_LINES, also ones shorter than 100 ms */
    int16_t  cyl;                            /* -1 = unknown until track 0 was seen; also after a change of drive */
    uint16_t rpm_x10;                        /* 0 = no index pulses */
    uint32_t steps, rd_pulses;               /* steps since ON; read data pulses in the last full turn */
} aop_floppy_lines_t;

/* Recording (fw-rom 0.4), in both modes while FLOPPY_CMD is on; keep sending FLOPPY_CMD STATUS, the 3 s rule stays.
 * FLOPPY_REC is answered with FLOPPY_REC_STATUS, which also comes unasked at the trigger and at the end. The recording stays readable, also after
 * OFF, until the next ARM or until the BIOS or floppy drive emulator needs the memory. ARM throws away a BIOS image that is only in the module's RAM.
 * FLOPPY_REC_READ is aop_romemu_read_t {offset, len <= 1008} in 0..bytes, answered with FLOPPY_REC_DATA {offset u32, bytes}, or a FLOPPY_REC_STATUS
 * with an error. Decode the whole recording with aop_floppyrec_decode(). */
enum aop_frec_op { AOP_FR_STATUS = 0, AOP_FR_ARM, AOP_FR_STOP /* keeps what is there */, AOP_FR_NOW /* trigger now */ };
enum aop_frec_state { AOP_FRS_NONE = 0, AOP_FRS_ARMED, AOP_FRS_TRIGGERED, AOP_FRS_DONE };
enum aop_frec_flags { AOP_FRF_BUS = 1 /* also a pulse on the card's trigger out, which the bus capture sees; answered by FLOPPY_SYNC */ };
#define AOP_FREC_UNIT_NS 20u
#define AOP_FREC_BLOCK   1024u
#define AOP_FREC_BLOCKS  256u
#define AOP_FREC_WINDOW_MAX 20000000u
typedef struct {
    uint8_t  op, pre_pct /* 0-90: share of window and memory kept for before the trigger */, flags, reserved;
    uint16_t on_active, on_release;          /* trigger: a line becomes active / is released; several = any of them */
    uint16_t need_mask, need_lines;          /* only while these lines have these levels, e.g. SELECT_A and SIDE1 */
    uint16_t record;                         /* lines to record. RDATA, WDATA: pulses only, and only outside / during WGATE */
    int16_t  cyl;                            /* only while the heads are on this track, -1 = any. Up to 0.1 ms behind a step */
    uint16_t nth, reserved2;                 /* the nth such event, 0 = 1 */
    uint32_t window_us;                      /* 1000 to AOP_FREC_WINDOW_MAX, before and after together */
} aop_floppy_rec_t;
typedef struct {
    uint8_t  err, state, pre_pct, flags;
    uint16_t unit_ns, why;                   /* why: lines whose edge was the trigger, 0 = NOW */
    uint32_t bytes;                          /* to read, whole blocks */
    uint32_t window_us;
    uint64_t t_start, t_trig, t_end;         /* units since ARM. The start may be earlier than the window needs: cut it off */
    uint32_t lost;                           /* read data pulses the hardware counter saw and the recording did not */
    uint8_t  full, reserved[3];              /* 1 = memory was full before the window ended */
} aop_floppy_rec_status_t;
typedef struct {                             /* node ISA, after a trigger with AOP_FRF_BUS */
    uint8_t  err;                            /* 0 = TRIG_OUT pulsed, 1 = the FPGA design or board has no trigger out */
    uint8_t  reserved[3];
    uint32_t delay_ns;                       /* the pulse on TRIG_OUT came this much after the floppy trigger (+-5 us, TO CHECK) */
} aop_floppy_sync_t;
/* A recording = blocks of AOP_FREC_BLOCK bytes, oldest first, each {u64 time, u32 number, u16 lines, u16 used} and 504 words u16, "used" of them valid.
 *   0ttt tttt tttt tttt              a data pulse t units after the event before it: RDATA, or WDATA while WGATE is active
 *   1ttt tttt tttt tttt  0lll....    line change t units later, lines after it
 *   1ttt tttt tttt tttt  1hhh.... l  the same, t + (h << 15) units
 * The first event of a block counts from the block's time. */
typedef struct { uint64_t t; uint32_t seq; uint16_t lines, used; } aop_frec_block_t;
enum aop_frec_kind { AOP_FRK_START = 0 /* lines at the start of a block */, AOP_FRK_CHANGE, AOP_FRK_RDATA, AOP_FRK_WDATA };
typedef void (*aop_frec_cb)(void *ctx, uint64_t t, uint16_t lines, uint8_t kind);
int aop_floppyrec_decode(const uint8_t *data, uint32_t bytes, aop_frec_cb cb, void *ctx);   /* number of events, -1 = damaged */

/* ---- logic analyser / pin capture (REQUESTS R4, R5) ----
 * Pin ids = index in the app's ISA signal table (app/src/isasignals.cpp), max 128. */
enum aop_capture_mode { AOP_CAP_STREAM_EDGES = 0, AOP_CAP_STREAM_RAW = 1, AOP_CAP_TRIGGERED = 2 };
enum aop_trigger_edge { AOP_TRIG_NONE = 0, AOP_TRIG_RISING = 1, AOP_TRIG_FALLING = 2, AOP_TRIG_ANY = 3 };
typedef struct {
    uint64_t pin_mask[2];      /* selected pins */
    uint32_t period_ns;        /* sample period (10 ns minimum); 0 = one sample per bus command strobe */
    uint8_t  mode;             /* enum aop_capture_mode */
    uint8_t  trig_pin;         /* triggered mode */
    uint8_t  trig_edge;        /* enum aop_trigger_edge */
    uint8_t  pre_trigger_pct;  /* 0-100 */
    uint32_t window_ns;        /* triggered mode: total capture window */
    uint32_t addr_mask;        /* triggered mode, optional (0 = off): trigger only when (SA0-19 ^ addr_value) & mask == 0 */
    uint32_t addr_value;       /*   e.g. mask 0x3FF, value 0x080 + IOW falling = a port-80 write (FPGA monitor v3) */
} aop_capture_cfg_t;

/* EDGE_STREAM payload: header + records. Record = 4 bytes: dt (ticks of period_ns since previous record),
 * pin, level. dt overflow: record with pin 0xFF adds 65535 ticks and carries no edge.
 * The first record of a stream with flags bit0 set is a snapshot: dt=0, one record per selected pin. */
typedef struct {
    uint64_t t0_ns;            /* device time of the tick before the first record (same clock as ts_us * 1000) */
    uint32_t period_ns;
    uint16_t count;
    uint8_t  flags;            /* bit0 snapshot, bit1 data lost before this block, bit2 end of triggered capture */
    uint8_t  reserved;
} aop_edge_hdr_t;
typedef struct { uint16_t dt; uint8_t pin; uint8_t level; } aop_edge_t;

/* ---- radio (ESP32-C3, node 0x03) ---- */
#define AOP_RADIO_BAUD       921600u   /* card UART1 <-> C3 */
/* WIFI_SCAN (host -> radio). Empty payload = defaults. Answer: one WIFI_AP per network, then WIFI_SCAN_DONE. */
typedef struct { uint8_t passive; uint8_t reserved; uint16_t ms_per_channel; /* 0 = 300 */ } aop_wifi_scan_t;
typedef struct {
    uint16_t index, count;
    int8_t   rssi_dbm;
    uint8_t  channel;
    uint8_t  auth;            /* ESP-IDF wifi_auth_mode_t: 0 open, 1 WEP, 2 WPA, 3 WPA2, 4 WPA/WPA2, 6 WPA3, 7 WPA2/WPA3 */
    uint8_t  bssid[6];
    uint8_t  ssid_len;        /* 0 = hidden */
    char     ssid[32];        /* not NUL terminated */
} aop_wifi_ap_t;
enum aop_wifi_scan_status { AOP_WSS_OK = 0, AOP_WSS_FAILED = 1, AOP_WSS_BUSY = 2 };
typedef struct { uint8_t status; uint8_t reserved; uint16_t count; uint32_t ms; } aop_wifi_scan_done_t;
/* WIFI_STATUS: empty request, this answer. */
enum aop_wifi_state { AOP_WS_OFF = 0, AOP_WS_SCANNING = 1, AOP_WS_KBD_LINK = 2 /* on, for the adapter; no network */,
                      AOP_WS_JOINING = 3, AOP_WS_JOINED = 4 /* fw-radio 0.3 on, see WIFI_CFG */ };
typedef struct {
    uint8_t  state;           /* enum aop_wifi_state */
    uint8_t  channel;         /* 0 = Wi-Fi off */
    int8_t   rssi_dbm;        /* 0 = not joined */
    uint8_t  ssid_len;
    char     ssid[32];
    uint8_t  ip[4];
    uint16_t last_scan_count; /* 0xFFFF = no scan since the start */
    uint16_t reset_reason;    /* ESP-IDF esp_reset_reason_t */
    uint32_t uptime_s, free_heap;
} aop_wifi_status_t;

/* WIFI_CFG host -> radio (empty = only ask), answered with WIFI_NET (same seq), which is also sent by itself on changes (to the card). Kept in the ESP32. The password goes in
 * and never comes out: WIFI_NET only says that there is one. */
enum aop_wifi_op { AOP_WO_ASK = 0, AOP_WO_JOIN /* this network, now and at every start */, AOP_WO_OFF, AOP_WO_ON, AOP_WO_FORGET, AOP_WO_ADDRESS /* only mode and addresses */ };
typedef struct {
    uint8_t op, mode;         /* enum aop_wifi_op, enum aop_net_mode */
    uint8_t ssid_len, pass_len;   /* pass_len 0 = open network, 8-63 */
    char    ssid[32], pass[64];
    uint8_t ip[4], mask[4], gateway[4], dns[4];
} aop_wifi_cfg_t;
enum aop_wifi_why { AOP_WY_OK = 0, AOP_WY_NOT_FOUND, AOP_WY_PASSWORD, AOP_WY_NO_ADDRESS, AOP_WY_LOST, AOP_WY_BAD /* values not possible, nothing changed */ };
typedef struct {
    uint8_t state, why, on, mode;    /* enum aop_wifi_state; aop_wifi_why of the last try; wanted on; aop_net_mode */
    uint8_t channel; int8_t rssi_dbm; uint8_t has_pass, ssid_len;
    char    ssid[32];
    uint8_t ip[4], mask[4], gateway[4], dns[4], mac[6], reserved[2];
} aop_wifi_net_t;
/* Bluetooth Low Energy (the ESP32-C3 has no classic Bluetooth): one keyboard, which types on the PC under test through the keyboard module.
 * BT_CMD (empty = only ask) is answered with BT_STATUS (same seq), which is also sent by itself on changes (to the card). A search gives one BT_DEVICE each, then BT_DONE. */
enum aop_bt_op { AOP_BO_ASK = 0, AOP_BO_ON, AOP_BO_OFF, AOP_BO_SEARCH /* 8 s */, AOP_BO_PAIR /* addr, type, name from BT_DEVICE; kept */, AOP_BO_FORGET };
typedef struct { uint8_t op, type, addr[6]; char name[24]; } aop_bt_cmd_t;
enum aop_bt_state { AOP_BS_OFF = 0, AOP_BS_ON /* nothing paired */, AOP_BS_SEARCHING, AOP_BS_WAITING /* for the paired keyboard */, AOP_BS_PAIRING, AOP_BS_CONNECTED };
enum aop_bt_err { AOP_BE_OK = 0, AOP_BE_BUSY, AOP_BE_CONNECT, AOP_BE_PAIR, AOP_BE_NO_KEYBOARD /* it has no keys we understand */, AOP_BE_RADIO };
typedef struct {
    uint8_t  err, state, paired, battery;    /* battery in %, FF = not told */
    uint32_t passkey;                        /* not 0: type these six digits (with leading zeros) and Enter on the Bluetooth keyboard */
    uint8_t  type, addr[6]; int8_t rssi_dbm;
    char     name[24];                       /* NUL terminated */
} aop_bt_status_t;
enum aop_bt_kind { AOP_BK_OTHER = 0, AOP_BK_KEYBOARD = 1, AOP_BK_MOUSE = 2 };
typedef struct { uint8_t index, kind, type, addr[6]; int8_t rssi_dbm; char name[24]; } aop_bt_device_t;
typedef struct { uint8_t err, count; } aop_bt_done_t;

/* ---- keyboard for the PC under test (R59) ----
 * The whole key state is sent, on every change and every 300 ms while a key is down. No report for 1 s releases all
 * keys, so a lost link cannot leave a key stuck. Every report is answered with KBD_STATUS. */
enum aop_kbd_mode { AOP_KBD_OFF = 0 /* release all, link off */, AOP_KBD_ADAPTER = 1, AOP_KBD_TEST = 2 /* only answer the codes */ };
#define AOP_KBD_KEYS 10u
#define AOP_KBD_TIMEOUT_MS 1000u
typedef struct {
    uint8_t mode;             /* enum aop_kbd_mode */
    uint8_t set;              /* 0 = the adapter finds out (firmware 0.2 on), 1 = XT, 2 = AT / PS/2 */
    uint8_t seq;              /* echoed in KBD_STATUS */
    uint8_t mods;             /* HID usages 0xE0..0xE7: left Ctrl, Shift, Alt, Win, right ... */
    uint8_t nkeys;
    uint8_t keys[AOP_KBD_KEYS];   /* HID usages (page 7) of the keys that are down */
} aop_kbd_report_t;
enum aop_kbd_link { AOP_KL_OFF = 0, AOP_KL_NO_ADAPTER = 1, AOP_KL_DELIVERED = 2, AOP_KL_FAILED = 3, AOP_KL_TEST = 4 };
typedef struct {
    uint8_t seq;
    uint8_t link;             /* enum aop_kbd_link, for this report */
    int8_t  rssi_dbm;         /* adapter's last hello, 0 = none */
    uint8_t leds;             /* from the adapter's hello, see there: b0-2 = Scroll, Num, Caps, set by the PC under test */
    uint8_t adapter[6];       /* MAC, all 0 = none */
    uint8_t ncodes;
    uint8_t codes[48];        /* scan code bytes for this report, as the adapter puts them on the socket */
} aop_kbd_status_t;
/* KBD_HELLO: adapter -> broadcast, once a second and when leds changes. leds: b0 Scroll, b1 Num, b2 Caps; b3 the adapter is the PC's keyboard now;
 * b4 there is a real keyboard on it too; b5 the PC is off; b6-7 the PC's keyboard port: 0 not known yet, 1 XT, 2 AT */
typedef struct { uint8_t fw_major, fw_minor, fw_patch, leds; } aop_kbd_hello_t;
/* KBD_HERE {channel u8}: radio -> adapter, the answer to every hello (fw-radio 0.3); the channel, as a neighbouring one can be heard too. With Wi-Fi joined the radio must stay on that network's channel; an adapter
 * (fw-kbd 0.3) that hears no radio tries the channels 1 to 13 in turn and goes to the one in the answer. */

#pragma pack(pop)

/* ---- CRC / COBS ---- */
uint16_t aop_crc16(const uint8_t *data, size_t len, uint16_t crc /* start with 0xFFFF */);
/* CRC-32 (IEEE 802.3, as zlib): start with 0, feed blocks, result is final */
uint32_t aop_crc32(const uint8_t *data, size_t len, uint32_t crc);
/* COBS encode in -> out (no delimiter added). Returns encoded length. out needs len + len/254 + 1 bytes. */
size_t   aop_cobs_encode(const uint8_t *in, size_t len, uint8_t *out);
/* COBS decode (input without delimiter). Returns decoded length, or 0 on malformed input. In-place allowed (out == in). */
size_t   aop_cobs_decode(const uint8_t *in, size_t len, uint8_t *out);

/* Build a complete wire frame (COBS + trailing 0x00) into out[AOP_MAX_WIRE]. Returns bytes, 0 if payload too long. */
size_t aop_frame_build(uint8_t *out, uint8_t flags, uint8_t src, uint8_t dst, uint8_t seq,
                       uint16_t type, const void *payload, uint16_t len);

/* Streaming receiver: feed bytes as they arrive; on_frame is called for each frame that passes CRC. */
typedef void (*aop_frame_cb)(void *ctx, const aop_hdr_t *hdr, const uint8_t *payload);

typedef struct {
    uint8_t      buf[AOP_MAX_WIRE];
    size_t       n;
    uint8_t      overflow;
    uint32_t     frames_ok, frames_bad_crc, frames_bad_len, frames_overflow;
    aop_frame_cb cb;
    void        *ctx;
} aop_rx_t;

void aop_rx_init(aop_rx_t *rx, aop_frame_cb cb, void *ctx);
void aop_rx_feed(aop_rx_t *rx, const uint8_t *data, size_t len);

#ifdef __cplusplus
}
#endif
#endif
