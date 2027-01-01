// Logitech G PRO (PlayStation mode) force feedback interface. See gpro.h.
#include "gpro.h"

#include <string.h>

#define CMD_STREAM 0x01
#define CMD_STATUS 0x02
#define CMD_START 0x03
#define CMD_STOP 0x04
#define CMD_PARAM 0x05
#define CMD_SLOT 0x06
#define CMD_QUERY 0x07
#define CMD_RANGE 0x0E

#define SAMPLES_VALID 0x0D
#define FORCE_TIMEOUT_MS 250  // GT7 streams all the time, menus and pits included
#define SAMPLE_TIMEOUT_MS 20
#define SETUP_LOG_MAX 200   // parameter queries excepted
#define PARAM_LOG_MAX 50    // one full round
#define STREAM_LOG_MAX 24
#define SPEED_STEP_US 8000
#define SAMPLE_US 250  // the wheel plays 4000 samples per second
#define IF0_LOG_MAX 40
#define DEFAULT_RANGE 1080  // what GT7 sets in its menus

// Bytes 17-20 of the reports that answer the set-up (G PRO capture).
static const uint8_t TF_LEVEL[4] = { 0xFF, 0xFF, 0xFF, 0xFF };  // onboard TRUEFORCE level, 100 %
static const uint8_t VALUE_11[4] = { 0x00, 0x00, 0xF0, 0x41 };  // 30.0, meaning unknown

static void put_u16(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t) v;
    p[1] = (uint8_t) (v >> 8);
}

static uint16_t get_u16(const uint8_t* p) {
    return (uint16_t) (p[0] | (p[1] << 8));
}

static uint16_t abs_u16(int32_t v) {
    return (uint16_t) (v < 0 ? -v : v);
}

static uint16_t sat_u16(uint32_t v) {
    return (uint16_t) (v > 0xFFFF ? 0xFFFF : v);
}

void gpro_init(gpro_t* g, bool invert, uint8_t tf_gain_percent, uint8_t tf_limit_percent, uint16_t base_degrees,
    gpro_event_cb_t ev, void* ctx) {
    memset(g, 0, sizeof(*g));
    g->invert = invert;
    g->tf_gain_percent = tf_gain_percent;
    g->tf_limit_percent = tf_limit_percent > 100 ? 100 : tf_limit_percent;
    g->base_degrees = base_degrees;
    g->ev = ev;
    g->ev_ctx = ctx;
    g->last_pos = 0x8000;
}

void gpro_reset(gpro_t* g) {
    g->streaming = false;
    g->force = 0;
    g->sample_sum = 0;
    g->sample_count = 0;
    g->sample_hold = 0;
    g->range_degrees = 0;
    g->status_on = false;
    g->reply_count = 0;
    g->speed = 0;
    g->speed_valid = false;
    g->tf_fill = 0;
    g->rev_mask = 0;
}

static void emit(gpro_t* g, gpro_event_t ev, const uint8_t d[8]) {
    if (g->ev) {
        g->ev(g->ev_ctx, ev, d);
    }
}

// ---------------------------------------------------------------- console -> wheel

static void queue_reply(gpro_t* g, uint8_t cmd, uint8_t seq, uint8_t arg, const uint8_t* f) {
    if (g->reply_count >= GPRO_REPLY_QUEUE) {
        g->replies_dropped++;
        return;
    }
    gpro_reply_t* r = &g->reply[(g->reply_head + g->reply_count) % GPRO_REPLY_QUEUE];
    g->reply_count++;
    r->cmd = cmd;
    r->seq = seq;
    r->arg = arg;
    memset(r->f, 0, sizeof(r->f));
    if (f != NULL) {
        memcpy(r->f, f, sizeof(r->f));
    }
}

static void stream_packet(gpro_t* g, const uint8_t* p, uint16_t len, uint32_t now_ms) {
    g->force = (int32_t) get_u16(&p[6]) - 0x8000;
    g->streaming = true;
    g->last_force_ms = now_ms;
    g->win_force++;
    if (abs_u16(g->force) > g->win_max_force) {
        g->win_max_force = abs_u16(g->force);
    }
    if (len < GPRO_REPORT_LEN || p[10] == 0 || p[11] != SAMPLES_VALID) {
        return;
    }
    g->tf_fill = p[10] > 255 - g->tf_fill ? 255 : g->tf_fill + p[10];
    if (g->tf_fill > g->win_max_fill) {
        g->win_max_fill = g->tf_fill;
    }
    uint8_t n = p[10] > GPRO_WINDOW ? GPRO_WINDOW : p[10];
    for (uint8_t i = 0; i < n; i++) {
        // Oldest first; the new samples are the last n of the window.
        int32_t s = (int32_t) get_u16(&p[12 + 4 * (GPRO_WINDOW - n + i)]) - 0x8000;
        g->sample_sum += s;
        g->sample_count++;
        if (abs_u16(s) > g->win_max_sample) {
            g->win_max_sample = abs_u16(s);
        }
    }
    if (g->sample_count > 400) {  // nobody is taking them (no wheelbase): keep the sum bounded
        g->sample_sum = 0;
        g->sample_count = 0;
    }
    g->last_sample_ms = now_ms;
    g->win_tf++;
}

void gpro_ffb_out(gpro_t* g, const uint8_t* buf, uint16_t len, uint32_t now_ms) {
    if (len < 6 || buf[0] != 0x01 || len > GPRO_REPORT_LEN) {
        g->win_bad++;
        return;
    }
    // Packets are cut after their last useful byte: the missing ones are zero.
    uint8_t p[GPRO_REPORT_LEN];
    memset(p, 0, sizeof(p));
    memcpy(p, buf, len);
    uint8_t cmd = p[4], seq = p[5];
    g->status_seq = seq;

    if (cmd == CMD_STREAM) {
        if (len < 8) {
            g->win_bad++;
            return;
        }
        // A wheel answers every stream packet with a status report, from the first one,
        // which also brings reports 10 and 11.
        if (!g->status_on) {
            g->status_on = true;
            queue_reply(g, 0x10, seq, 0, TF_LEVEL);
            queue_reply(g, 0x11, seq, 0, VALUE_11);
        }
        if (g->stream_logged < STREAM_LOG_MAX) {
            g->stream_logged++;
            emit(g, GPRO_EV_SETUP, (const uint8_t[8]) { cmd, seq, p[6], p[7], p[8], p[9], p[10], p[11] });
        }
        stream_packet(g, p, len, now_ms);
        return;
    }

    uint32_t* logged = cmd == CMD_PARAM ? &g->param_logged : &g->setup_logged;
    if (*logged < (cmd == CMD_PARAM ? PARAM_LOG_MAX : SETUP_LOG_MAX)) {
        (*logged)++;
        emit(g, GPRO_EV_SETUP, (const uint8_t[8]) { cmd, seq, p[6], p[7], p[8], p[9], p[10], p[11] });
    }
    switch (cmd) {
        case CMD_PARAM:
            queue_reply(g, CMD_PARAM, seq, p[6], NULL);
            break;
        case CMD_QUERY:
            queue_reply(g, CMD_QUERY, seq, 0, NULL);
            break;
        case CMD_SLOT:
            // p[7]: slot. Slots 4 and 5 were answered by the status stream only.
            if (p[7] == 1 || p[7] == 2) queue_reply(g, 0x10, seq, 0, TF_LEVEL);
            if (p[7] == 3) queue_reply(g, 0x11, seq, 0, VALUE_11);
            if (p[7] == 6) queue_reply(g, 0x13, seq, 0, NULL);
            break;
        case CMD_RANGE: {
            float deg;
            uint32_t u = (uint32_t) get_u16(&p[6]) | ((uint32_t) get_u16(&p[8]) << 16);
            memcpy(&deg, &u, sizeof(deg));
            if (deg >= 90.0f && deg <= 2700.0f) {
                g->range_degrees = (uint16_t) (deg + 0.5f);
                g->speed_valid = false;  // the position scale changes
                uint8_t d[8] = { 0 };
                put_u16(d, g->range_degrees);
                emit(g, GPRO_EV_RANGE, d);
            }
            queue_reply(g, 0x14, seq, 0, &p[6]);
            break;
        }
        case CMD_STOP:
            g->streaming = false;
            g->force = 0;
            g->sample_sum = 0;
            g->sample_count = 0;
            g->sample_hold = 0;
            g->status_on = true;
            break;
        case CMD_START:
            g->status_on = true;
            break;
        default:
            break;  // 09, 0B, 0C: no reply of their own
    }
}

// Facts from public work on the same wheelbase family (no code taken): goodgoodmaybebad/
// hid-center docs/03-telemetry.md, Sidyk/SIMAGIC-RF-Connection docs/host-protocol.md,
// proelio57/neo-simhub-bridge docs/PROTOCOL.md. Sub-commands 0-3 of the same report write
// the rim's stored configuration: never send them.
#define REV_STALE_MS 1000
#define REV_NOMINAL_MAX_RPM 10000u  // the game gives no rpm, only lights

uint8_t gpro_rev_report(const gpro_t* g, uint32_t now_ms, uint8_t out[GPRO_REV_REPORT_LEN]) {
    uint8_t lit = 0;
    if (g->streaming && (uint32_t) (now_ms - g->last_force_ms) < REV_STALE_MS) {
        for (uint8_t m = g->rev_mask; m != 0; m >>= 1) {
            lit += m & 1u;
        }
    }
    uint8_t percent = lit == 0 ? 0 : (uint8_t) (80u + 4u * lit);  // 84..100
    uint16_t rpm = (uint16_t) (percent * (REV_NOMINAL_MAX_RPM / 100u));
    memset(out, 0, GPRO_REV_REPORT_LEN);
    out[0] = 0x91;
    out[1] = 0x04;
    out[3] = (uint8_t) (rpm >> 8);
    out[4] = (uint8_t) rpm;
    out[5] = (uint8_t) ((10u - 2u * lit) << 4);  // stored pattern: 10 = dark, 0 = all lit
    out[6] = 0x10;
    out[9] = 100;
    out[14] = percent;
    memset(&out[32], 0xEF, 4);
    memset(&out[36], 0x01, 5);
    return lit;
}

void gpro_if0_out(gpro_t* g, const uint8_t* cmd, uint16_t len) {
    if (len >= 2 && cmd[0] == 0xF8 && cmd[1] == 0x12) {
        if (len >= 3) {
            g->rev_mask = cmd[2] & 0x1F;
            g->rev_cmds++;
            if (g->rev_mask > g->rev_max) {
                g->rev_max = g->rev_mask;
            }
        }
        return;
    }
    if (g->if0_logged >= IF0_LOG_MAX) {
        return;
    }
    g->if0_logged++;
    uint8_t d[8] = { 0 };
    memcpy(d, cmd, len < 7 ? len : 7);
    emit(g, GPRO_EV_IF0_CMD, d);
}

// ---------------------------------------------------------------- wheel -> console

// Values of a real G PRO, recorded by ghj1214kr between the wheel and a PS5 running GT7
// (https://github.com/ghj1214kr/rp-wheel-bridge/issues/1, test_30_if2_full_public.txt). GT7
// uses them: with the values of another wheel it asked for that wheel's 2700 degree range.
static const struct {
    uint8_t index, f[4];  // float, little endian
} PARAMS[] = {
    { 0x00, { 0x00, 0x00, 0x00, 0x40 } },  // 2
    { 0x01, { 0x00, 0x00, 0x80, 0x3F } },  // 1
    { 0x02, { 0x00, 0x00, 0x00, 0x47 } },  // 32768
    { 0x03, { 0x00, 0xFF, 0x7F, 0x47 } },  // 65535
    { 0x04, { 0x00, 0x00, 0x80, 0x46 } },  // 16384
    { 0x05, { 0x00, 0x00, 0x80, 0x3F } },  // 1
    { 0x06, { 0x00, 0x00, 0x80, 0x3F } },  // 1
    { 0x07, { 0x00, 0x00, 0xC8, 0x40 } },  // 6.25
    { 0x08, { 0x00, 0x00, 0xC8, 0x40 } },  // 6.25
    { 0x09, { 0xCD, 0xCC, 0x4C, 0x3F } },  // 0.8
    { 0x0A, { 0x00, 0x00, 0x80, 0x3F } },  // 1
    { 0x0B, { 0xAE, 0x47, 0x61, 0x3F } },  // 0.88
    { 0x0C, { 0xE4, 0xCB, 0x96, 0x41 } },  // 18.8496
    { 0x0D, { 0xDB, 0x0F, 0xC9, 0x3F } },  // 1.5708
    { 0x0E, { 0xE4, 0xCB, 0x16, 0xC1 } },  // -9.42478
    { 0x0F, { 0xE4, 0xCB, 0x16, 0x41 } },  // 9.42478
    { 0x10, { 0x00, 0x00, 0x50, 0x41 } },  // 13
    { 0x11, { 0x00, 0x00, 0x00, 0x40 } },  // 2
    { 0x12, { 0x00, 0x00, 0x7A, 0x45 } },  // 4000
    { 0x13, { 0x00, 0x00, 0x20, 0x41 } },  // 10
    { 0x14, { 0x00, 0x00, 0xFA, 0x44 } },  // 2000
    { 0x15, { 0x00, 0x00, 0xE1, 0x43 } },  // 450
    { 0x16, { 0x00, 0x00, 0x00, 0x00 } },  // 0
    { 0x17, { 0x00, 0x00, 0x00, 0x00 } },  // 0
    { 0x18, { 0x00, 0x00, 0x20, 0x42 } },  // 40
    { 0x19, { 0x00, 0x00, 0x00, 0x00 } },  // 0
    { 0x1A, { 0x00, 0x00, 0x00, 0x00 } },  // 0
    { 0x1B, { 0x00, 0x00, 0x00, 0x00 } },  // 0
    { 0x1C, { 0x00, 0x00, 0x00, 0x00 } },  // 0
    { 0x1D, { 0x00, 0x00, 0x80, 0x40 } },  // 4
    { 0x2B, { 0x00, 0x00, 0x80, 0x3F } },  // 1
    { 0x2C, { 0xCD, 0xCC, 0xCC, 0x3C } },  // 0.025
    { 0x2D, { 0xCD, 0xCC, 0xCC, 0x3D } },  // 0.1
    { 0x2E, { 0x00, 0x00, 0x40, 0x40 } },  // 3
    { 0x2F, { 0xEC, 0x51, 0x78, 0x3F } },  // 0.97
    { 0x30, { 0x00, 0x00, 0x00, 0x40 } },  // 2
    { 0x31, { 0x00, 0x00, 0x80, 0x3F } },  // 1
    { 0x32, { 0x00, 0x00, 0x80, 0x3F } },  // 1
    { 0x33, { 0x00, 0x00, 0xAF, 0x43 } },  // 350
    { 0x34, { 0x00, 0x00, 0x80, 0x3F } },  // 1
    { 0x35, { 0x00, 0x00, 0x80, 0x3F } },  // 1
    { 0x36, { 0x00, 0x00, 0x80, 0x3F } },  // 1
    { 0x37, { 0x00, 0x00, 0x80, 0xBF } },  // -1
    { 0x38, { 0x00, 0x00, 0x80, 0x3F } },  // 1
    { 0x39, { 0x00, 0x00, 0x80, 0xBF } },  // -1
    { 0x3A, { 0x00, 0x00, 0x00, 0x40 } },  // 2
    { 0x3B, { 0x00, 0x00, 0xF0, 0x41 } },  // 30
    { 0x3C, { 0x00, 0x00, 0x80, 0x3F } },  // 1
};

static const uint8_t* param_value(uint8_t index) {
    for (uint8_t i = 0; i < sizeof(PARAMS) / sizeof(PARAMS[0]); i++) {
        if (PARAMS[i].index == index) {
            return PARAMS[i].f;
        }
    }
    return NULL;
}

// The last byte makes the sum of all bytes after the 4-byte header zero:
// true for every report of the G PRO capture.
static void put_checksum(uint8_t* out, uint8_t at) {
    uint8_t sum = 0;
    for (uint8_t i = 4; i < at; i++) {
        sum = (uint8_t) (sum + out[i]);
    }
    out[at] = (uint8_t) (0u - sum);
}

// Steering relative to the centre, in status units: full scale (32768) at a quarter of the
// range set by the game. Stops at the end of that range, as the rim of a real wheel does.
static int32_t status_offset(const gpro_t* g, uint16_t wheel) {
    int32_t range = g->range_degrees ? g->range_degrees : DEFAULT_RANGE;
    int32_t base = g->base_degrees ? g->base_degrees : range;
    int32_t d = ((int32_t) wheel - 0x8000) * 2 * base / range;
    return d > 65535 ? 65535 : d < -65535 ? -65535 : d;
}

// Status report layout (G PRO capture; GT7 reads the steering here, not on interface 0):
//   6-8   slow value, 0x005FFD at rest, seen between 0x5B61 and 0x6837 while driving. Its
//         meaning is unknown; it roughly follows the position, reversed
//   9-10  position, mirrored from the input axis, wrapping: the game counts the turns
//         (direction and scale found by carleo84-png, same issue)
//   11-12 previous position          13-16 microseconds
//   17-20 speed, 0x80000000 = still (report 02 only). Scale unknown: units per second here
//   21    samples waiting in the TRUEFORCE buffer, from which the game paces its packets
static void put_status(gpro_t* g, uint8_t* out, uint8_t cmd, uint8_t seq, const uint8_t f[4], uint32_t now_us,
    uint16_t wheel) {
    int32_t d = -status_offset(g, wheel);
    uint16_t pos = (uint16_t) (0x8000 + d);
    uint32_t dt = now_us - g->speed_us;
    if (!g->speed_valid || dt > 1000000u) {
        g->speed_valid = true;
        g->speed = 0;
        g->speed_us = now_us;
        g->speed_offset = d;
    } else if (dt >= SPEED_STEP_US) {
        int32_t v = (int32_t) ((int64_t) (d - g->speed_offset) * 1000000 / (int32_t) dt);
        g->speed = (g->speed + v) / 2;
        g->speed_us = now_us;
        g->speed_offset = d;
    }
    uint32_t played = (now_us - g->fill_us) / SAMPLE_US;
    g->fill_us += played * SAMPLE_US;
    g->tf_fill = played >= g->tf_fill ? 0 : (uint8_t) (g->tf_fill - played);

    int32_t slow = d * 3 / 8;
    slow = slow > 8000 ? 8000 : slow < -8000 ? -8000 : slow;

    out[4] = cmd;
    out[5] = seq;
    put_u16(&out[6], (uint32_t) (0x5FFD - slow));
    put_u16(&out[9], pos);
    put_u16(&out[11], g->last_pos);
    put_u16(&out[13], now_us);
    put_u16(&out[15], now_us >> 16);
    if (cmd == CMD_STATUS) {
        uint32_t s = 0x80000000u + (uint32_t) g->speed;
        put_u16(&out[17], s);
        put_u16(&out[19], s >> 16);
    } else {
        memcpy(&out[17], f, 4);
    }
    out[21] = g->tf_fill;
    out[23] = 0xC0;
    out[27] = out[31] = 0x6A;
    out[28] = out[32] = 0x98;
    put_checksum(out, 33);
    g->last_pos = pos;
}

bool gpro_next_in(gpro_t* g, uint32_t now_us, uint16_t wheel, uint8_t out[GPRO_REPORT_LEN]) {
    static const uint8_t slots[19] = { 0x06, 0x01, 0x01, 0x01, 0x02, 0x01, 0x01, 0x03, 0x01, 0x01, 0x04, 0x01, 0x01,
        0x05, 0x01, 0x00, 0x06, 0x01, 0x01 };
    if (g->reply_count == 0 && !g->status_on) {
        return false;
    }
    memset(out, 0, GPRO_REPORT_LEN);
    out[0] = 0x01;
    if (g->reply_count == 0) {
        put_status(g, out, CMD_STATUS, g->status_seq, NULL, now_us, wheel);
        return true;
    }
    gpro_reply_t r = g->reply[g->reply_head];
    g->reply_head = (uint8_t) ((g->reply_head + 1) % GPRO_REPLY_QUEUE);
    g->reply_count--;
    switch (r.cmd) {
        case CMD_PARAM:
            out[4] = r.cmd;
            out[5] = r.seq;
            out[6] = r.arg;
            out[7] = 0x09;
            out[8] = r.arg;
            if (param_value(r.arg) != NULL) {
                memcpy(&out[9], param_value(r.arg), 4);
            }
            put_checksum(out, 13);
            break;
        case CMD_QUERY:
            out[4] = r.cmd;
            out[5] = r.seq;
            memcpy(&out[6], slots, sizeof(slots));
            put_checksum(out, 6 + sizeof(slots));
            break;
        default:
            put_status(g, out, r.cmd, r.seq, r.f, now_us, wheel);
            break;
    }
    return true;
}

// ---------------------------------------------------------------- wheelbase side

bool gpro_take_mag(gpro_t* g, uint32_t now_ms, int16_t* mag) {
    if (g->streaming && (uint32_t) (now_ms - g->last_force_ms) > FORCE_TIMEOUT_MS) {
        g->streaming = false;
        g->force = 0;
    }
    if (!g->streaming) {
        g->sample_sum = 0;
        g->sample_count = 0;
        g->sample_hold = 0;
        return false;
    }
    if (g->sample_count > 0) {
        g->sample_hold = g->sample_sum / (int32_t) g->sample_count;
        g->sample_sum = 0;
        g->sample_count = 0;
    } else if ((uint32_t) (now_ms - g->last_sample_ms) > SAMPLE_TIMEOUT_MS) {
        g->sample_hold = 0;
    }
    int32_t limit = 100 * (int32_t) g->tf_limit_percent;
    int32_t vib = g->sample_hold * (int32_t) g->tf_gain_percent / 100 * 10000 / 32768;
    if (vib > limit) vib = limit;
    if (vib < -limit) vib = -limit;
    int32_t m = g->force * 10000 / 32768 + vib;
    if (m > 10000) m = 10000;
    if (m < -10000) m = -10000;
    *mag = (int16_t) (g->invert ? -m : m);
    return true;
}

uint16_t gpro_scale_steer(const gpro_t* g, uint16_t wheel) {
    if (g->range_degrees == 0 || g->base_degrees == 0 || g->range_degrees == g->base_degrees) {
        return wheel;
    }
    int32_t v = 0x8000 + ((int32_t) wheel - 0x8000) * (int32_t) g->base_degrees / (int32_t) g->range_degrees;
    return (uint16_t) (v < 0 ? 0 : v > 0xFFFF ? 0xFFFF : v);
}

void gpro_log_window(gpro_t* g, uint32_t base_packets, uint32_t in_reports, uint16_t max_mag) {
    uint8_t d[8];
    put_u16(&d[0], sat_u16(g->win_force));
    put_u16(&d[2], sat_u16(g->win_tf));
    put_u16(&d[4], g->win_max_force);
    put_u16(&d[6], g->win_max_sample);
    emit(g, GPRO_EV_WINDOW, d);
    put_u16(&d[0], sat_u16(base_packets));
    put_u16(&d[2], sat_u16(in_reports));
    put_u16(&d[4], max_mag);
    put_u16(&d[6], sat_u16(g->win_bad + g->replies_dropped));
    emit(g, GPRO_EV_WINDOW2, d);
    put_u16(&d[0], g->last_pos);
    put_u16(&d[2], g->range_degrees);
    put_u16(&d[4], g->win_max_fill);
    put_u16(&d[6], 0);
    emit(g, GPRO_EV_POSITION, d);
    g->win_max_fill = 0;
    g->win_force = g->win_tf = g->win_bad = 0;
    g->win_max_force = g->win_max_sample = 0;
    g->replies_dropped = 0;
}
