// G PRO trial build: descriptors, GT7's set-up exchange, 16-bit force and TRUEFORCE.
#include "auth.h"
#include "ffb.h"
#include "g29.h"
#include "gpro.h"
#include "hid_desc.h"
#include "test_util.h"

static int ev_range, ev_setup;

static void on_ev(void* ctx, gpro_event_t ev, const uint8_t d[8]) {
    if (ev == GPRO_EV_RANGE) ev_range = d[0] | (d[1] << 8);
    if (ev == GPRO_EV_SETUP) ev_setup++;
}

static void start(gpro_t* g, bool invert) {
    gpro_init(g, invert, 100, 20, 900, on_ev, NULL);
}

static void send(gpro_t* g, const char* hex, uint32_t t) {
    uint8_t b[64];
    uint16_t n = 0;
    unsigned v;
    int used;
    while (sscanf(hex, " %2x%n", &v, &used) == 1) {
        b[n++] = (uint8_t) v;
        hex += used;
    }
    gpro_ffb_out(g, b, n, t);
}

// One stream packet; every new sample has the value s.
static void stream(gpro_t* g, uint16_t force, int n, int s, uint32_t t) {
    uint8_t b[64] = { 1, 0, 0, 0, 1, 0 };
    b[6] = b[8] = (uint8_t) force;
    b[7] = b[9] = (uint8_t) (force >> 8);
    b[10] = (uint8_t) n;
    b[11] = n ? 0x0D : 0;
    for (int i = 0; i < 13; i++) {
        uint16_t v = (uint16_t) (0x8000 + (i >= 13 - n ? s : 12345));  // old samples must be ignored
        b[12 + 4 * i] = b[14 + 4 * i] = (uint8_t) v;
        b[13 + 4 * i] = b[15 + 4 * i] = (uint8_t) (v >> 8);
    }
    gpro_ffb_out(g, b, n ? 64 : 12, t);
}

static void expect(gpro_t* g, const char* hex) {
    uint8_t r[64];
    CHECK(gpro_next_in(g, 0, 0x8000, r));
    unsigned v;
    int used, i = 4;
    CHECK(r[0] == 1 && r[1] == 0 && r[2] == 0 && r[3] == 0);
    while (sscanf(hex, " %2x%n", &v, &used) == 1) {
        CHECK_EQ(r[i], v);
        i++;
        hex += used;
    }
    for (; i < 64; i++) CHECK_EQ(r[i], 0);
}

static void test_descriptors(void) {
#define IF0 gpro_if0_report_desc, GPRO_IF0_DESC_LEN
    CHECK_EQ(hid_desc_report_bits(IF0, HID_RPT_INPUT, 1), 63 * 8);
    CHECK_EQ(hid_desc_report_bits(IF0, HID_RPT_FEATURE, 0x03), 47 * 8);
    CHECK_EQ(hid_desc_report_bits(IF0, HID_RPT_FEATURE, 0x31), (GPRO_FEATURE_31_LEN - 1) * 8);
    CHECK_EQ(hid_desc_report_bits(IF0, HID_RPT_FEATURE, 0xF0), 63 * 8);
    CHECK_EQ(hid_desc_report_bits(IF0, HID_RPT_FEATURE, 0xF1), 63 * 8);
    CHECK_EQ(hid_desc_report_bits(IF0, HID_RPT_FEATURE, 0xF2), 15 * 8);
    CHECK_EQ(hid_desc_report_bits(IF0, HID_RPT_OUTPUT, 0x30), 7 * 8);
    CHECK_EQ(hid_desc_report_bits(gpro_ffb_report_desc, GPRO_FFB_DESC_LEN, HID_RPT_INPUT, 1), 63 * 8);
    CHECK_EQ(hid_desc_report_bits(gpro_ffb_report_desc, GPRO_FFB_DESC_LEN, HID_RPT_OUTPUT, 1), 63 * 8);
    CHECK_EQ(gpro_feature_0x31_head[0], 0x31);
}

// Replies recorded from a real G PRO (rp-wheel-bridge issue 1), checksum included.
static void test_replies_match_capture(void) {
    gpro_t g;
    start(&g, false);
    uint8_t r[64];
    CHECK(!gpro_next_in(&g, 0, 0x8000, r));  // silent until the console talks
    send(&g, "01 00 00 00 05 01", 0);        // cut short, as GT7 sends it
    send(&g, "01 00 00 00 05 02 30", 0);
    send(&g, "01 00 00 00 05 03 01", 0);
    send(&g, "01 00 00 00 05 04 02", 0);
    send(&g, "01 00 00 00 05 05 03", 0);
    send(&g, "01 00 00 00 07 34", 0);
    expect(&g, "05 01 00 09 00 00 00 00 40 b1");
    expect(&g, "05 02 30 09 30 00 00 00 40 50");
    expect(&g, "05 03 01 09 01 00 00 80 3f 2e");
    expect(&g, "05 04 02 09 02 00 00 00 47 a3");
    expect(&g, "05 05 03 09 03 00 ff 7f 47 22");
    send(&g, "01 00 00 00 05 0d 0b", 0);
    send(&g, "01 00 00 00 05 2b 37", 0);
    expect(&g, "07 34 06 01 01 01 02 01 01 03 01 01 04 01 01 05 01 00 06 01 01 9f");
    expect(&g, "05 0d 0b 09 0b ae 47 61 3f 3a");
    expect(&g, "05 2b 37 09 37 00 00 80 bf 1a");
    CHECK(!gpro_next_in(&g, 0, 0x8000, r));
}

static void test_full_setup(void) {
    gpro_t g;
    start(&g, false);
    char line[64];
    uint8_t r[64];
    int answers = 0, seq = 1;
    ev_setup = 0;
    for (int i = 0; i < 48; i++) {
        int idx = i < 0x1E ? i : 0x2B + i - 0x1E;
        snprintf(line, sizeof(line), "01 00 00 00 05 %02x %02x", seq++, idx);
        send(&g, line, 0);
        while (gpro_next_in(&g, 0, 0x8000, r)) {
            CHECK_EQ(r[4], 5);
            CHECK_EQ(r[6], idx);
            answers++;
        }
    }
    CHECK_EQ(answers, 48);
    static const char* const rest[] = { "0e 32 00 00 87 44", "07 34", "06 36 01 01", "06 38 01 02", "06 3a 01 03",
        "09 3c 02 02 00 00 80 3f 00 00 af 43", "06 3e 01 04 01", "06 40 01 05", "06 42 01 06 01", "0e 44 00 00 87 44",
        "04 46", "03 48", "0c 4a 8f c2 75 3d" };
    for (unsigned i = 0; i < sizeof(rest) / sizeof(rest[0]); i++) {  // all at once: nothing lost
        snprintf(line, sizeof(line), "01 00 00 00 %s", rest[i]);
        send(&g, line, 0);
    }
    CHECK_EQ(g.replies_dropped, 0);
    CHECK_EQ(ev_setup, 48 + 13);
    CHECK_EQ(ev_range, 1080);
    static const uint8_t want[] = { 0x14, 0x07, 0x10, 0x10, 0x11, 0x13, 0x14, 0x02, 0x02 };
    for (unsigned i = 0; i < sizeof(want); i++) {
        CHECK(gpro_next_in(&g, 1000 * i, 0x9000, r));
        CHECK_EQ(r[4], want[i]);
        uint8_t sum = 0;
        for (int k = 4; k < 64; k++) sum = (uint8_t) (sum + r[k]);
        CHECK_EQ(sum, 0);
    }
    CHECK_EQ(r[5], 0x4A);  // status reports carry the last sequence number
    CHECK_EQ(r[9] | (r[10] << 8), 0x8000 - 0x1000 * 2 * 900 / 1080);
    int16_t m;
    CHECK(!gpro_take_mag(&g, 0, &m));  // set-up alone never moves the wheel
    gpro_reset(&g);
    CHECK(!gpro_next_in(&g, 0, 0x8000, r));
}

static uint16_t pos(const uint8_t* r) {
    return (uint16_t) (r[9] | (r[10] << 8));
}

// Every byte of the set-up's status reports, wheel at rest (capture, 9.247 s to 9.307 s).
static void test_status_matches_capture(void) {
    static const struct { const char* out; uint32_t us; const char* in[2]; } x[] = {
        { "01 00 00 00 01 31 00 80 00 80 00 00", 0x0953BA45,
            { "10 31 fd 5f 00 00 80 00 80 45 ba 53 09 ff ff ff ff 00 00 c0 00 00 00 6a 98 00 00 6a 98 48",
              "11 31 fd 5f 00 00 80 00 80 38 bc 53 09 00 00 f0 41 00 00 c0 00 00 00 6a 98 00 00 6a 98 1d" } },
        { "01 00 00 00 0e 32 00 00 87 44", 0x0953C5FD,
            { "14 32 fd 5f 00 00 80 00 80 fd c5 53 09 00 00 87 44 00 00 c0 00 00 00 6a 98 00 00 6a 98 b1",
              "02 32 fd 5f 00 00 80 00 80 f1 c7 53 09 00 00 00 80 00 00 c0 00 00 00 6a 98 00 00 6a 98 18" } },
        { "01 00 00 00 06 36 01 01 00", 0x0953F4DD,
            { "10 36 fd 5f 00 00 80 00 80 dd f4 53 09 ff ff ff ff 00 00 c0 00 00 00 6a 98 00 00 6a 98 71",
              "02 36 fd 5f 00 00 80 00 80 ea f6 53 09 00 00 00 80 00 00 c0 00 00 00 6a 98 00 00 6a 98 ec" } },
        { "01 00 00 00 06 3a 01 03 00", 0x09542B8D,
            { "11 3a fd 5f 00 00 80 00 80 8d 2b 54 09 00 00 f0 41 00 00 c0 00 00 00 6a 98 00 00 6a 98 4f",
              "02 3a fd 5f 00 00 80 00 80 9a 2d 54 09 00 00 00 80 00 00 c0 00 00 00 6a 98 00 00 6a 98 00" } },
        { "01 00 00 00 06 42 01 06 01", 0x0954A1B6,
            { "13 42 fd 5f 00 00 80 00 80 b6 a1 54 09 00 00 00 00 00 00 c0 00 00 00 6a 98 00 00 6a 98 d7",
              "02 42 fd 5f 00 00 80 00 80 98 a6 54 09 00 00 00 80 00 00 c0 00 00 00 6a 98 00 00 6a 98 81" } },
    };
    gpro_t g;
    start(&g, false);
    for (unsigned i = 0; i < sizeof(x) / sizeof(x[0]); i++) {
        send(&g, x[i].out, 0);
        for (int k = 0; k < 2; k++) {
            uint8_t r[64], want[64] = { 1 };
            unsigned v;
            int used, n = 4;
            for (const char* h = x[i].in[k]; sscanf(h, " %2x%n", &v, &used) == 1; h += used) want[n++] = (uint8_t) v;
            uint32_t us = want[13] | (want[14] << 8) | (want[15] << 16) | ((uint32_t) want[16] << 24);
            CHECK(gpro_next_in(&g, us, 0x8000, r));
            for (int b = 0; b < 64; b++) CHECK_EQ(r[b], want[b]);
        }
    }
}

// GT7 reads the steering in the status reports.
static void test_status_steering(void) {
    gpro_t g;
    uint8_t r[64];
    start(&g, false);
    send(&g, "01 00 00 00 0e 01 00 00 61 44", 0);  // 900 degrees
    send(&g, "01 00 00 00 01 02 00 80 00 80", 0);
    for (int i = 0; i < 4; i++) CHECK(gpro_next_in(&g, 0, 0x8000, r));
    CHECK_EQ(r[4], 2);
    // 45 degrees to the right (base at 900): a fifth of a quarter of the range, downwards
    uint16_t right = 0x8000 + 3277;
    CHECK(gpro_next_in(&g, 1000, right, r));
    CHECK_EQ(pos(r), 0x8000 - 6554);
    CHECK_EQ(r[11] | (r[12] << 8), 0x8000);  // previous position
    CHECK(gpro_next_in(&g, 2000, right, r));
    CHECK_EQ(r[11] | (r[12] << 8), 0x8000 - 6554);
    // wraps beyond a quarter of the range, without a jump
    uint16_t last = 0x8000;
    for (int w = 0x8000, us = 3000; w > 0; w -= 64, us += 1000) {
        CHECK(gpro_next_in(&g, us, (uint16_t) w, r));
        CHECK(w == 0x8000 || (uint16_t) (pos(r) - last) == 128);
        last = pos(r);
        if (w == 0x4000) CHECK_EQ(r[20], 0x80);  // speed: upwards
        if (w == 0x4000) CHECK((r[17] | (r[18] << 8) | (r[19] << 16)) > 100000);
    }
    // game range smaller than the base's: stops at its end
    send(&g, "01 00 00 00 0e 03 00 00 e1 43", 0);  // 450
    CHECK(gpro_next_in(&g, 900000, 0xB000, r));
    CHECK_EQ(r[4], 0x14);
    CHECK_EQ(pos(r), (uint16_t) (0x8000 - 0x3000 * 4));
    CHECK(gpro_next_in(&g, 900000, 0xD000, r));
    CHECK_EQ(pos(r), 0x8001);
    CHECK(gpro_next_in(&g, 901000, 0xFFFF, r));
    CHECK_EQ(pos(r), 0x8001);
    // still again
    for (int us = 902000; us < 1400000; us += 1000) CHECK(gpro_next_in(&g, us, 0xFFFF, r));
    CHECK_EQ(r[17] | (r[18] << 8) | (r[19] << 16), 0);
    CHECK_EQ(r[20], 0x80);
}

static void test_buffer_fill(void) {
    gpro_t g;
    uint8_t r[64];
    start(&g, false);
    stream(&g, 0x8000, 0, 0, 0);
    for (int i = 0; i < 3; i++) CHECK(gpro_next_in(&g, 1000, 0x8000, r));
    CHECK_EQ(r[21], 0);
    stream(&g, 0x8000, 29, 0, 1);
    CHECK(gpro_next_in(&g, 1000, 0x8000, r));
    CHECK_EQ(r[21], 29);
    CHECK(gpro_next_in(&g, 3000, 0x8000, r));
    CHECK_EQ(r[21], 21);
    CHECK(gpro_next_in(&g, 60000, 0x8000, r));
    CHECK_EQ(r[21], 0);
    for (int i = 0; i < 100; i++) stream(&g, 0x8000, 13, 0, 60);
    CHECK(gpro_next_in(&g, 60000, 0x8000, r));
    CHECK_EQ(r[21], 255);
}

static void test_force(void) {
    gpro_t g;
    int16_t m;
    start(&g, false);
    stream(&g, 0x8000, 0, 0, 0);
    CHECK(gpro_take_mag(&g, 0, &m));
    CHECK_EQ(m, 0);
    stream(&g, 0xC000, 0, 0, 1);
    CHECK(gpro_take_mag(&g, 1, &m));
    CHECK_EQ(m, 5000);
    stream(&g, 0x0000, 0, 0, 2);
    CHECK(gpro_take_mag(&g, 2, &m));
    CHECK_EQ(m, -10000);
    stream(&g, 0x8000 + 40, 0, 0, 3);  // far below one 8-bit step of the G29 (258)
    CHECK(gpro_take_mag(&g, 3, &m));
    CHECK_EQ(m, 12);
    CHECK(gpro_take_mag(&g, 200, &m));   // held between packets
    CHECK(!gpro_take_mag(&g, 300, &m));  // console silent: no force
    stream(&g, 0xC000, 0, 0, 301);
    send(&g, "01 00 00 00 04 09", 302);
    CHECK(!gpro_take_mag(&g, 302, &m));
    g.invert = true;
    stream(&g, 0xC000, 0, 0, 303);
    CHECK(gpro_take_mag(&g, 303, &m));
    CHECK_EQ(m, -5000);
    // bad packets change nothing
    gpro_ffb_out(&g, (const uint8_t[3]) { 1, 0, 0 }, 3, 303);
    send(&g, "01 00 00 00 01 00 ff", 303);
    CHECK(gpro_take_mag(&g, 303, &m));
    CHECK_EQ(m, -5000);
    CHECK_EQ(g.win_bad, 2);
}

// The invert setting means the same in both paths (the consoles' signs differ: see
// CFG_GPRO_FFB_INVERT).
static void test_direction_equals_g29(void) {
    for (int inv = 0; inv < 2; inv++) {
        ffb_t f;
        ffb_init(&f, 100, inv, NULL, NULL);
        const uint8_t cmd[8] = { 0x30, 0x11, 0x08, 0xC0, 0x80, 0, 0, 0 };  // level above centre
        ffb_console_output(&f, 0, cmd, 8, 0);
        gpro_t g;
        int16_t m;
        start(&g, inv);
        stream(&g, 0xC000, 0, 0, 0);  // force above centre
        CHECK(gpro_take_mag(&g, 0, &m));
        CHECK((m > 0) == (ffb_target_mag(&f, 0) > 0));
    }
}

static void test_trueforce(void) {
    gpro_t g;
    int16_t m;
    start(&g, false);
    stream(&g, 0x8000, 4, 3277, 0);  // 10 %
    CHECK(gpro_take_mag(&g, 0, &m));
    CHECK_EQ(m, 1000);
    CHECK(gpro_take_mag(&g, 1, &m));  // held until the next packet
    CHECK_EQ(m, 1000);
    stream(&g, 0x8000, 4, 3277, 2);  // two packets between two base packets: averaged
    stream(&g, 0x8000, 4, -3277, 2);
    CHECK(gpro_take_mag(&g, 2, &m));
    CHECK_EQ(m, 0);
    stream(&g, 0xC000, 5, 30000, 3);  // limited to 20 %, added to the force
    CHECK(gpro_take_mag(&g, 3, &m));
    CHECK_EQ(m, 7000);
    stream(&g, 0xFFFF, 13, 30000, 4);  // total never beyond full scale
    CHECK(gpro_take_mag(&g, 4, &m));
    CHECK_EQ(m, 10000);
    stream(&g, 0xC000, 0, 0, 30);  // samples stopped (vibration off in GT7)
    CHECK(gpro_take_mag(&g, 30, &m));
    CHECK_EQ(m, 5000);
}

// Through ffb.c, as main.c does: nothing sent to the base exceeds the cap.
static void test_cap(void) {
    ffb_t f;
    gpro_t g;
    ffb_init(&f, 30, false, NULL, NULL);
    f.out_ok = true;
    f.out_len = 20;
    ffb_reset(&f, FFB_RESET_BOOT);
    start(&g, true);
    int max = 0, consts = 0;
    srand(1);
    for (uint32_t t = 0; t < 5000; t++) {
        if (t < 4000) stream(&g, (uint16_t) rand(), rand() % 14, rand() % 65536 - 32768, t);
        int16_t m;
        if (gpro_take_mag(&g, t, &m)) ffb_test(&f, m, 100, t);
        uint8_t out[64];
        if (ffb_next_packet(&f, t, out)) {
            if (out[0] == SM_SET_CONSTANT) {
                int v = (int16_t) (out[2] | (out[3] << 8));
                if (abs(v) > max) max = abs(v);
                consts++;
            }
            ffb_packet_done(&f, true);
        }
    }
    CHECK(max <= 3000);
    CHECK(max > 2500);
    CHECK(consts > 3900);
    CHECK_EQ(f.sent_mag, 0);  // stream stopped: back to zero
}

static void test_steering_range(void) {
    gpro_t g;
    start(&g, false);
    CHECK_EQ(gpro_scale_steer(&g, 0x1234), 0x1234);  // no range yet
    send(&g, "01 00 00 00 0e 01 00 00 61 44", 0);    // 900
    CHECK_EQ(g.range_degrees, 900);
    CHECK_EQ(gpro_scale_steer(&g, 0x1234), 0x1234);
    send(&g, "01 00 00 00 0e 02 00 00 e1 43", 0);  // 450: twice as direct
    CHECK_EQ(gpro_scale_steer(&g, 0x8000), 0x8000);
    CHECK_EQ(gpro_scale_steer(&g, 0x9000), 0xA000);
    CHECK_EQ(gpro_scale_steer(&g, 0xFFFF), 0xFFFF);
    CHECK_EQ(gpro_scale_steer(&g, 0), 0);
    send(&g, "01 00 00 00 0e 03 00 00 c0 7f", 0);  // NaN: ignored
    CHECK_EQ(g.range_degrees, 450);
}

// The OCTA answers with its own counter; the console must read back its own number.
static void test_auth_nonce_id(void) {
    auth_t a;
    auth_init(&a, NULL, NULL);
    auth_set_device_present(&a, true, 0);
    uint8_t page[63] = { 0x21 };
    for (uint8_t p = 0; p < 5; p++) {
        page[1] = p;
        CHECK(auth_console_set_report(&a, 0xF0, page, 63, 0));
    }
    auth_request_t q;
    uint8_t sig = 0;
    for (uint32_t t = 1; t < 200 && !a.sig_ready; t++) {
        if (!auth_poll(&a, t, &q)) continue;
        auth_submitted(&a, true, t);
        if (q.get) {
            memset(q.buf, 0x5A, q.len);
            q.buf[0] = q.report_id;
            q.buf[1] = 0x08;  // its own counter
            q.buf[2] = q.report_id == 0xF1 ? sig++ : 0;
        }
        auth_complete(&a, q.report_id, q.len, t);
    }
    CHECK(a.sig_ready);
    for (uint8_t p = 0; p < 19; p++) {
        uint8_t b[63];
        CHECK_EQ(auth_console_get_report(&a, 0xF1, b, 63, 0), 63);
        CHECK_EQ(b[0], 0x21);
        CHECK_EQ(b[1], p);
        CHECK_EQ(b[10], 0x5A);
    }
}

static void test_rev_lights(void) {
    gpro_t g;
    uint8_t r[GPRO_REV_REPORT_LEN];
    gpro_init(&g, false, 100, 20, 900, NULL, NULL);
    const uint8_t masks[6] = { 0x00, 0x01, 0x03, 0x07, 0x0F, 0x1F };
    for (uint8_t i = 0; i < 6; i++) {
        const uint8_t cmd[7] = { 0xF8, 0x12, masks[i] };
        gpro_if0_out(&g, cmd, 7);
        g.streaming = true;
        g.last_force_ms = 5000;
        CHECK_EQ(gpro_rev_report(&g, 5010, r), i);
        CHECK_EQ(r[0], 0x91);
        CHECK_EQ(r[1], 0x04);  // never 0-3: those overwrite the rim's configuration
        CHECK_EQ(r[5], (10 - 2 * i) << 4);
        CHECK_EQ(r[14], i ? 80 + 4 * i : 0);
        CHECK_EQ((r[3] << 8) | r[4], r[14] * 100);
    }
    CHECK_EQ(gpro_rev_report(&g, 6001, r), 0);  // force stopped: dark
    CHECK_EQ(r[5], 0xA0);
    CHECK_EQ(g.rev_cmds, 6);
    gpro_reset(&g);
    CHECK_EQ(g.rev_mask, 0);
}

int main(void) {
    RUN(test_rev_lights);
    RUN(test_descriptors);
    RUN(test_replies_match_capture);
    RUN(test_full_setup);
    RUN(test_status_matches_capture);
    RUN(test_status_steering);
    RUN(test_buffer_fill);
    RUN(test_force);
    RUN(test_direction_equals_g29);
    RUN(test_trueforce);
    RUN(test_cap);
    RUN(test_steering_range);
    RUN(test_auth_nonce_id);
    TEST_MAIN_END();
}
