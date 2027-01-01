// Console-facing Logitech G PRO (PlayStation mode, 046D:C269): force feedback interface.
//
// TRIAL BUILD ONLY (ADAPTER_GPRO=1, target ps5_adapter_gpro). The G29 builds do not
// contain any of this.
//
// What the console sees and sends (hardware findings of others, not yet of this rig):
//   ghj1214kr/rp-wheel-bridge docs/ps5.md, docs/drivehub.md (MIT/Apache-2.0): identity,
//     GT7's set-up sequence, 16-bit force ~770 times per second, TRUEFORCE samples;
//   mescon/logitech-trueforce-linux-driver docs/TRUEFORCE_PROTOCOL.md: packet layout and
//     the wheel's replies;
//   ghj1214kr/rp-wheel-bridge issue 1: complete capture of a real G PRO with a PS5 and GT7.
//
// Interface 2, report 0x01 in both directions: 01 00 00 00 <cmd> <seq> <payload>.
//   cmd 01  bytes 6-7 force (u16 LE, 0x8000 = none), byte 10 new samples, byte 11 0x0D when
//           samples are valid, bytes 12-63 a window of 13 samples (u16 LE, each twice)
//   cmd 05  parameter query, answered with a float; 07, 06, 0E, 04, 03: see gpro.c
//
// The wheelbase takes one constant force at most once per USB frame, so the 4 kHz samples
// are averaged between two packets and added to the force: vibrations above a few hundred
// hertz are lost.
#ifndef GPRO_H
#define GPRO_H

#include <stdbool.h>
#include <stdint.h>

#define GPRO_VID 0x046D
#define GPRO_PID 0xC269
#define GPRO_BCD_DEVICE 0x3300

#define GPRO_ITF_INPUT 0
#define GPRO_ITF_HIDPP 1
#define GPRO_ITF_FFB 2

#define GPRO_REPORT_LEN 64  // report ID included
#define GPRO_WINDOW 13      // samples per packet

#define GPRO_IF0_DESC_LEN 193
#define GPRO_HIDPP_DESC_LEN 84
#define GPRO_FFB_DESC_LEN 30
#define GPRO_FEATURE_31_LEN 253  // report ID included
extern const uint8_t gpro_if0_report_desc[GPRO_IF0_DESC_LEN];
extern const uint8_t gpro_hidpp_report_desc[GPRO_HIDPP_DESC_LEN];
extern const uint8_t gpro_ffb_report_desc[GPRO_FFB_DESC_LEN];
extern const uint8_t gpro_feature_0x03[47];  // payload, report ID excluded
extern const uint8_t gpro_feature_0x31_head[98];  // report ID included, zeros follow

typedef enum {
    GPRO_EV_SETUP = 1,  // d: cmd, seq, six payload bytes
    GPRO_EV_RANGE,      // d: degrees u16
    GPRO_EV_IF0_CMD,    // d: seven command bytes (output report 0x30)
    GPRO_EV_WINDOW,     // d: force packets, packets with samples, max |force|, max |sample| (u16)
    GPRO_EV_WINDOW2,    // d: packets to the base, reports to the console, max |magnitude|, bad packets (u16)
    // 6 and 7 belong to trial 2
    GPRO_EV_POSITION = 8,  // d: last position reported, range in degrees, max TRUEFORCE buffer fill (u16)
    GPRO_EV_REV_LEDS,      // d: rev light commands u16, highest mask, last mask, reports to the base u16, failures u16
    GPRO_EV_RIM,           // d: reply length, rim id, reply bytes 1-6 (wheelbase feature report 0x23)
    GPRO_EV_BUTTON_MAP,    // d: wheel byte of the base's input report, map in use (0 GT Neo, 1 330)
} gpro_event_t;

typedef void (*gpro_event_cb_t)(void* ctx, gpro_event_t ev, const uint8_t d[8]);

#define GPRO_REPLY_QUEUE 32

typedef struct {
    uint8_t cmd, seq;
    uint8_t arg;
    uint8_t f[4];
} gpro_reply_t;

typedef struct {
    // configuration
    bool invert;
    uint8_t tf_gain_percent;   // 100 = samples on the same scale as the force
    uint8_t tf_limit_percent;  // vibration alone never exceeds this share of the force scale
    uint16_t base_degrees;     // rotation the wheelbase itself is set to
    gpro_event_cb_t ev;
    void* ev_ctx;

    // force stream
    bool streaming;
    int32_t force;          // -32768..32767
    uint32_t last_force_ms;
    int32_t sample_sum;
    uint32_t sample_count;
    int32_t sample_hold;    // average of the last batch
    uint32_t last_sample_ms;

    // console session
    uint16_t range_degrees;  // 0 = not set by the console
    bool status_on;          // the wheel streams status reports
    uint8_t status_seq;
    uint16_t last_pos;
    int32_t speed, speed_offset;  // status units per second; position at the last update
    uint32_t speed_us;
    bool speed_valid;
    uint8_t tf_fill;         // samples the wheel would still have to play
    uint32_t fill_us;
    gpro_reply_t reply[GPRO_REPLY_QUEUE];
    uint8_t reply_head, reply_count;

    // rev lights
    uint8_t rev_mask;        // bits 0-4, as last sent by the game
    uint8_t rev_max;         // since the last log line
    uint16_t rev_cmds;       // since the last log line

    // statistics
    uint32_t setup_logged, param_logged, stream_logged, if0_logged;
    uint32_t win_force, win_tf, win_bad;
    uint16_t win_max_force, win_max_sample, win_max_fill;
    uint32_t replies_dropped;
} gpro_t;

void gpro_init(gpro_t* g, bool invert, uint8_t tf_gain_percent, uint8_t tf_limit_percent, uint16_t base_degrees,
    gpro_event_cb_t ev, void* ctx);

// Console gone or suspended: no force, no pending reply, set-up starts over.
void gpro_reset(gpro_t* g);

// Interface 2 output report, report ID included. Short packets are allowed.
void gpro_ffb_out(gpro_t* g, const uint8_t* buf, uint16_t len, uint32_t now_ms);

// Interface 0 output report 0x30 (G29-style commands), report ID excluded. The rev lights
// are kept for gpro_rev_report(), the rest is only logged.
void gpro_if0_out(gpro_t* g, const uint8_t* cmd, uint16_t len);

// Next interface 2 input report (report ID included); false when there is none.
bool gpro_next_in(gpro_t* g, uint32_t now_us, uint16_t wheel, uint8_t out[GPRO_REPORT_LEN]);

// Magnitude for the wheelbase (-10000..10000, before the strength cap). Consumes the
// samples received since the last call. False when the console is not streaming force.
bool gpro_take_mag(gpro_t* g, uint32_t now_ms, int16_t* mag);

// Wheelbase telemetry report (feature 0x91, sub-command 4, report ID included) lighting the
// rim's own rev pattern. Returns the lit share in LEDs of the G PRO (0..5); always 0 when
// the game no longer sends force, so that no light stays on.
#define GPRO_REV_REPORT_LEN 62
uint8_t gpro_rev_report(const gpro_t* g, uint32_t now_ms, uint8_t out[GPRO_REV_REPORT_LEN]);

// Steering on the scale the console asked for: a real G PRO reaches full scale at the end
// of the range set by the game, the wheelbase at the end of its own range.
uint16_t gpro_scale_steer(const gpro_t* g, uint16_t wheel);

// Reads and clears the statistics; base_packets, in_reports and max_mag come from the caller.
void gpro_log_window(gpro_t* g, uint32_t base_packets, uint32_t in_reports, uint16_t max_mag);

#endif
