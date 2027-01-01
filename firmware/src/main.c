// PS5 sim-racing adapter: Waveshare RP2350-USB-A.
//
//   Port A  GPIO12/13 (USB-A socket)  Pico-PIO-USB root port 0 (rhport 1): auth controller
//   Port B  GP0/GP1 (header pins)     Pico-PIO-USB root port 1 (rhport 2): wheelbase
//   Native USB-C (TinyUSB rhport 0, dedicated USB_DP/DM pins): G29 046D:C260 towards the PS5
//   LED     GPIO16  WS2812 (status); the native USB PHY does not share these pins
//
// Single cooperative loop on core 0, as in jfedor2/wheel-adapter: tuh_task(),
// tud_task(), then the application tasks. Every TinyUSB host operation used here
// is asynchronous; nothing in the loop waits for the bus.
#include <stdlib.h>
#include <string.h>

#ifndef ADAPTER_BENCH
#define ADAPTER_BENCH 0
#endif
#ifndef ADAPTER_GPRO
#define ADAPTER_GPRO 0  // 1: trial build that presents a Logitech G PRO, see gpro.h
#endif

#include "hardware/clocks.h"
#include "hardware/flash.h"
#include "hardware/gpio.h"
#if PICO_RP2040
#include "hardware/structs/vreg_and_chip_reset.h"
#else
#include "hardware/structs/powman.h"
#endif
#include "hardware/watchdog.h"
#include "pico/bootrom.h"
#include "pico/stdlib.h"
#include "pio_usb.h"
#include "pio_usb_ll.h"
#include "tusb.h"
#include "device/dcd.h"
#include "host/hcd.h"

#include "adapter_config.h"
#include "auth.h"
#include "crc32.h"
#include "devices.h"
#include "diag.h"
#include "ffb.h"
#include "g29.h"
#if ADAPTER_GPRO
#include "gpro.h"
#endif
#include "input_map.h"

// What the log calls this build: 0 console (G29), 1 bench, 2 G PRO trial.
#if ADAPTER_GPRO
#define FW_VARIANT 2
#else
#define FW_VARIANT ADAPTER_BENCH
#endif

#define FW_VERSION_MAJOR 0
#define FW_VERSION_MINOR 2
#define FW_VERSION_PATCH 5
#define FW_VERSION ((FW_VERSION_MAJOR << 16) | (FW_VERSION_MINOR << 8) | FW_VERSION_PATCH)

#define PORT_B_DP_PIN 0
#define LED_PIN 16  // WS2812 on the Waveshare RP2350-USB-A board
#define HEARTBEAT_MS 5000
#define WATCHDOG_MS 2000

_Static_assert(CFG_FFB_STRENGTH_PERCENT >= 0 && CFG_FFB_STRENGTH_PERCENT <= 100, "FFB cap must be 0..100 %");
#if ADAPTER_GPRO
_Static_assert(CFG_GPRO_STRENGTH_PERCENT >= 0 && CFG_GPRO_STRENGTH_PERCENT <= 100, "G PRO cap must be 0..100 %");
_Static_assert(!ADAPTER_BENCH, "the G PRO trial has no bench build");
#endif
_Static_assert(CFG_LED_BRIGHTNESS_PERCENT >= 0 && CFG_LED_BRIGHTNESS_PERCENT <= 100, "LED brightness must be 0..100 %");
_Static_assert(CFG_CLUTCH_ENABLED == 0, "clutch mapping is not verified yet");

// ------------------------------------------------------------------ state

static diag_t g_diag;
static auth_t g_auth;
static ffb_t g_ffb;
#if ADAPTER_GPRO
static gpro_t g_gpro;
static uint32_t g_gpro_in_sent;
#endif
static input_holds_t g_holds;
static uint32_t g_hold_next_ms;
static bool g_hold_pending;
static bool g_ffb_use_control __attribute__((unused));  // wheelbase interface has no interrupt OUT endpoint
static uint8_t g_ffb_ctrl_buf[1 + FFB_OUT_MAX] __attribute__((unused));
static input_state_t g_input;
static const button_map_entry_t g_button_map[] = { CFG_BUTTON_MAP };
#if ADAPTER_GPRO
static const button_map_entry_t g_button_map_330[] = { CFG_BUTTON_MAP_330 };
static input_rim_t g_rim;
static input_config_t g_input_cfg = {  // the map follows the wheel (track_rim)
#else
static const input_config_t g_input_cfg = {
#endif
    .map = g_button_map,
    .map_len = sizeof(g_button_map) / sizeof(g_button_map[0]),
    .steer_invert = CFG_STEER_INVERT,
    .pedals_rise_when_pressed = CFG_PEDALS_RISE_WHEN_PRESSED,
    .base_throttle_axis = CFG_BASE_THROTTLE_AXIS,
    .base_brake_axis = CFG_BASE_BRAKE_AXIS,
    .base_clutch_axis = CFG_BASE_CLUTCH_AXIS,
    .base_pedals_rise_when_pressed = CFG_BASE_PEDALS_RISE_WHEN_PRESSED,
};

typedef struct {
    bool used;
    uint16_t vid, pid;
    tuh_bus_info_t bus;
    dev_role_t role;
    bool mounted;  // tuh_mount_cb seen
} dev_entry_t;

static dev_entry_t g_devs[CFG_TUH_DEVICE_MAX + 1];  // indexed by device address

typedef struct {
    bool present;
    uint8_t daddr;
    uint8_t idx;
} hid_slot_t;

static hid_slot_t g_auth_dev, g_wheel, g_pedals;

// Written from interrupt context (TinyUSB event hooks), read in the loop.
static volatile uint32_t g_port_attach[3];
static volatile uint32_t g_port_remove[3];
static volatile uint32_t g_bus_resets;
static uint32_t g_port_attach_seen[3];
static uint32_t g_port_remove_seen[3];

static struct {
    uint32_t reports_sent;
    uint32_t send_busy;
    uint32_t wheel_rx;
    uint32_t pedal_rx;
    uint32_t input_rejects;
    uint32_t console_out;
} g_cnt;

static bool g_console_configured;
static bool g_suspended;
static bool g_input_dirty = true;
static g29_report_t g_report;
static g29_report_t g_last_sent;
static bool g_ps_pressed;
static uint8_t g_console_req_seen[64];  // bit per (report id, set/get)
static uint8_t g_src_buttons[WHEEL_MAX_BUTTONS / 8];
static bool g_auth_delivered_since_f3;
static bool g_auth_in_progress;

// Wheel axis change tracking for the DREC_AXIS diagnostic (Simagic pedal identification).
#define AXIS_LOG_DELTA 32  // log an axis only after it moved this far (0..4095 scale)
static int32_t g_axis_last[WHEEL_AXIS_COUNT];
static bool g_axis_has[WHEEL_AXIS_COUNT];
static uint8_t g_reject_dumped[256];  // one content dump per distinct rejected report id

// Simagic wheelbase init sequence (SimPro handshake, docs/protocole-simagic.md).
typedef enum {
    SIMAGIC_INIT_IDLE = 0,
    SIMAGIC_INIT_SEND_MAGIC,  // SET feature 0x01 "SIMAGIC"
    SIMAGIC_INIT_WAIT_MAGIC,  // wait for ACK, timeout, retry once then fail
    SIMAGIC_INIT_SEND_ADV,    // SET feature 0x02 (advanced mode, payload unconfirmed)
    SIMAGIC_INIT_WAIT_ADV,    // wait for ACK, timeout, retry once then fail
    SIMAGIC_INIT_SETTLE,      // settle delay after the handshake
    SIMAGIC_INIT_DONE,
    SIMAGIC_INIT_FAILED,
} simagic_init_state_t;

static struct {
    simagic_init_state_t state;
    uint8_t daddr, idx;
    uint32_t deadline;
    uint8_t retries;
} g_simagic_init;

static inline uint32_t now_ms(void) {
    return to_ms_since_boot(get_absolute_time());
}

// ------------------------------------------------------------------ logging helpers

static void log_rec(uint8_t type, uint8_t a, const uint8_t* d8, bool urgent) {
    diag_push(&g_diag, now_ms(), type, a, d8, urgent);
}

static void log8(uint8_t type, uint8_t a, uint8_t d0, uint8_t d1, uint8_t d2, uint8_t d3, uint8_t d4, uint8_t d5,
    uint8_t d6, uint8_t d7, bool urgent) {
    uint8_t d[8] = { d0, d1, d2, d3, d4, d5, d6, d7 };
    log_rec(type, a, d, urgent);
}

static void log_u16x4(uint8_t type, uint8_t a, uint32_t w0, uint32_t w1, uint32_t w2, uint32_t w3, bool urgent) {
    log8(type, a, (uint8_t) w0, (uint8_t) (w0 >> 8), (uint8_t) w1, (uint8_t) (w1 >> 8), (uint8_t) w2,
        (uint8_t) (w2 >> 8), (uint8_t) w3, (uint8_t) (w3 >> 8), urgent);
}

// ------------------------------------------------------------------ control request logging
//
// usbd.c calls tud_control_request_hook() for every control SETUP packet before
// dispatch (local addition to the git-ignored dependency; see
// docs/notes/tinyusb-local-edits.md). We record the FIRST occurrence of each
// unique request so the whole enumeration sequence is visible - which descriptors
// the host reads, SET_CONFIGURATION, SET_IDLE/SET_PROTOCOL, CLEAR_FEATURE, and the
// auth class requests - without flooding the log with repeated polls. This is how
// we tell a genuine PS5 (which challenges the G29 identity) from a PC bench host.

typedef struct {
    uint8_t bmRequestType;
    uint8_t bRequest;
    uint16_t wValue;
    uint16_t wIndex;
} ctrl_req_key_t;

#define CTRL_REQ_SEEN_MAX 128
static ctrl_req_key_t g_ctrl_req_seen[CTRL_REQ_SEEN_MAX];
static uint8_t g_ctrl_req_seen_count;
static uint8_t g_ctrl_req_seq;

void tud_control_request_hook(tusb_control_request_t const* p_request) {
    ctrl_req_key_t key = { p_request->bmRequestType, p_request->bRequest, p_request->wValue, p_request->wIndex };
    for (uint8_t i = 0; i < g_ctrl_req_seen_count; i++) {
        if (memcmp(&g_ctrl_req_seen[i], &key, sizeof(key)) == 0) {
            return;  // already logged this exact request
        }
    }
    if (g_ctrl_req_seen_count < CTRL_REQ_SEEN_MAX) {
        g_ctrl_req_seen[g_ctrl_req_seen_count++] = key;
    }
    uint8_t d[8] = {
        p_request->bmRequestType, p_request->bRequest,
        (uint8_t) p_request->wValue, (uint8_t) (p_request->wValue >> 8),
        (uint8_t) p_request->wIndex, (uint8_t) (p_request->wIndex >> 8),
        (uint8_t) p_request->wLength, (uint8_t) (p_request->wLength >> 8),
    };
    log_rec(DREC_CTRL_REQ, g_ctrl_req_seq++, d, false);
}

static void auth_event(void* ctx, auth_event_t ev, uint8_t a, uint32_t b) {
    (void) ctx;
    bool routine = ev == AUTH_EV_CONSOLE_NONCE_PAGE || ev == AUTH_EV_DS_STEP_OK || ev == AUTH_EV_CONSOLE_F1_PAGE;
    log8(DREC_AUTH, (uint8_t) ev, a, (uint8_t) b, (uint8_t) (b >> 8), (uint8_t) (b >> 16), (uint8_t) (b >> 24),
        (uint8_t) g_auth.ds, 0, 0, !routine);
    switch (ev) {
        case AUTH_EV_CONSOLE_F3:
            g_auth_in_progress = true;
            g_auth_delivered_since_f3 = false;
            break;
        case AUTH_EV_DELIVERED:
            g_auth_in_progress = false;
            g_auth_delivered_since_f3 = true;
            break;
        default:
            break;
    }
}

static void ffb_event(void* ctx, ffb_event_t ev, uint8_t a, uint32_t b) {
    (void) ctx;
    log8(DREC_FFB, (uint8_t) ev, a, (uint8_t) b, (uint8_t) (b >> 8), (uint8_t) (b >> 16), (uint8_t) (b >> 24), 0, 0, 0,
        ev != FFB_EV_FIRST_CMD);
}

#if ADAPTER_GPRO
static void gpro_event(void* ctx, gpro_event_t ev, const uint8_t d[8]) {
    (void) ctx;
    log_rec(DREC_GPRO, (uint8_t) ev, d, ev == GPRO_EV_RANGE);
}
#endif

static void log_field(uint8_t field_id, const hid_field_t* f) {
    int32_t lmin = f->logical_min < -32768 ? -32768 : f->logical_min > 32767 ? 32767 : f->logical_min;
    uint32_t lmax = f->logical_max < 0 ? 0 : f->logical_max > 65535 ? 65535 : (uint32_t) f->logical_max;
    log8(DREC_LAYOUT_FIELD, field_id, (uint8_t) f->bit_offset, (uint8_t) (f->bit_offset >> 8), f->bit_size,
        f->report_id, (uint8_t) lmin, (uint8_t) ((uint32_t) lmin >> 8), (uint8_t) lmax, (uint8_t) (lmax >> 8),
        false);
}

// ------------------------------------------------------------------ flash backend
// The binary is linked copy_to_ram (see CMakeLists.txt): no code or constant data is
// fetched from flash while it runs, so flash programming does not stall interrupts
// (PIO-USB SOF timer, native USB) and the other core is parked in the boot ROM.

static bool fl_read(void* ctx, uint32_t ofs, void* buf, uint32_t len) {
    (void) ctx;
    memcpy(buf, (const void*) (XIP_BASE + ofs), len);
    return true;
}

static bool fl_erase(void* ctx, uint32_t ofs, uint32_t len) {
    (void) ctx;
    flash_range_erase(ofs, len);
    return true;
}

static bool fl_program(void* ctx, uint32_t ofs, const void* buf, uint32_t len) {
    (void) ctx;
    flash_range_program(ofs, (const uint8_t*) buf, len);
    return true;
}

static const diag_flash_ops_t g_flash_ops = { fl_read, fl_erase, fl_program, NULL };

extern char __flash_binary_end;

static uint8_t reset_reason(void) {
    uint8_t r = 0;
    if (watchdog_caused_reboot()) r |= 0x01;
#if PICO_RP2040
    uint32_t cr = vreg_and_chip_reset_hw->chip_reset;
    if (cr & VREG_AND_CHIP_RESET_CHIP_RESET_HAD_POR_BITS) r |= 0x02;
    if (cr & VREG_AND_CHIP_RESET_CHIP_RESET_HAD_RUN_BITS) r |= 0x04;
    if (cr & VREG_AND_CHIP_RESET_CHIP_RESET_HAD_PSM_RESTART_BITS) r |= 0x08;
#else
    uint32_t cr = powman_hw->chip_reset;
    if (cr & POWMAN_CHIP_RESET_HAD_POR_BITS) r |= 0x02;
    if (cr & POWMAN_CHIP_RESET_HAD_RUN_LOW_BITS) r |= 0x04;
    if (cr & POWMAN_CHIP_RESET_HAD_WATCHDOG_RESET_PSM_BITS) r |= 0x08;
#endif
    return r;
}

// ------------------------------------------------------------------ device registry

static dev_entry_t* dev_get(uint8_t daddr) {
    if (daddr == 0 || daddr > CFG_TUH_DEVICE_MAX) {
        return NULL;
    }
    dev_entry_t* e = &g_devs[daddr];
    if (!e->used) {
        memset(e, 0, sizeof(*e));
        e->used = true;
        tuh_vid_pid_get(daddr, &e->vid, &e->pid);
        tuh_bus_info_get(daddr, &e->bus);
        const known_device_t* k = devices_lookup(e->vid, e->pid);
        e->role = k ? k->role : ROLE_UNKNOWN;
        log8(DREC_DEV_MOUNT, daddr, e->bus.rhport, e->bus.hub_addr, e->bus.hub_port, e->bus.speed,
            (uint8_t) e->vid, (uint8_t) (e->vid >> 8), (uint8_t) e->pid, (uint8_t) (e->pid >> 8), true);
        bool port_ok = devices_port_ok(k, e->bus.rhport, e->bus.hub_addr);
        log8(DREC_DEV_ROLE, daddr, (uint8_t) e->role, port_ok, k ? k->expected_rhport : 0,
            k ? k->expected_behind_hub : 0, 0, 0, 0, 0, true);
    }
    return e;
}

// ------------------------------------------------------------------ simagic wheelbase init
// SimPro Manager sends a "SIMAGIC" magic feature report (id 0x01) followed by an
// advanced-mode feature report (id 0x02) before the base settles. The simagic-ff
// Linux driver skips the handshake, so it may be optional for basic input, but we
// reproduce the SimPro behaviour. Non-blocking state machine driven from the main
// loop; completions arrive through tuh_hid_set_report_complete_cb (FEATURE type,
// which cannot collide with the FFB OUTPUT reports).
#define SIMAGIC_VID 0x3670
#define SIMAGIC_ACK_TIMEOUT_MS 1000
#define SIMAGIC_SETTLE_MS 500
#define SIMAGIC_INIT_MAX_RETRIES 2

static void simagic_init_log(uint8_t event, uint8_t d0, uint8_t d1) {
    log8(DREC_SIMAGIC_INIT, event, d0, d1, 0, 0, 0, 0, 0, 0, event == 6 || event == 8);
}

static void simagic_init_start(uint8_t daddr, uint8_t idx) {
    g_simagic_init.state = SIMAGIC_INIT_SEND_MAGIC;
    g_simagic_init.daddr = daddr;
    g_simagic_init.idx = idx;
    g_simagic_init.retries = 0;
    simagic_init_log(1, (uint8_t) g_simagic_init.state, 0);
}

static void simagic_init_send(uint32_t t) {
    uint8_t buf[8] = { 0x01, 'S', 'I', 'M', 'A', 'G', 'I', 'C' };
    bool magic = g_simagic_init.state == SIMAGIC_INIT_SEND_MAGIC;
    simagic_init_log(magic ? 2 : 4, (uint8_t) g_simagic_init.state, g_simagic_init.retries);
    if (magic) {
        tuh_hid_set_report(g_simagic_init.daddr, g_simagic_init.idx, 0x01, HID_REPORT_TYPE_FEATURE, buf,
            (uint16_t) sizeof(buf));
    } else {
        // Advanced-mode payload is unconfirmed (pending a SimPro USB capture);
        // zero-length for now, may need empirical tuning.
        tuh_hid_set_report(g_simagic_init.daddr, g_simagic_init.idx, 0x02, HID_REPORT_TYPE_FEATURE, buf, 0);
    }
    g_simagic_init.state = magic ? SIMAGIC_INIT_WAIT_MAGIC : SIMAGIC_INIT_WAIT_ADV;
    g_simagic_init.deadline = t + SIMAGIC_ACK_TIMEOUT_MS;
}

static void simagic_init_task(uint32_t t) {
    switch (g_simagic_init.state) {
        case SIMAGIC_INIT_SEND_MAGIC:
        case SIMAGIC_INIT_SEND_ADV:
            simagic_init_send(t);
            break;
        case SIMAGIC_INIT_WAIT_MAGIC:
        case SIMAGIC_INIT_WAIT_ADV:
            if ((int32_t) (t - g_simagic_init.deadline) >= 0) {
                g_simagic_init.retries++;
                if (g_simagic_init.retries >= SIMAGIC_INIT_MAX_RETRIES) {
                    g_simagic_init.state = SIMAGIC_INIT_FAILED;
                    simagic_init_log(8, (uint8_t) g_simagic_init.state, g_simagic_init.retries);
                } else {
                    simagic_init_log(7, (uint8_t) g_simagic_init.state, g_simagic_init.retries);
                    g_simagic_init.state = g_simagic_init.state == SIMAGIC_INIT_WAIT_MAGIC
                                               ? SIMAGIC_INIT_SEND_MAGIC
                                               : SIMAGIC_INIT_SEND_ADV;
                }
            }
            break;
        case SIMAGIC_INIT_SETTLE:
            if ((int32_t) (t - g_simagic_init.deadline) >= 0) {
                g_simagic_init.state = SIMAGIC_INIT_DONE;
                simagic_init_log(6, (uint8_t) g_simagic_init.state, g_simagic_init.retries);
            }
            break;
        default:
            break;  // IDLE, DONE, FAILED
    }
}

// Called from tuh_hid_set_report_complete_cb for FEATURE reports on the wheel device.
static void simagic_init_complete(uint32_t t) {
    if (g_simagic_init.state == SIMAGIC_INIT_WAIT_MAGIC) {
        simagic_init_log(3, (uint8_t) g_simagic_init.state, g_simagic_init.retries);
        g_simagic_init.state = SIMAGIC_INIT_SEND_ADV;
    } else if (g_simagic_init.state == SIMAGIC_INIT_WAIT_ADV) {
        simagic_init_log(5, (uint8_t) g_simagic_init.state, g_simagic_init.retries);
        g_simagic_init.state = SIMAGIC_INIT_SETTLE;
        g_simagic_init.deadline = t + SIMAGIC_SETTLE_MS;
    }
}

#if ADAPTER_GPRO
// ------------------------------------------------------------------ rim rev lights
// Control transfers to the wheelbase, one at a time. The signatures for the console use the
// same control pipe and go first. Three failures in a row, or one very slow transfer, stop
// the lights until the wheelbase is plugged in again: force and signatures matter more.
#define REV_PERIOD_MS 33
#define REV_SLOW_MS 1000
#define REV_MAX_FAILS 3

static struct {
    bool rim_asked, live, busy, off;
    uint8_t fails;
    uint32_t started_ms;
    uint16_t sent, failed;  // since the wheelbase was plugged in
} g_rev;
static uint8_t g_rev_buf[64];  // must outlive the transfer

static void rev_task(uint32_t t) {
#if CFG_GPRO_REV_LEDS
    if (!g_wheel.present || g_rev.busy || g_rev.off || g_auth.xfer_outstanding || g_auth.ds == AUTH_DS_NONCE ||
        (g_simagic_init.state != SIMAGIC_INIT_DONE && g_simagic_init.state != SIMAGIC_INIT_FAILED) ||
        g_simagic_init.daddr != g_wheel.daddr) {
        return;
    }
    if (!g_rev.rim_asked) {
        g_rev.rim_asked = true;
        memset(g_rev_buf, 0, sizeof(g_rev_buf));
        g_rev.started_ms = t;
        g_rev.busy = tuh_hid_get_report(g_wheel.daddr, g_wheel.idx, 0x23, HID_REPORT_TYPE_FEATURE, g_rev_buf,
            (uint16_t) sizeof(g_rev_buf));
        return;
    }
    bool live = g_gpro.streaming;
    if ((!live && !g_rev.live) || (uint32_t) (t - g_rev.started_ms) < REV_PERIOD_MS) {
        return;
    }
    gpro_rev_report(&g_gpro, t, g_rev_buf);  // all dark once the force has stopped
    g_rev.started_ms = t;
    if (tuh_hid_set_report(g_wheel.daddr, g_wheel.idx, 0x91, HID_REPORT_TYPE_FEATURE, g_rev_buf, GPRO_REV_REPORT_LEN)) {
        g_rev.busy = true;
        g_rev.live = live;
    }
#else
    (void) t;
#endif
}

static void rev_log(void) {
    uint8_t d[8] = { (uint8_t) g_gpro.rev_cmds, (uint8_t) (g_gpro.rev_cmds >> 8), g_gpro.rev_max, g_gpro.rev_mask,
        (uint8_t) g_rev.sent, (uint8_t) (g_rev.sent >> 8), (uint8_t) g_rev.failed, (uint8_t) (g_rev.failed >> 8) };
    log_rec(DREC_GPRO, GPRO_EV_REV_LEDS, d, false);
    g_gpro.rev_cmds = 0;
    g_gpro.rev_max = 0;
}

// Returns true when the completion was ours.
static bool rev_complete(uint8_t daddr, uint8_t idx, uint8_t report_id, uint16_t len, uint32_t t) {
    if (!g_rev.busy || !g_wheel.present || daddr != g_wheel.daddr || idx != g_wheel.idx ||
        (report_id != 0x91 && report_id != 0x23)) {
        return false;
    }
    g_rev.busy = false;
    if ((uint32_t) (t - g_rev.started_ms) > REV_SLOW_MS) {
        g_rev.off = true;
    }
    if (report_id == 0x23) {
        uint8_t d[8] = { (uint8_t) len, g_rev_buf[10], 0, 0, 0, 0, 0, 0 };
        memcpy(&d[2], &g_rev_buf[1], 6);
        log_rec(DREC_GPRO, GPRO_EV_RIM, d, true);
        return true;
    }
    if (len > 0) {
        g_rev.sent++;
        g_rev.fails = 0;
        return true;
    }
    g_rev.failed++;
    if (++g_rev.fails >= REV_MAX_FAILS) {
        g_rev.off = true;
    }
    if (g_rev.failed == 1 || g_rev.off) {
        rev_log();
    }
    return true;
}
#endif

// ------------------------------------------------------------------ TinyUSB host callbacks

void tuh_event_hook_cb(uint8_t rhport, uint32_t eventid, bool in_isr) {
    (void) in_isr;
    if (rhport > 2) {
        return;
    }
    if (eventid == HCD_EVENT_DEVICE_ATTACH) {
        g_port_attach[rhport]++;
    } else if (eventid == HCD_EVENT_DEVICE_REMOVE) {
        g_port_remove[rhport]++;
    }
}

void tuh_mount_cb(uint8_t daddr) {
    dev_entry_t* e = dev_get(daddr);
    if (e != NULL) {
        e->mounted = true;
    }
}

void tuh_umount_cb(uint8_t daddr) {
    if (daddr == 0 || daddr > CFG_TUH_DEVICE_MAX) {
        return;
    }
    log8(DREC_DEV_UMOUNT, daddr, (uint8_t) g_devs[daddr].role, 0, 0, 0, 0, 0, 0, 0, true);
    memset(&g_devs[daddr], 0, sizeof(g_devs[daddr]));
}

static void log_descriptor(uint8_t daddr, uint8_t idx, const uint8_t* desc, uint16_t len) {
    uint8_t chunks = (uint8_t) ((len + 5) / 6 > 255 ? 255 : (len + 5) / 6);
    for (uint8_t c = 0; c < chunks; c++) {
        uint8_t d[8] = { idx, c, 0, 0, 0, 0, 0, 0 };
        for (uint8_t k = 0; k < 6; k++) {
            uint32_t i = (uint32_t) c * 6u + k;
            d[2 + k] = (i < len) ? desc[i] : 0;
        }
        log_rec(DREC_HID_DESC_CHUNK, daddr, d, false);
    }
}

void tuh_hid_mount_cb(uint8_t daddr, uint8_t idx, uint8_t const* desc, uint16_t len) {
    dev_entry_t* e = dev_get(daddr);
    tuh_itf_info_t info;
    memset(&info, 0, sizeof(info));
    tuh_hid_itf_get_info(daddr, idx, &info);
    uint32_t crc = crc32_calc(desc, len);
    log8(DREC_HID_MOUNT, daddr, idx, info.desc.bInterfaceNumber, (uint8_t) len, (uint8_t) (len >> 8), (uint8_t) crc,
        (uint8_t) (crc >> 8), (uint8_t) (crc >> 16), (uint8_t) (crc >> 24), true);
    log_descriptor(daddr, idx, desc, len);
    if (e == NULL) {
        return;
    }

    // Scratch layouts: only adopted if this interface gets the role (a composite
    // device may expose several HID interfaces).
    static wheel_layout_t wl;
    static pedal_layout_t pl;
    hid_decision_t dec = devices_decide_hid(e->vid, e->pid, desc, len, &wl, &pl);

    switch (dec.candidate) {
        case ROLE_AUTH:
            log_u16x4(DREC_AUTH_DESC, daddr, (uint32_t) (dec.role == ROLE_AUTH) | ((uint32_t) idx << 8),
                dec.auth.bits_f0, dec.auth.bits_f2, dec.auth.bits_f3, true);
            break;
        case ROLE_WHEEL:
            log8(DREC_LAYOUT, ROLE_WHEEL, (uint8_t) dec.layout, dec.mismatch, wl.report_id, (uint8_t) wl.payload_bits,
                (uint8_t) (wl.payload_bits >> 8), (uint8_t) wl.button_count, wl.hat.present, idx, true);
            break;
        case ROLE_PEDALS:
            log8(DREC_LAYOUT, ROLE_PEDALS, (uint8_t) dec.layout, dec.mismatch, pl.report_id, (uint8_t) pl.payload_bits,
                (uint8_t) (pl.payload_bits >> 8), 0, 0, idx, true);
            break;
        default:
            break;
    }

    switch (dec.role) {
        case ROLE_AUTH:
            if (!g_auth_dev.present) {
                g_auth_dev = (hid_slot_t) { true, daddr, idx };
                // The Hori OCTA 0F0D:0163 has no F3 report: tell the bridge so it
                // skips the downstream GET F3 reset step (see auth_set_device_f3).
                auth_set_device_f3(&g_auth, dec.auth.bits_f3 >= 7 * 8);
                auth_set_device_present(&g_auth, true, now_ms());
            }
            break;
        case ROLE_WHEEL:
            if (!g_wheel.present) {
                log_field(1, &wl.steer);
                log_field(2, &wl.hat);
                if (wl.button_count > 0) {
                    hid_field_t b1 = { true, wl.report_id, wl.button_ofs[0], 1, 0, 1, HID_FLAG_VARIABLE };
                    log_field(3, &b1);
                }
                g_input.wheel_layout = wl;
                g_input.wheel_layout_ok = true;
                g_input.wheel_valid = false;
                g_wheel = (hid_slot_t) { true, daddr, idx };
                tuh_hid_receive_report(daddr, idx);
                if (e->vid == SIMAGIC_VID) {
                    simagic_init_start(daddr, idx);
                }
#if CFG_FFB_ENABLED
                // The FFB output report of the same interface (as simagic-ff uses);
                // first action towards the base: stop every effect block.
                g_ffb_use_control = false;
                ffb_set_output_format(&g_ffb, desc, len);
                ffb_reset(&g_ffb, FFB_RESET_BOOT);
#endif
            }
            break;
        case ROLE_PEDALS:
            if (!g_pedals.present) {
                log_field(4, &pl.x);
                log_field(5, &pl.y);
                log_field(6, &pl.z);
                g_input.pedal_layout = pl;
                g_input.pedal_layout_ok = true;
                g_input.pedal_valid = false;
                g_pedals = (hid_slot_t) { true, daddr, idx };
                tuh_hid_receive_report(daddr, idx);
            }
            break;
        default:
            break;  // hub, passive, unknown, unconfirmed: enumerated, never polled or sent requests
    }
}

void tuh_hid_umount_cb(uint8_t daddr, uint8_t idx) {
    if (g_auth_dev.present && g_auth_dev.daddr == daddr && g_auth_dev.idx == idx) {
        g_auth_dev.present = false;
        auth_set_device_present(&g_auth, false, now_ms());
    }
    if (g_wheel.present && g_wheel.daddr == daddr && g_wheel.idx == idx) {
        g_wheel.present = false;
        input_wheel_lost(&g_input);  // steering centred, hat and buttons released
        memset(g_src_buttons, 0, sizeof(g_src_buttons));
        memset(g_axis_has, 0, sizeof(g_axis_has));
        g_input_dirty = true;
        ffb_reset(&g_ffb, FFB_RESET_WHEEL_GONE);
        g_simagic_init.state = SIMAGIC_INIT_IDLE;
#if ADAPTER_GPRO
        memset(&g_rev, 0, sizeof(g_rev));
#endif
    }
    if (g_pedals.present && g_pedals.daddr == daddr && g_pedals.idx == idx) {
        g_pedals.present = false;
        input_pedal_lost(&g_input);  // pedals released
        g_input_dirty = true;
    }
}

static void track_source_buttons(void) {
    uint16_t n = g_input.wheel_layout.button_count;
    for (uint16_t b = 1; b <= n && b <= WHEEL_MAX_BUTTONS; b++) {
        bool now = input_wheel_button(&g_input, b);
        uint8_t* byte = &g_src_buttons[(b - 1) / 8];
        uint8_t mask = (uint8_t) (1u << ((b - 1) % 8));
        bool before = (*byte & mask) != 0;
        if (now != before) {
            *byte = now ? (uint8_t) (*byte | mask) : (uint8_t) (*byte & ~mask);
#if ADAPTER_BENCH
            log8(DREC_SRC_BUTTON, (uint8_t) b, now, 0, 0, 0, 0, 0, 0, 0, false);
#elif ADAPTER_GPRO
            static uint16_t logged;  // presses only: tells which source button to map
            if (now && logged < 150) {
                logged++;
                log8(DREC_SRC_BUTTON, (uint8_t) b, 1, 0, 0, 0, 0, 0, 0, 0, true);
            }
#endif
        }
    }
}

#if ADAPTER_GPRO
// Picks the button map of the wheel on the base, also when it is swapped while running.
static void track_rim(void) {
    if (!input_rim_update(&g_rim, &g_input)) {
        return;
    }
    const button_map_entry_t* map = g_input_cfg.map;  // unknown wheel: keep the map in use
    uint8_t len = g_input_cfg.map_len;
    if (g_rim.current == CFG_RIM_ID_330) {
        map = g_button_map_330;
        len = sizeof(g_button_map_330) / sizeof(g_button_map_330[0]);
    } else if (g_rim.current == CFG_RIM_ID_GT_NEO) {
        map = g_button_map;
        len = sizeof(g_button_map) / sizeof(g_button_map[0]);
    }
    if (map != g_input_cfg.map) {
        g_input_cfg.map = map;
        g_input_cfg.map_len = len;
        memset(&g_holds, 0, sizeof(g_holds));  // nothing of the other wheel stays pressed
        g_hold_pending = false;
    }
    static uint8_t logged;
    if (logged < 50) {
        logged++;
        uint8_t d[8] = { g_rim.current, map == g_button_map_330, 0, 0, 0, 0, 0, 0 };
        log_rec(DREC_GPRO, GPRO_EV_BUTTON_MAP, d, true);
    }
}
#endif

// Logs changes of the six wheel axes (Simagic pedal candidates) with hysteresis,
// so the ~890 Hz report stream cannot flood the diagnostic log.
static void note_wheel_axes(void) {
#if !ADAPTER_BENCH
    // Once the pedals are assigned, console builds stop logging them: driving would fill
    // the flash slot within minutes and hide the authentication records.
    if (CFG_BASE_THROTTLE_AXIS != WHEEL_AXIS_NONE && CFG_BASE_BRAKE_AXIS != WHEEL_AXIS_NONE) {
        return;
    }
#endif
    int32_t v;
    for (uint8_t i = 0; i < WHEEL_AXIS_COUNT; i++) {
        if (!input_wheel_axis(&g_input, i, &v)) {
            continue;
        }
        if (!g_axis_has[i] || abs(v - g_axis_last[i]) >= AXIS_LOG_DELTA) {
            int32_t delta = g_axis_has[i] ? v - g_axis_last[i] : 0;
            log8(DREC_AXIS, i, (uint8_t) v, (uint8_t) (v >> 8), (uint8_t) delta, (uint8_t) (delta >> 8), 0, 0, 0, 0,
                false);
            g_axis_last[i] = v;
            g_axis_has[i] = true;
        }
    }
}

static void note_first_input(dev_role_t role, uint32_t count, const uint8_t* r, uint16_t len) {
    if (count == 1) {
        uint8_t d[8] = { (uint8_t) len, (uint8_t) (len >> 8), 0, 0, 0, 0, 0, 0 };
        for (uint16_t i = 0; i < 6 && i < len; i++) {
            d[2 + i] = r[i];
        }
        log_rec(DREC_FIRST_INPUT, (uint8_t) role, d, true);
    }
}

void tuh_hid_report_received_cb(uint8_t daddr, uint8_t idx, uint8_t const* report, uint16_t len) {
    bool is_wheel = g_wheel.present && g_wheel.daddr == daddr && g_wheel.idx == idx;
    bool is_pedals = g_pedals.present && g_pedals.daddr == daddr && g_pedals.idx == idx;
    if (is_wheel || is_pedals) {
        bool ok = is_wheel ? input_wheel_report(&g_input, report, len) : input_pedal_report(&g_input, report, len);
        if (ok) {
            if (is_wheel) {
                note_first_input(ROLE_WHEEL, ++g_cnt.wheel_rx, report, len);
                track_source_buttons();
#if ADAPTER_GPRO
                track_rim();
#endif
                note_wheel_axes();
            } else {
                note_first_input(ROLE_PEDALS, ++g_cnt.pedal_rx, report, len);
            }
            g_input_dirty = true;
        } else if (len > 0) {
            g_cnt.input_rejects++;
            if (!g_reject_dumped[report[0]]) {
                g_reject_dumped[report[0]] = 1;
                uint8_t d[8] = { (uint8_t) len, (uint8_t) (len >> 8), 0, 0, 0, 0, 0, 0 };
                for (uint16_t i = 0; i < 6 && i < len; i++) {
                    d[2 + i] = report[i];
                }
                log_rec(DREC_RJCT_DUMP, is_wheel ? ROLE_WHEEL : ROLE_PEDALS, d, true);
            }
            if (g_cnt.input_rejects <= 8 || (g_cnt.input_rejects & 0x3FF) == 0) {
                uint32_t rc = g_cnt.input_rejects;
                log8(DREC_INPUT_REJECT, is_wheel ? ROLE_WHEEL : ROLE_PEDALS, (uint8_t) len, (uint8_t) (len >> 8),
                    report[0], 0, (uint8_t) rc, (uint8_t) (rc >> 8), (uint8_t) (rc >> 16), (uint8_t) (rc >> 24), false);
            }
        }
        tuh_hid_receive_report(daddr, idx);
    }
}

void tuh_hid_get_report_complete_cb(uint8_t daddr, uint8_t idx, uint8_t report_id, uint8_t report_type, uint16_t len) {
    (void) report_type;
    if (g_auth_dev.present && g_auth_dev.daddr == daddr && g_auth_dev.idx == idx) {
        auth_complete(&g_auth, report_id, len, now_ms());
        return;
    }
#if ADAPTER_GPRO
    rev_complete(daddr, idx, report_id, len, now_ms());
#endif
}

void tuh_hid_set_report_complete_cb(uint8_t daddr, uint8_t idx, uint8_t report_id, uint8_t report_type, uint16_t len) {
    if (g_auth_dev.present && g_auth_dev.daddr == daddr && g_auth_dev.idx == idx) {
        auth_complete(&g_auth, report_id, len, now_ms());
#if ADAPTER_GPRO
    } else if (report_type == HID_REPORT_TYPE_FEATURE && rev_complete(daddr, idx, report_id, len, now_ms())) {
        return;
#endif
    } else if (g_simagic_init.state != SIMAGIC_INIT_IDLE && g_simagic_init.daddr == daddr &&
               g_simagic_init.idx == idx && report_type == HID_REPORT_TYPE_FEATURE) {
        simagic_init_complete(now_ms());
    } else if (g_wheel.present && g_wheel.daddr == daddr && g_wheel.idx == idx && report_type == HID_REPORT_TYPE_OUTPUT) {
        ffb_packet_done(&g_ffb, len > 0);
    }
}

void tuh_hid_report_sent_cb(uint8_t daddr, uint8_t idx, uint8_t const* report, uint16_t len) {
    (void) report;
    if (g_wheel.present && g_wheel.daddr == daddr && g_wheel.idx == idx) {
        ffb_packet_done(&g_ffb, len > 0);
    }
}

// ------------------------------------------------------------------ TinyUSB device callbacks

void tud_event_hook_cb(uint8_t rhport, uint32_t eventid, bool in_isr) {
    (void) rhport;
    (void) in_isr;
    if (eventid == DCD_EVENT_BUS_RESET) {
        g_bus_resets++;
    }
}

void tud_mount_cb(void) {
    g_console_configured = true;
    g_input_dirty = true;
    memset(&g_last_sent, 0xFF, sizeof(g_last_sent));  // force a first report
    diag_push_u32(&g_diag, now_ms(), DREC_USB_DEV, 1, g_bus_resets, 0, true);
}

void tud_umount_cb(void) {
    g_console_configured = false;
#if ADAPTER_GPRO
    gpro_reset(&g_gpro);
#endif
    ffb_reset(&g_ffb, FFB_RESET_CONSOLE_GONE);
    diag_push_u32(&g_diag, now_ms(), DREC_USB_DEV, 2, g_bus_resets, 0, true);
}

void tud_suspend_cb(bool remote_wakeup_en) {
    g_suspended = true;
#if ADAPTER_GPRO
    gpro_reset(&g_gpro);
#endif
    ffb_reset(&g_ffb, FFB_RESET_SUSPEND);
    diag_push_u32(&g_diag, now_ms(), DREC_USB_DEV, 3, g_bus_resets, remote_wakeup_en, true);
}

void tud_resume_cb(void) {
    g_suspended = false;
    g_input_dirty = true;
    diag_push_u32(&g_diag, now_ms(), DREC_USB_DEV, 4, g_bus_resets, 0, true);
}

static void note_console_req(uint8_t report_id, uint8_t type, bool set, uint16_t len) {
    uint16_t bit = (uint16_t) (report_id * 2u + (set ? 1u : 0u));
    uint8_t mask = (uint8_t) (1u << (bit & 7));
    if (!(g_console_req_seen[(bit >> 3) & 63] & mask)) {
        g_console_req_seen[(bit >> 3) & 63] |= mask;
        log8(DREC_CONSOLE_REQ, report_id, type, set, (uint8_t) len, (uint8_t) (len >> 8), 0, 0, 0, 0, true);
    }
}

uint16_t tud_hid_get_report_cb(uint8_t itf, uint8_t report_id, hid_report_type_t report_type, uint8_t* buffer,
    uint16_t reqlen) {
#if ADAPTER_GPRO
    if (itf != GPRO_ITF_INPUT) {
        return 0;  // the other interfaces have no readable report
    }
#endif
    (void) itf;
    uint32_t t = now_ms();
    note_console_req(report_id, (uint8_t) report_type, false, reqlen);
    // Dispatch on report ID only, as the reference adapter does.
    uint16_t n = auth_console_get_report(&g_auth, report_id, buffer, reqlen, t);
    if (n > 0) {
        return n;
    }
    memset(buffer, 0, reqlen);
#if ADAPTER_GPRO
    if (report_id == 0x03) {
        memcpy(buffer, gpro_feature_0x03, reqlen < sizeof(gpro_feature_0x03) ? reqlen : sizeof(gpro_feature_0x03));
        return reqlen;
    }
#endif
    if (report_id == 0x03) {
        memcpy(buffer, g29_feature_0x03, reqlen < sizeof(g29_feature_0x03) ? reqlen : sizeof(g29_feature_0x03));
        return reqlen;
    }
    if (report_id == G29_INPUT_REPORT_ID && report_type == HID_REPORT_TYPE_INPUT) {
        memcpy(buffer, g_report.b, reqlen < G29_INPUT_PAYLOAD_LEN ? reqlen : G29_INPUT_PAYLOAD_LEN);
        return reqlen;
    }
    return reqlen;  // reference returns reqlen bytes for unknown IDs too (zeros here)
}

void tud_hid_set_report_cb(uint8_t itf, uint8_t report_id, hid_report_type_t report_type, uint8_t const* buffer,
    uint16_t bufsize) {
    (void) itf;
#if ADAPTER_GPRO
    if (itf == GPRO_ITF_FFB) {
        // Interrupt OUT: the report ID is still in the buffer. SET_REPORT: put it back.
        if (report_id == 0) {
            gpro_ffb_out(&g_gpro, buffer, bufsize, now_ms());
        } else if (bufsize < GPRO_REPORT_LEN) {
            uint8_t r[GPRO_REPORT_LEN];
            r[0] = report_id;
            memcpy(&r[1], buffer, bufsize);
            gpro_ffb_out(&g_gpro, r, (uint16_t) (bufsize + 1), now_ms());
        }
        return;
    }
    if (itf != GPRO_ITF_INPUT) {
        return;  // HID++: never used by the PS5
    }
#endif
    if (report_id != 0) {
        note_console_req(report_id, (uint8_t) report_type, true, bufsize);
    }
    if (auth_console_set_report(&g_auth, report_id, buffer, bufsize, now_ms())) {
        return;
    }
    // Everything else is console output (force feedback, LEDs). It is never forwarded
    // as-is: ffb.c translates steady forces into Simagic packets under the cap.
    g_cnt.console_out++;
#if ADAPTER_GPRO
    // G29-style commands that a G PRO does not need: the force comes on interface 2.
    if (report_id == 0 && bufsize > 1 && buffer[0] == 0x30) {
        gpro_if0_out(&g_gpro, &buffer[1], (uint16_t) (bufsize - 1));
    } else if (report_id == 0x30) {
        gpro_if0_out(&g_gpro, buffer, bufsize);
    }
#elif CFG_FFB_ENABLED
    ffb_console_output(&g_ffb, report_id, buffer, bufsize, now_ms());
#endif
    if (g_cnt.console_out == 1) {
        uint8_t d[8] = { 0 };
        for (uint16_t i = 0; i < 8 && i < bufsize; i++) {
            d[i] = buffer[i];
        }
        log_rec(DREC_CONSOLE_OUTPUT, report_id, d, true);
    }
}

// ------------------------------------------------------------------ application tasks

static void auth_task(uint32_t t) {
    auth_request_t req;
    if (!auth_poll(&g_auth, t, &req)) {
        return;
    }
    bool ok;
    if (req.get) {
        ok = tuh_hid_get_report(g_auth_dev.daddr, g_auth_dev.idx, req.report_id, HID_REPORT_TYPE_FEATURE, req.buf, req.len);
    } else {
        ok = tuh_hid_set_report(g_auth_dev.daddr, g_auth_dev.idx, req.report_id, HID_REPORT_TYPE_FEATURE, req.buf, req.len);
    }
    auth_submitted(&g_auth, ok, t);
}

static void ffb_task(uint32_t t) {
#if CFG_FFB_ENABLED
    if (!g_wheel.present || !g_ffb.out_ok) {
        return;
    }
#if ADAPTER_GPRO
    // The 16-bit force goes through ffb.c's timed override: it keeps the strength cap, and
    // drops to zero by itself if this stops being renewed.
    if (!g_ffb.packet_outstanding && tuh_hid_send_ready(g_wheel.daddr, g_wheel.idx)) {
        int16_t mag;
        if (gpro_take_mag(&g_gpro, t, &mag)) {
            ffb_test(&g_ffb, mag, 100, t);
        }
    }
#endif
    uint8_t* payload = &g_ffb_ctrl_buf[1];
    uint8_t n = ffb_next_packet(&g_ffb, t, payload);
    if (n == 0) {
        return;
    }
    bool ok = false;
    if (!g_ffb_use_control) {
        if (!tuh_hid_send_ready(g_wheel.daddr, g_wheel.idx)) {
            ffb_packet_done(&g_ffb, false);  // endpoint busy: rebuilt from current state next loop
            return;
        }
        ok = tuh_hid_send_report(g_wheel.daddr, g_wheel.idx, g_ffb.out_report_id, payload, n);
        if (!ok) {
            // Ready but refused: the interface has no interrupt OUT endpoint.
            g_ffb_use_control = true;
            ffb_event(NULL, FFB_EV_OUT_MODE, 2, 0);
        }
    }
    if (g_ffb_use_control) {
        g_ffb_ctrl_buf[0] = g_ffb.out_report_id;
        ok = tuh_hid_set_report(g_wheel.daddr, g_wheel.idx, g_ffb.out_report_id, HID_REPORT_TYPE_OUTPUT,
            g_ffb.out_report_id ? g_ffb_ctrl_buf : payload, (uint16_t) (g_ffb.out_report_id ? n + 1 : n));
    }
    if (!ok) {
        ffb_packet_done(&g_ffb, false);
    }
#else
    (void) t;
#endif
}

#if ADAPTER_GPRO
static uint16_t g_gpro_wheel = 0x8000;  // steering on the wheelbase's own scale

// Interface 2 input: answers to the console's set-up, then the status stream (one report
// per USB frame at most).
static void gpro_task(void) {
    if (!g_console_configured || g_suspended || !tud_hid_n_ready(GPRO_ITF_FFB)) {
        return;
    }
    static uint8_t r[GPRO_REPORT_LEN];
    if (gpro_next_in(&g_gpro, time_us_32(), g_gpro_wheel, r) &&
        tud_hid_n_report(GPRO_ITF_FFB, 0, r, sizeof(r))) {
        g_gpro_in_sent++;
    }
}
#endif

static void report_task(uint32_t t) {
    // Sync a stale suspended flag: if the device-side stack says we are not
    // suspended but the cached flag still does, the resume callback was missed.
    if (g_suspended && !tud_suspended()) {
        g_suspended = false;
        g_input_dirty = true;
        diag_push_u32(&g_diag, now_ms(), DREC_USB_DEV, 4, g_bus_resets, 0, true);
    }
    if (g_hold_pending && (int32_t) (t - g_hold_next_ms) >= 0) {
        g_input_dirty = true;
    }
    if (g_input_dirty) {
        g_input_dirty = false;
        input_build_report(&g_input, &g_input_cfg, &g_report);
        g_hold_pending = input_apply_holds(&g_input, &g_input_cfg, &g_holds, &g_report, t, &g_hold_next_ms);
#if ADAPTER_GPRO
        // Same layout as the G29 report, plus an unknown field that is 0xFFFF on a G PRO.
        g29_set_u16(&g_report, 51, 0xFFFF);
        g_gpro_wheel = g29_get_u16(&g_report, G29_OFS_WHEEL);
        g29_set_u16(&g_report, G29_OFS_WHEEL, gpro_scale_steer(&g_gpro, g_gpro_wheel));
#endif
        bool ps = g29_get_button(&g_report, G29_BTN_PS);
        if (ps != g_ps_pressed) {
            g_ps_pressed = ps;
            log8(DREC_PS_BUTTON, ps, 6, 0, 0, 0, 0, 0, 0, 0, true);
        }
    }
#if ADAPTER_GPRO
    memset(&g_last_sent, 0xFF, sizeof(g_last_sent));  // sent at every poll, as rp-wheel-bridge does
#endif
    if (!g_console_configured || g_suspended || memcmp(&g_report, &g_last_sent, sizeof(g_report)) == 0) {
        return;
    }
    if (!tud_hid_ready()) {
        return;
    }
    if (tud_hid_report(G29_INPUT_REPORT_ID, g_report.b, G29_INPUT_PAYLOAD_LEN)) {
        g_last_sent = g_report;
        g_cnt.reports_sent++;
    } else {
        g_cnt.send_busy++;
    }
}

static void port_event_task(void) {
    for (uint8_t p = 1; p <= 2; p++) {
        uint32_t a = g_port_attach[p];
        uint32_t r = g_port_remove[p];
        if (a != g_port_attach_seen[p]) {
            g_port_attach_seen[p] = a;
            log8(DREC_PORT_EVENT, p, 1, 0, (uint8_t) a, (uint8_t) (a >> 8), (uint8_t) (a >> 16), (uint8_t) (a >> 24), 0, 0, true);
        }
        if (r != g_port_remove_seen[p]) {
            g_port_remove_seen[p] = r;
            log8(DREC_PORT_EVENT, p, 0, 0, (uint8_t) r, (uint8_t) (r >> 8), (uint8_t) (r >> 16), (uint8_t) (r >> 24), 0, 0, true);
        }
    }
}

// PHY-level port diagnostics every 2 s: reveals whether a device is electrically
// present (line state), whether the host stack sees it (connected), and whether
// SOF is running. See docs for the interpretation table.
static void port_phy_task(uint32_t t) {
    static uint32_t last;
    if ((uint32_t) (t - last) < 2000) {
        return;
    }
    last = t;
    for (uint8_t rhport = 1; rhport <= 2; rhport++) {
        root_port_t* root = PIO_USB_ROOT_PORT(rhport - 1);
        uint8_t flags = (root->initialized << 0) | (root->connected << 1) |
                        (root->suspended << 2) | (root->resetting << 3) |
                        (root->is_fullspeed << 4);
        uint8_t line = (uint8_t) pio_usb_bus_get_line_state(root);
        flags |= (line << 5);
        uint32_t sof = pio_usb_host_get_frame_number();
        log8(DREC_PORT_PHY, rhport, flags,
            (uint8_t) g_port_attach[rhport], (uint8_t) (g_port_attach[rhport] >> 8),
            (uint8_t) g_port_remove[rhport], (uint8_t) (g_port_remove[rhport] >> 8),
            (uint8_t) sof, (uint8_t) (sof >> 8), 0, false);
    }
}

static uint8_t heartbeat_flags(void) {
    uint8_t f = 0;
    if (g_console_configured) f |= HB_CONSOLE_CONFIGURED;
    if (g_auth_dev.present) f |= HB_AUTH_DEVICE_OK;
    if (g_input.wheel_valid) f |= HB_WHEEL_VALID;
    if (g_input.pedal_valid) f |= HB_PEDALS_VALID;
    if (g_port_attach[1] > g_port_remove[1]) f |= HB_PORT_A_ATTACHED;
    if (g_port_attach[2] > g_port_remove[2]) f |= HB_PORT_B_ATTACHED;
    if (g_suspended) f |= HB_SUSPENDED;
    return f;
}

static void heartbeat_task(uint32_t t) {
    static uint32_t last;
    if ((uint32_t) (t - last) < HEARTBEAT_MS) {
        return;
    }
    last = t;
    log_u16x4(DREC_HEARTBEAT, heartbeat_flags(), t / 1000, g_cnt.reports_sent, g_cnt.wheel_rx, g_cnt.pedal_rx, false);
    log_u16x4(DREC_HEARTBEAT2, (uint8_t) g_auth.ds, g_auth.jobs_ok, g_auth.delivered, g_auth.jobs_failed, g_cnt.console_out, false);
    log_u16x4(DREC_HEARTBEAT3, 0, g_diag.flash_dropped, g_diag.live_dropped, g_cnt.send_busy, g_cnt.input_rejects, false);
#if CFG_FFB_ENABLED
    log_u16x4(DREC_HEARTBEAT4, (uint8_t) (g_ffb.running | (g_ffb.out_ok << 1) | (g_ffb_use_control << 2)), g_ffb.rx_cmds,
        g_ffb.tx_packets, g_ffb.unsupported, g_ffb.max_gap_ms, false);
    uint8_t lmax, lavg;
    uint16_t mmax;
    ffb_take_window(&g_ffb, &lmax, &lavg, &mmax);
#if ADAPTER_GPRO
    static uint32_t tx_seen, in_seen;
    gpro_log_window(&g_gpro, g_ffb.tx_packets - tx_seen, g_gpro_in_sent - in_seen, mmax);
    tx_seen = g_ffb.tx_packets;
    in_seen = g_gpro_in_sent;
    static uint8_t rev_div;
    if (++rev_div >= 6) {  // every 30 s
        rev_div = 0;
        if (g_gpro.rev_cmds != 0 || g_rev.failed != 0) {
            rev_log();
        }
    }
#endif
    log_u16x4(DREC_HEARTBEAT5, 0, (uint32_t) lmax | ((uint32_t) lavg << 8), mmax, g_ffb.starts, g_ffb.tx_failed, false);
#endif
}

// ------------------------------------------------------------------ WS2812 LED driver
// Minimal bit-bang driver for the single WS2812 on GPIO16 (GRB order, ~800 kHz).
// The high time decides each bit (about 300 ns = 0, 700 ns = 1), so it is made of
// straight-line nop.w, one cycle each at SYS_CLK_HZ. A counted loop costs several cycles
// per turn: it stretched the zeros until the LED could read them as ones (full white,
// whatever the brightness). Interrupts are masked for the ~30 us frame.
// (nops written out, no .rept: GCC sizes an asm block by counting its lines.)
#define NOP4 "nop.w\n nop.w\n nop.w\n nop.w\n "
#define NOP12 NOP4 NOP4 NOP4
#define NOP36 NOP12 NOP12 NOP12
_Static_assert(SYS_CLK_HZ == 120000000, "WS2812 cycle counts below are for 120 MHz");

#define LED_LEVEL ((CFG_LED_BRIGHTNESS_PERCENT * 255 + 50) / 100)
#define LED_REFRESH_MS 250

static void __noinline ws2812_set(uint8_t r, uint8_t g, uint8_t b) {
    const uint8_t grb[3] = { g, r, b };
    uint32_t primask = save_and_disable_interrupts();
    for (int i = 0; i < 3; i++) {
        for (int bit = 7; bit >= 0; bit--) {
            if (grb[i] & (1u << bit)) {
                gpio_put(LED_PIN, 1);
                __asm volatile(NOP36 NOP36 NOP12);  // 700 ns high = 1
                gpio_put(LED_PIN, 0);
                __asm volatile(NOP36 NOP12 NOP12);
            } else {
                gpio_put(LED_PIN, 1);
                __asm volatile(NOP36);  // 300 ns high = 0
                gpio_put(LED_PIN, 0);
                __asm volatile(NOP36 NOP36 NOP36);
            }
        }
    }
    restore_interrupts(primask);
    // Latch: the line must then stay low for > 280 us; led_task spaces the frames.
}

// LED: fast blink = not configured by a host; double blink = configured but no valid
// auth controller; slow blink = waiting for / running authentication; solid = the
// console received a complete signature since its last auth reset.
static void led_task(uint32_t t) {
    bool on;
    if (!g_console_configured) {
        on = (t / 125) % 2;
    } else if (!g_auth_dev.present) {
        uint32_t p = t % 1500;
        on = p < 120 || (p >= 240 && p < 360);
    } else if (g_auth_delivered_since_f3 && !g_auth_in_progress) {
        on = true;
    } else {
        on = (t / 500) % 2;
    }
    // Send a frame only on a change (plus a slow refresh): the LED needs a quiet line to
    // latch, and USB interrupts are not masked on every pass of the main loop.
    static bool sent, last_on;
    static uint32_t last_ms;
    if (sent && (t == last_ms || (on == last_on && t - last_ms < LED_REFRESH_MS))) return;
    sent = true;
    last_on = on;
    last_ms = t;
    uint8_t level = on ? LED_LEVEL : 0;
    ws2812_set(level, level, level);
}

#if ADAPTER_BENCH
// ------------------------------------------------------------------ bench diagnostics (CDC)
// Line protocol, decoded by tools/adapter_monitor.py:
//   "L <32 hex>"  one diag record
//   "S <hex>"     live status snapshot (see bench_status_t)
// Input: "BOOTSEL" line, or setting 1200 baud, reboots into the USB bootloader.

typedef struct __attribute__((packed)) {
    uint32_t t_ms;
    uint8_t flags;
    uint8_t auth_state;
    uint8_t valid;  // bit0 steer, 1 hat, 2 throttle, 3 brake, 4 clutch
    uint8_t reserved;
    int32_t steer, hat, throttle, brake, clutch;
    uint8_t src_buttons[WHEEL_MAX_BUTTONS / 8];
    uint8_t g29_buttons[3];  // payload bytes 4..6
    uint8_t g29_btn3;        // payload byte 53
    uint16_t g29_wheel, g29_throttle, g29_brake, g29_clutch;
    uint32_t reports_sent, wheel_rx, pedal_rx;
    uint32_t auth_jobs_ok, auth_delivered, auth_jobs_failed;
    int16_t ffb_mag;   // last magnitude sent to the wheelbase (-10000..10000)
    uint8_t ffb_flags; // bit0 running, bit1 output format ok, bit2 control-transfer mode, bit3 enabled
    uint8_t ffb_pct;   // cap
    uint32_t ffb_rx;   // console FFB commands
} bench_status_t;

static const char hexdig[] = "0123456789abcdef";

static uint32_t hex_line(char* out, char tag, const uint8_t* p, uint32_t n) {
    uint32_t k = 0;
    out[k++] = tag;
    out[k++] = ' ';
    for (uint32_t i = 0; i < n; i++) {
        out[k++] = hexdig[p[i] >> 4];
        out[k++] = hexdig[p[i] & 15];
    }
    out[k++] = '\n';
    return k;
}

static void bench_task(uint32_t t) {
    static uint32_t last_status;
    static char rx_line[24];
    static uint8_t rx_len;
    char line[2 + 2 * sizeof(bench_status_t) + 2];

    while (tud_cdc_available()) {
        int c = tud_cdc_read_char();
        if (c == '\n' || c == '\r') {
            rx_line[rx_len] = 0;
            if (strcmp(rx_line, "BOOTSEL") == 0) {
                reset_usb_boot(0, 0);
            } else if (strncmp(rx_line, "FFBTEST ", 8) == 0) {
                // Raw magnitude -10000..10000 before the cap, 600 ms, invert not applied.
                int v = atoi(&rx_line[8]);
                ffb_test(&g_ffb, (int16_t) (v > 10000 ? 10000 : v < -10000 ? -10000 : v), 600, t);
                log8(DREC_FFB, 100, (uint8_t) v, (uint8_t) ((uint16_t) v >> 8), 0, 0, 0, 0, 0, 0, true);
            }
            rx_len = 0;
        } else if (rx_len < sizeof(rx_line) - 1) {
            rx_line[rx_len++] = (char) c;
        }
    }

    // Records stay in the RAM ring until a terminal has the port open (DTR set);
    // TinyUSB's CDC FIFO overwrites itself while nobody is reading.
    diag_rec_t r;
    while (tud_cdc_connected() && tud_cdc_write_available() >= 2 + 32 + 1 && diag_live_peek(&g_diag, &r)) {
        uint32_t n = hex_line(line, 'L', (const uint8_t*) &r, sizeof(r));
        tud_cdc_write(line, n);
        diag_live_consume(&g_diag);
    }

    if ((uint32_t) (t - last_status) >= 50 && tud_cdc_write_available() >= (int) (2 + 2 * sizeof(bench_status_t) + 1)) {
        last_status = t;
        bench_status_t s;
        memset(&s, 0, sizeof(s));
        s.t_ms = t;
        s.flags = heartbeat_flags();
        s.auth_state = (uint8_t) g_auth.ds;
        // Locals, not &s.field: the struct is packed and the M0+ faults on unaligned words.
        int32_t steer = 0, hat = 0, thr = 0, brk = 0, clu = 0;
        if (input_raw_steer(&g_input, &steer)) s.valid |= 0x01;
        if (input_raw_hat(&g_input, &hat)) s.valid |= 0x02;
        if (input_raw_throttle(&g_input, &thr)) s.valid |= 0x04;
        if (input_raw_brake(&g_input, &brk)) s.valid |= 0x08;
        if (input_raw_clutch(&g_input, &clu)) s.valid |= 0x10;
        s.steer = steer;
        s.hat = hat;
        s.throttle = thr;
        s.brake = brk;
        s.clutch = clu;
        memcpy(s.src_buttons, g_src_buttons, sizeof(s.src_buttons));
        memcpy(s.g29_buttons, &g_report.b[G29_OFS_BTN0], 3);
        s.g29_btn3 = g_report.b[G29_OFS_BTN3];
        s.g29_wheel = g29_get_u16(&g_report, G29_OFS_WHEEL);
        s.g29_throttle = g29_get_u16(&g_report, G29_OFS_THROTTLE);
        s.g29_brake = g29_get_u16(&g_report, G29_OFS_BRAKE);
        s.g29_clutch = g29_get_u16(&g_report, G29_OFS_CLUTCH);
        s.reports_sent = g_cnt.reports_sent;
        s.wheel_rx = g_cnt.wheel_rx;
        s.pedal_rx = g_cnt.pedal_rx;
        s.auth_jobs_ok = g_auth.jobs_ok;
        s.auth_delivered = g_auth.delivered;
        s.auth_jobs_failed = g_auth.jobs_failed;
        s.ffb_mag = g_ffb.sent_mag;
        s.ffb_flags = (uint8_t) (g_ffb.running | (g_ffb.out_ok << 1) | (g_ffb_use_control << 2) | (CFG_FFB_ENABLED << 3));
        s.ffb_pct = g_ffb.strength_percent;
        s.ffb_rx = g_ffb.rx_cmds;
        uint32_t n = hex_line(line, 'S', (const uint8_t*) &s, sizeof(s));
        tud_cdc_write(line, n);
    }
    tud_cdc_write_flush();
}

void tud_cdc_line_coding_cb(uint8_t itf, cdc_line_coding_t const* coding) {
    (void) itf;
    if (coding->bit_rate == 1200) {
        reset_usb_boot(0, 0);
    }
}
#endif

// ------------------------------------------------------------------ main

int main(void) {
    gpio_init(LED_PIN);
    gpio_set_dir(LED_PIN, GPIO_OUT);
    gpio_put(LED_PIN, 0);  // WS2812 data line idles low

    diag_init(&g_diag);
    g_diag.live_enabled = ADAPTER_BENCH;
    auth_init(&g_auth, auth_event, NULL);
#if ADAPTER_GPRO
    // The direction is applied in gpro.c: ffb.c's timed override ignores its own setting.
    ffb_init(&g_ffb, CFG_GPRO_STRENGTH_PERCENT, false, ffb_event, NULL);
    gpro_init(&g_gpro, CFG_GPRO_FFB_INVERT, CFG_GPRO_TF_GAIN_PERCENT, CFG_GPRO_TF_LIMIT_PERCENT, CFG_BASE_ROTATION_DEGREES,
        gpro_event, NULL);
#else
    ffb_init(&g_ffb, CFG_FFB_STRENGTH_PERCENT, CFG_FFB_INVERT, ffb_event, NULL);
#endif
    g29_report_neutral(&g_report);
    memset(&g_last_sent, 0xFF, sizeof(g_last_sent));

    // Prepare this boot's flash log slot before USB starts (erasing takes ~0.6 s).
    uint8_t rr = reset_reason();
    uint16_t clk_mhz = (uint16_t) (clock_get_hz(clk_sys) / 1000000u);
    bool flash_ok = ((uintptr_t) &__flash_binary_end - XIP_BASE) <= DIAG_FLASH_REGION_OFFSET &&
                    diag_flash_open(&g_diag, &g_flash_ops, FW_VERSION, FW_VARIANT, rr, clk_mhz);
    log8(DREC_BOOT, FW_VARIANT, (uint8_t) g_diag.boot_counter, (uint8_t) (g_diag.boot_counter >> 8),
        (uint8_t) (g_diag.boot_counter >> 16), (uint8_t) (g_diag.boot_counter >> 24), rr, (uint8_t) clk_mhz,
        (uint8_t) FW_VERSION, (uint8_t) (FW_VERSION >> 8), true);
    if (!flash_ok) {
        log8(DREC_ERROR, 1, 0, 0, 0, 0, 0, 0, 0, 0, true);
    }

    // Port A is the default root port on GPIO12/13 (the USB-A socket); port B is added
    // after host init on the same PIO state machines (Pico-PIO-USB discussion 72,
    // jfedor2 r2026-11-07).
    pio_usb_configuration_t pio_cfg = PIO_USB_DEFAULT_CONFIG;
    pio_cfg.pin_dp = 12;
    tuh_configure(BOARD_TUH_RHPORT, TUH_CFGID_RPI_PIO_USB_CONFIGURATION, &pio_cfg);
    tusb_init();
    int add = pio_usb_host_add_port(PORT_B_DP_PIN, PIO_USB_PINOUT_DPDM);
    if (add != 0) {
        log8(DREC_ERROR, 2, (uint8_t) add, 0, 0, 0, 0, 0, 0, 0, true);
    }

    watchdog_enable(WATCHDOG_MS, true);

    while (true) {
        tuh_task();
        tud_task();
        uint32_t t = now_ms();
        auth_task(t);
        simagic_init_task(t);
        report_task(t);
        ffb_task(t);
#if ADAPTER_GPRO
        gpro_task();
        rev_task(t);
#endif
        port_event_task();
        port_phy_task(t);
        heartbeat_task(t);
        led_task(t);
#if ADAPTER_BENCH
        bench_task(t);
#endif
        diag_flash_service(&g_diag, t);
        watchdog_update();
    }
}
