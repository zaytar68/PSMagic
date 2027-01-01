// Rig input (Simagic wheel + VRS pedals) -> console input report (pure C).
#ifndef INPUT_MAP_H
#define INPUT_MAP_H

#include <stdbool.h>
#include <stdint.h>

#include "devices.h"
#include "wheel_report.h"

typedef struct {
    uint8_t source_button;  // 1-based
    wheel_button_t target;
    uint8_t min_hold_ms;    // 0 = report exactly as the source; >0 = keep short pulses visible
} button_map_entry_t;

// Per-target hold timers for button_map_entry_t.min_hold_ms.
typedef struct {
    uint32_t until[WHEEL_BTN_COUNT];
    bool active[WHEEL_BTN_COUNT];
} input_holds_t;

typedef struct {
    const button_map_entry_t* map;
    uint8_t map_len;
    bool steer_invert;
    bool pedals_rise_when_pressed;
    // Pedals plugged into the wheelbase: WHEEL_AXIS_* index or WHEEL_AXIS_NONE.
    uint8_t base_throttle_axis, base_brake_axis, base_clutch_axis;
    bool base_pedals_rise_when_pressed;
} input_config_t;

#define INPUT_MAX_PAYLOAD 64

typedef struct {
    // layouts (from the devices' report descriptors)
    bool wheel_layout_ok;
    wheel_layout_t wheel_layout;
    bool pedal_layout_ok;
    pedal_layout_t pedal_layout;

    // latest payloads (report ID byte excluded); valid only after the first report
    bool wheel_valid;
    uint16_t wheel_len;
    uint8_t wheel_payload[INPUT_MAX_PAYLOAD];
    bool pedal_valid;
    uint16_t pedal_len;
    uint8_t pedal_payload[INPUT_MAX_PAYLOAD];
} input_state_t;

// Which steering wheel is on the base, from one byte of the base's input report.
#define INPUT_RIM_PAYLOAD_OFS 27  // byte 28 of the packet, report ID included
#define INPUT_RIM_STABLE 100      // equal reports in a row before a change counts (about 0.1 s)

typedef struct {
    uint8_t current;    // last stable value, 0 = none seen yet
    uint8_t candidate;
    uint8_t count;
} input_rim_t;

// Feeds one wheel report; returns true when another wheel has settled (see rim->current).
// 0 (no wheel connected) never counts as a wheel.
bool input_rim_update(input_rim_t* rim, const input_state_t* s);

// Linear, full-resolution mapping of [lmin, lmax] onto [0, 65535] with clamping.
uint16_t input_scale_u16(int32_t v, int32_t lmin, int32_t lmax);

// Stores a raw report (report ID at raw[0] if the layout uses report IDs).
// Returns false and leaves the state unchanged if the report is not the input
// report described by the layout.
bool input_wheel_report(input_state_t* s, const uint8_t* raw, uint16_t len);
bool input_pedal_report(input_state_t* s, const uint8_t* raw, uint16_t len);
void input_wheel_lost(input_state_t* s);
void input_pedal_lost(input_state_t* s);

// Source button state (1-based); false when unknown.
bool input_wheel_button(const input_state_t* s, uint16_t n);

// One of the six extra wheel axes (WHEEL_AXIS_* index); false when absent.
bool input_wheel_axis(const input_state_t* s, uint8_t idx, int32_t* v);

// Builds the full console report. Missing sources give neutral values.
void input_build_report(const input_state_t* s, const input_config_t* cfg, wheel_report_t* out);

// Applies min_hold_ms: a press of a source with a hold time keeps its (non-dpad)
// target pressed until now + hold. Returns true while a hold is running and sets
// *next_ms to when the report must be rebuilt.
bool input_apply_holds(const input_state_t* s, const input_config_t* cfg, input_holds_t* h, wheel_report_t* out,
    uint32_t now_ms, uint32_t* next_ms);

// Raw source values for diagnostics; return false when unavailable.
bool input_raw_steer(const input_state_t* s, int32_t* v);
bool input_raw_hat(const input_state_t* s, int32_t* v);
bool input_raw_throttle(const input_state_t* s, int32_t* v);
bool input_raw_brake(const input_state_t* s, int32_t* v);
bool input_raw_clutch(const input_state_t* s, int32_t* v);

#endif
