// Input mapping (Simagic/VRS -> console report) and downstream device routing decisions.
#include "devices.h"
#include "adapter_config.h"
#include "captured_descriptors.h"
#include "ffb.h"
#include "fixtures.h"
#include "input_map.h"
#include "test_util.h"

static const button_map_entry_t MAP[] = {
    { 6, WHEEL_BTN_PS, 0 },
    { 13, WHEEL_BTN_R1, 0 },
    { 1, WHEEL_BTN_CROSS, 0 },
    { 20, WHEEL_BTN_DPAD_UP, 0 },
    { 21, WHEEL_BTN_DPAD_RIGHT, 0 },
};
static const input_config_t CFG = { MAP, sizeof(MAP) / sizeof(MAP[0]), false, true,
    WHEEL_AXIS_NONE, WHEEL_AXIS_NONE, WHEEL_AXIS_NONE, true };

static void setup(input_state_t* s) {
    memset(s, 0, sizeof(*s));
    uint8_t mm;
    CHECK_EQ(wheel_layout_from_desc(SIMAGIC_DOC_DESC, sizeof(SIMAGIC_DOC_DESC), &s->wheel_layout, &mm), LAYOUT_MATCHES_DOC);
    CHECK_EQ(mm, 0);
    s->wheel_layout_ok = true;
    CHECK_EQ(pedal_layout_from_desc(VRS_DOC_DESC, sizeof(VRS_DOC_DESC), &s->pedal_layout, &mm), LAYOUT_MATCHES_DOC);
    CHECK_EQ(mm, 0);
    s->pedal_layout_ok = true;
}

// 39-byte Simagic packet: report ID 1, steering at bytes 1-2, hat low nibble of byte 12,
// button n at packet bit 100 + n - 1.
static void simagic_packet(uint8_t* p, uint16_t steer, uint8_t hat, const int* buttons, int nb) {
    memset(p, 0, 39);
    p[0] = 1;
    p[1] = (uint8_t) steer;
    p[2] = (uint8_t) (steer >> 8);
    p[12] = (uint8_t) (hat & 0x0F);
    for (int i = 0; i < nb; i++) {
        int bit = 100 + buttons[i] - 1;
        p[bit / 8] |= (uint8_t) (1u << (bit % 8));
    }
}

static void vrs_packet(uint8_t* p, uint16_t x, uint16_t y, uint16_t z) {
    memset(p, 0, 64);
    p[0] = 1;
    p[1] = (uint8_t) x; p[2] = (uint8_t) (x >> 8);
    p[3] = (uint8_t) y; p[4] = (uint8_t) (y >> 8);
    p[5] = (uint8_t) z; p[6] = (uint8_t) (z >> 8);
}

static void test_scale(void) {
    for (int32_t v = 0; v <= 65535; v += 4369) {
        CHECK_EQ(input_scale_u16(v, 0, 65535), v);  // 16-bit sources keep every value
    }
    CHECK_EQ(input_scale_u16(0, 0, 4095), 0);
    CHECK_EQ(input_scale_u16(4095, 0, 4095), 65535);
    CHECK_EQ(input_scale_u16(-5, 0, 4095), 0);       // clamped
    CHECK_EQ(input_scale_u16(5000, 0, 4095), 65535);
    CHECK_EQ(input_scale_u16(-32768, -32768, 32767), 0);
    CHECK_EQ(input_scale_u16(32767, -32768, 32767), 65535);
    CHECK_EQ(input_scale_u16(0, -32768, 32767), 32768);
    // strictly monotonic for a 12-bit source: no two inputs collapse
    uint16_t prev = 0;
    for (int32_t v = 1; v <= 4095; v++) {
        uint16_t o = input_scale_u16(v, 0, 4095);
        CHECK(o > prev);
        prev = o;
    }
}

static void test_neutral_without_sources(void) {
    input_state_t s;
    setup(&s);
    wheel_report_t r;
    input_build_report(&s, &CFG, &r);
    CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_WHEEL), 0x8000);
    CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_THROTTLE), 0xFFFF);
    CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_BRAKE), 0xFFFF);
    CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_CLUTCH), 0xFFFF);
    CHECK_EQ(wheel_get_dpad(&r), WHEEL_DPAD_NEUTRAL);
    CHECK(!wheel_get_button(&r, WHEEL_BTN_PS));
}

static void test_steering_full_resolution(void) {
    input_state_t s;
    setup(&s);
    uint8_t p[39];
    wheel_report_t r;
    const uint16_t vals[] = { 0, 1, 32767, 32768, 40000, 65534, 65535 };
    for (unsigned i = 0; i < sizeof(vals) / sizeof(vals[0]); i++) {
        simagic_packet(p, vals[i], 8, NULL, 0);
        CHECK(input_wheel_report(&s, p, 39));
        input_build_report(&s, &CFG, &r);
        CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_WHEEL), vals[i]);
    }
    input_config_t inv = CFG;
    inv.steer_invert = true;
    simagic_packet(p, 1000, 8, NULL, 0);
    CHECK(input_wheel_report(&s, p, 39));
    input_build_report(&s, &inv, &r);
    CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_WHEEL), 65535 - 1000);
}

static void test_hat_and_dpad_buttons(void) {
    input_state_t s;
    setup(&s);
    uint8_t p[39];
    wheel_report_t r;
    for (uint8_t h = 0; h < 8; h++) {
        simagic_packet(p, 32768, h, NULL, 0);
        input_wheel_report(&s, p, 39);
        input_build_report(&s, &CFG, &r);
        CHECK_EQ(wheel_get_dpad(&r), h);
    }
    simagic_packet(p, 32768, 8, NULL, 0);  // null state
    input_wheel_report(&s, p, 39);
    input_build_report(&s, &CFG, &r);
    CHECK_EQ(wheel_get_dpad(&r), WHEEL_DPAD_NEUTRAL);
    simagic_packet(p, 32768, 15, NULL, 0);
    input_wheel_report(&s, p, 39);
    input_build_report(&s, &CFG, &r);
    CHECK_EQ(wheel_get_dpad(&r), WHEEL_DPAD_NEUTRAL);
    const int up_right[] = { 20, 21 };
    simagic_packet(p, 32768, 8, up_right, 2);
    input_wheel_report(&s, p, 39);
    input_build_report(&s, &CFG, &r);
    CHECK_EQ(wheel_get_dpad(&r), 1);  // north-east from mapped buttons
}

static void test_ps_button_independent(void) {
    input_state_t s;
    setup(&s);
    uint8_t p[39], v[64];
    wheel_report_t r;
    vrs_packet(v, 0, 30000, 50000);
    CHECK(input_pedal_report(&s, v, 64));
    const int b6[] = { 6 };
    simagic_packet(p, 12345, 2, b6, 1);
    CHECK(input_wheel_report(&s, p, 39));
    input_build_report(&s, &CFG, &r);
    CHECK(wheel_get_button(&r, WHEEL_BTN_PS));
    CHECK(!wheel_get_button(&r, WHEEL_BTN_R1));
    CHECK(!wheel_get_button(&r, WHEEL_BTN_CROSS));
    CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_WHEEL), 12345);  // driving values untouched by PS
    CHECK_EQ(wheel_get_dpad(&r), 2);
    CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_THROTTLE), 65535 - 50000);
    CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_BRAKE), 65535 - 30000);
    const int b13[] = { 13 };
    simagic_packet(p, 12345, 2, b13, 1);
    input_wheel_report(&s, p, 39);
    input_build_report(&s, &CFG, &r);
    CHECK(!wheel_get_button(&r, WHEEL_BTN_PS));
    CHECK(wheel_get_button(&r, WHEEL_BTN_R1));
    CHECK(input_wheel_button(&s, 13));
    CHECK(!input_wheel_button(&s, 6));
    // An unmapped source button changes nothing in the report.
    const int b50[] = { 50 };
    wheel_report_t r0;
    simagic_packet(p, 12345, 2, NULL, 0);
    input_wheel_report(&s, p, 39);
    input_build_report(&s, &CFG, &r0);
    simagic_packet(p, 12345, 2, b50, 1);
    input_wheel_report(&s, p, 39);
    input_build_report(&s, &CFG, &r);
    CHECK(memcmp(&r0, &r, sizeof(r)) == 0);
}

static void test_pedals(void) {
    input_state_t s;
    setup(&s);
    uint8_t v[64];
    wheel_report_t r;
    vrs_packet(v, 40000, 0, 0);  // released; X (clutch source) ignored
    CHECK(input_pedal_report(&s, v, 64));
    input_build_report(&s, &CFG, &r);
    CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_THROTTLE), 0xFFFF);
    CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_BRAKE), 0xFFFF);
    CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_CLUTCH), 0xFFFF);
    vrs_packet(v, 0, 65535, 0);  // full brake only (Y)
    input_pedal_report(&s, v, 64);
    input_build_report(&s, &CFG, &r);
    CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_BRAKE), 0);
    CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_THROTTLE), 0xFFFF);
    vrs_packet(v, 0, 0, 65535);  // full throttle only (Z)
    input_pedal_report(&s, v, 64);
    input_build_report(&s, &CFG, &r);
    CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_THROTTLE), 0);
    CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_BRAKE), 0xFFFF);
    input_config_t falling = CFG;
    falling.pedals_rise_when_pressed = false;
    input_build_report(&s, &falling, &r);
    CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_THROTTLE), 0xFFFF);
}

// Pedals plugged into the wheelbase (P1000 on an Alpha EVO): 12-bit axes of the wheel report.
static void test_base_pedals(void) {
    input_state_t s;
    memset(&s, 0, sizeof(s));
    uint8_t mm;
    CHECK(wheel_layout_from_desc(CAPTURED_SIMAGIC_EVO_0501, sizeof(CAPTURED_SIMAGIC_EVO_0501), &s.wheel_layout, &mm)
          != LAYOUT_UNUSABLE);
    CHECK_EQ(s.wheel_layout.axis_count, 6);
    s.wheel_layout_ok = true;
    wheel_report_t r;
    for (uint8_t ax = 0; ax < WHEEL_AXIS_COUNT; ax++) {
        input_config_t cfg = CFG;
        cfg.base_throttle_axis = ax;
        cfg.base_brake_axis = (uint8_t) ((ax + 1) % WHEEL_AXIS_COUNT);
        cfg.base_clutch_axis = (uint8_t) ((ax + 2) % WHEEL_AXIS_COUNT);
        uint8_t p[64] = { 1, 0x00, 0x80 };
        p[12] = 0x0F;  // hat at rest
        CHECK(input_wheel_report(&s, p, 64));
        input_build_report(&s, &cfg, &r);
        CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_THROTTLE), 0xFFFF);
        CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_BRAKE), 0xFFFF);
        CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_CLUTCH), 0xFFFF);
        uint16_t ofs = s.wheel_layout.axes[ax].bit_offset;
        CHECK_EQ(s.wheel_layout.axes[ax].bit_size, 12);
        for (uint16_t b = ofs; b < ofs + 12; b++) {
            p[1 + b / 8] |= (uint8_t) (1u << (b % 8));
        }
        CHECK(input_wheel_report(&s, p, 64));
        input_build_report(&s, &cfg, &r);
        CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_THROTTLE), 0);  // only this pedal moves
        CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_BRAKE), 0xFFFF);
        CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_CLUTCH), 0xFFFF);
        CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_WHEEL), 0x8000);
        CHECK_EQ(wheel_get_dpad(&r), WHEEL_DPAD_NEUTRAL);
        cfg.base_throttle_axis = WHEEL_AXIS_NONE;
        input_build_report(&s, &cfg, &r);
        CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_THROTTLE), 0xFFFF);
        input_config_t falling = cfg;
        falling.base_clutch_axis = ax;
        falling.base_pedals_rise_when_pressed = false;
        input_build_report(&s, &falling, &r);
        CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_CLUTCH), 0xFFFF);
    }
    // Losing the base releases every pedal.
    input_config_t cfg = CFG;
    cfg.base_throttle_axis = WHEEL_AXIS_SLIDER;
    input_wheel_lost(&s);
    input_build_report(&s, &cfg, &r);
    CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_THROTTLE), 0xFFFF);
}

static void test_four_way_hat_of_real_wheel(void) {
    // Hat as captured from the Simagic 0483:0522 descriptor: 4 bits, logical 0..3,
    // physical 0..270 degrees; 4 is reported at rest.
    static const uint8_t desc[] = {
        0x05, 0x01, 0x09, 0x04, 0xA1, 0x01, 0x85, 0x01,
        0x15, 0x00, 0x27, 0xFF, 0xFF, 0x00, 0x00, 0x75, 0x10, 0x95, 0x01, 0x09, 0x30, 0x81, 0x02,
        0x15, 0x00, 0x25, 0x03, 0x35, 0x00, 0x46, 0x0E, 0x01, 0x65, 0x14, 0x75, 0x04, 0x95, 0x01, 0x09, 0x39,
        0x81, 0x02, 0x75, 0x04, 0x95, 0x01, 0x81, 0x03, 0xC0,
    };
    input_state_t s;
    memset(&s, 0, sizeof(s));
    uint8_t mm;
    CHECK(wheel_layout_from_desc(desc, sizeof(desc), &s.wheel_layout, &mm) != LAYOUT_UNUSABLE);
    s.wheel_layout_ok = true;
    const uint8_t expect[5] = { 0, 2, 4, 6, WHEEL_DPAD_NEUTRAL };
    for (uint8_t v = 0; v <= 4; v++) {
        uint8_t p[4] = { 1, 0x00, 0x80, v };
        CHECK(input_wheel_report(&s, p, 4));
        wheel_report_t r;
        input_build_report(&s, &CFG, &r);
        CHECK_EQ(wheel_get_dpad(&r), expect[v]);
    }
}

static void test_reject_and_loss(void) {
    input_state_t s;
    setup(&s);
    uint8_t p[39];
    wheel_report_t r;
    simagic_packet(p, 1000, 8, NULL, 0);
    CHECK(input_wheel_report(&s, p, 39));
    uint8_t bad[39];
    memcpy(bad, p, 39);
    bad[0] = 2;  // different report ID
    bad[1] = 0xFF;
    CHECK(!input_wheel_report(&s, bad, 39));
    CHECK(!input_wheel_report(&s, p, 20));  // short
    input_build_report(&s, &CFG, &r);
    CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_WHEEL), 1000);  // previous values kept
    input_wheel_lost(&s);
    input_build_report(&s, &CFG, &r);
    CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_WHEEL), 0x8000);  // neutral after removal
    CHECK(!input_wheel_report(&s, p, 39));  // no layout until re-mounted
    uint8_t v[64];
    vrs_packet(v, 0, 65535, 65535);
    CHECK(input_pedal_report(&s, v, 64));
    input_pedal_lost(&s);
    input_build_report(&s, &CFG, &r);
    CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_THROTTLE), 0xFFFF);
    CHECK_EQ(wheel_get_u16(&r, WHEEL_OFS_BRAKE), 0xFFFF);
}

static void test_layout_validation(void) {
    wheel_layout_t wl;
    pedal_layout_t pl;
    uint8_t mm;
    // A wheel descriptor with steering elsewhere: still usable, flagged as differing.
    CHECK_EQ(wheel_layout_from_desc(VRS_DOC_DESC, sizeof(VRS_DOC_DESC), &wl, &mm), LAYOUT_DIFFERS);
    CHECK(mm & LAYOUT_MM_AXIS2);  // no hat
    CHECK(mm & LAYOUT_MM_AXIS3);  // no buttons
    // No X axis at all: unusable.
    CHECK_EQ(wheel_layout_from_desc(PLAIN_VENDOR_DESC, sizeof(PLAIN_VENDOR_DESC), &wl, &mm), LAYOUT_UNUSABLE);
    CHECK_EQ(pedal_layout_from_desc(PLAIN_VENDOR_DESC, sizeof(PLAIN_VENDOR_DESC), &pl, &mm), LAYOUT_UNUSABLE);
    // The Simagic-shaped descriptor has Y and Z too, but X/Y/Z positions differ from VRS.
    CHECK_EQ(pedal_layout_from_desc(SIMAGIC_DOC_DESC, sizeof(SIMAGIC_DOC_DESC), &pl, &mm), LAYOUT_DIFFERS);
    CHECK(mm & LAYOUT_MM_REPORT);
}

static void test_routing_by_vid_pid_and_descriptor(void) {
    wheel_layout_t wl;
    pedal_layout_t pl;
    hid_decision_t d;
    // Hori with auth reports -> auth.
    d = devices_decide_hid(0x0F0D, 0x0087, AUTH_STYLE_DESC, sizeof(AUTH_STYLE_DESC), &wl, &pl);
    CHECK_EQ(d.role, ROLE_AUTH);
    CHECK_EQ(d.auth.bits_f1, 63 * 8);
    // Hori VID/PID without auth reports (wrong mode / other interface) -> never auth.
    d = devices_decide_hid(0x0F0D, 0x0087, PLAIN_VENDOR_DESC, sizeof(PLAIN_VENDOR_DESC), &wl, &pl);
    CHECK_EQ(d.role, ROLE_PASSIVE);
    // Any other device with auth-shaped reports is still not an auth target.
    d = devices_decide_hid(0x0FD9, 0x0063, AUTH_STYLE_DESC, sizeof(AUTH_STYLE_DESC), &wl, &pl);
    CHECK_EQ(d.role, ROLE_PASSIVE);
    d = devices_decide_hid(0x0483, 0x0522, AUTH_STYLE_DESC, sizeof(AUTH_STYLE_DESC), &wl, &pl);
    CHECK(d.role != ROLE_AUTH);
    d = devices_decide_hid(0x1234, 0x5678, AUTH_STYLE_DESC, sizeof(AUTH_STYLE_DESC), &wl, &pl);
    CHECK_EQ(d.role, ROLE_UNKNOWN);
    d = devices_decide_hid(0x8087, 0x1024, AUTH_STYLE_DESC, sizeof(AUTH_STYLE_DESC), &wl, &pl);
    CHECK_EQ(d.role, ROLE_PASSIVE);
    // Wheel / pedals need a usable layout from their own descriptor.
    d = devices_decide_hid(0x0483, 0x0522, SIMAGIC_DOC_DESC, sizeof(SIMAGIC_DOC_DESC), &wl, &pl);
    CHECK_EQ(d.role, ROLE_WHEEL);
    CHECK_EQ(d.layout, LAYOUT_MATCHES_DOC);
    d = devices_decide_hid(0x0483, 0x0522, PLAIN_VENDOR_DESC, sizeof(PLAIN_VENDOR_DESC), &wl, &pl);
    CHECK_EQ(d.role, ROLE_PASSIVE);  // e.g. a vendor interface of the composite wheel
    d = devices_decide_hid(0x0483, 0xA3BE, VRS_DOC_DESC, sizeof(VRS_DOC_DESC), &wl, &pl);
    CHECK_EQ(d.role, ROLE_PEDALS);
    CHECK_EQ(d.layout, LAYOUT_MATCHES_DOC);
    // Same STMicro VID, different PIDs, different roles.
    CHECK_EQ(devices_lookup(0x0483, 0x0522)->role, ROLE_WHEEL);
    CHECK_EQ(devices_lookup(0x0483, 0xA3BE)->role, ROLE_PEDALS);
    CHECK_EQ(devices_lookup(0x05E3, 0x0610)->role, ROLE_HUB);
    CHECK(devices_lookup(0x0483, 0x5740) == NULL);
}

static void test_port_expectations(void) {
    const known_device_t* hori = devices_lookup(0x0F0D, 0x0087);
    const known_device_t* wheel = devices_lookup(0x0483, 0x0522);
    const known_device_t* simagic = devices_lookup(0x3670, 0x0501);
    const known_device_t* hub = devices_lookup(0x05E3, 0x0610);
    // Every registry entry accepts either host port (PORT_ANY): the two PIO-USB
    // ports are identical and cabling is a bench/final-build choice.
    CHECK(devices_port_ok(hori, PORT_A_RHPORT, 0));
    CHECK(devices_port_ok(hori, PORT_B_RHPORT, 0));
    CHECK(devices_port_ok(wheel, PORT_A_RHPORT, 0));
    CHECK(devices_port_ok(wheel, PORT_B_RHPORT, 0));
    CHECK(simagic != NULL);
    CHECK(devices_port_ok(simagic, PORT_B_RHPORT, 0));
    CHECK(devices_port_ok(hub, PORT_A_RHPORT, 0));
    // The behind-hub flag is still enforced.
    CHECK(!devices_port_ok(hori, PORT_A_RHPORT, 3));
    CHECK(!devices_port_ok(wheel, PORT_B_RHPORT, 3));
    CHECK(!devices_port_ok(NULL, PORT_A_RHPORT, 0));
}

static void test_min_hold_for_encoder_pulses(void) {
    static const button_map_entry_t HMAP[] = { { 30, WHEEL_BTN_DIAL_UP, 50 }, { 13, WHEEL_BTN_R1, 0 } };
    const input_config_t cfg = { HMAP, 2, false, true, WHEEL_AXIS_NONE, WHEEL_AXIS_NONE, WHEEL_AXIS_NONE, true };
    input_state_t s;
    setup(&s);
    input_holds_t h;
    memset(&h, 0, sizeof(h));
    uint8_t p[39];
    wheel_report_t r;
    uint32_t next = 0;
    const int enc[] = { 30 };
    simagic_packet(p, 32768, 8, enc, 1);  // 3 ms encoder pulse
    input_wheel_report(&s, p, 39);
    input_build_report(&s, &cfg, &r);
    CHECK(input_apply_holds(&s, &cfg, &h, &r, 1000, &next));
    CHECK(wheel_get_button(&r, WHEEL_BTN_DIAL_UP));
    CHECK_EQ(next, 1050);
    simagic_packet(p, 32768, 8, NULL, 0);  // released after 3 ms
    input_wheel_report(&s, p, 39);
    input_build_report(&s, &cfg, &r);
    CHECK(input_apply_holds(&s, &cfg, &h, &r, 1003, &next));
    CHECK(wheel_get_button(&r, WHEEL_BTN_DIAL_UP));  // still visible to the console
    input_build_report(&s, &cfg, &r);
    CHECK(!input_apply_holds(&s, &cfg, &h, &r, 1050, &next));
    CHECK(!wheel_get_button(&r, WHEEL_BTN_DIAL_UP));  // released after the hold
    // Entries without a hold are untouched (paddle released immediately).
    const int paddle[] = { 13 };
    simagic_packet(p, 32768, 8, paddle, 1);
    input_wheel_report(&s, p, 39);
    input_build_report(&s, &cfg, &r);
    input_apply_holds(&s, &cfg, &h, &r, 2000, &next);
    CHECK(wheel_get_button(&r, WHEEL_BTN_R1));
    simagic_packet(p, 32768, 8, NULL, 0);
    input_wheel_report(&s, p, 39);
    input_build_report(&s, &cfg, &r);
    CHECK(!input_apply_holds(&s, &cfg, &h, &r, 2001, &next));
    CHECK(!wheel_get_button(&r, WHEEL_BTN_R1));
}

static void test_captured_real_descriptors(void) {
    wheel_layout_t wl;
    pedal_layout_t pl;
    uint8_t mm;
    // The brief's Simagic layout is confirmed by the device's own descriptor.
    CHECK_EQ(wheel_layout_from_desc(CAPTURED_SIMAGIC_0522, sizeof(CAPTURED_SIMAGIC_0522), &wl, &mm), LAYOUT_MATCHES_DOC);
    CHECK_EQ(mm, 0);
    CHECK_EQ(wl.steer.logical_max, 65535);
    CHECK_EQ(wl.hat.logical_max, 3);
    CHECK_EQ(wl.button_count, 116);
    CHECK_EQ(pedal_layout_from_desc(CAPTURED_VRS_A3BE, sizeof(CAPTURED_VRS_A3BE), &pl, &mm), LAYOUT_MATCHES_DOC);
    CHECK_EQ(mm, 0);
    hid_decision_t d = devices_decide_hid(0x0483, 0x0522, CAPTURED_SIMAGIC_0522, sizeof(CAPTURED_SIMAGIC_0522), &wl, &pl);
    CHECK_EQ(d.role, ROLE_WHEEL);
    d = devices_decide_hid(0x0483, 0xA3BE, CAPTURED_VRS_A3BE, sizeof(CAPTURED_VRS_A3BE), &wl, &pl);
    CHECK_EQ(d.role, ROLE_PEDALS);
    // FFB uses the first output report, as simagic-ff does: ID 1, 20 bytes.
    ffb_t f;
    ffb_init(&f, 30, false, NULL, NULL);
    CHECK(ffb_set_output_format(&f, CAPTURED_SIMAGIC_0522, sizeof(CAPTURED_SIMAGIC_0522)));
    CHECK_EQ(f.out_report_id, 1);
    CHECK_EQ(f.out_len, 20);
    CHECK(!ffb_set_output_format(&f, CAPTURED_VRS_A3BE, sizeof(CAPTURED_VRS_A3BE)));
}

// The shipped map must be usable on the real wheel: valid source numbers, no source
// driving two console controls, PS on source 6 and a Cross for PS5 user selection.
static void test_shipped_button_map(void) {
    static const button_map_entry_t map[] = { CFG_BUTTON_MAP };
    const unsigned n = sizeof(map) / sizeof(map[0]);
    bool ps6 = false, cross = false;
    for (unsigned i = 0; i < n; i++) {
        CHECK(map[i].source_button >= 1 && map[i].source_button <= 116);
        CHECK(map[i].target > WHEEL_BTN_NONE && map[i].target < WHEEL_BTN_COUNT);
        for (unsigned k = i + 1; k < n; k++) {
            CHECK(map[i].source_button != map[k].source_button);
        }
        ps6 |= map[i].source_button == 6 && map[i].target == WHEEL_BTN_PS;
        cross |= map[i].target == WHEEL_BTN_CROSS;
    }
    CHECK(ps6);
    CHECK(cross);
}

// The 330's map: same rules, with its own PS button.
static void test_shipped_button_map_330(void) {
    static const button_map_entry_t map[] = { CFG_BUTTON_MAP_330 };
    const unsigned n = sizeof(map) / sizeof(map[0]);
    bool ps1 = false, seen[WHEEL_BTN_COUNT] = { false };
    CHECK_EQ(n, 21);
    for (unsigned i = 0; i < n; i++) {
        CHECK(map[i].source_button >= 1 && map[i].source_button <= 116);
        CHECK(map[i].target > WHEEL_BTN_NONE && map[i].target < WHEEL_BTN_COUNT);
        CHECK(!seen[map[i].target]);
        seen[map[i].target] = true;
        for (unsigned k = i + 1; k < n; k++) {
            CHECK(map[i].source_button != map[k].source_button);
        }
        ps1 |= map[i].source_button == 1 && map[i].target == WHEEL_BTN_PS;
    }
    CHECK(ps1);
}

// First reports of the owner's base with each wheel (logs/rims-20270101-105359.json).
static bool feed_rim(input_rim_t* rim, input_state_t* s, uint8_t id, int reports) {
    uint8_t p[64] = { 0x01, 0xD2, 0x81 };
    p[28] = id;
    p[30] = 0x80;
    bool changed = false;
    for (int i = 0; i < reports; i++) {
        CHECK(input_wheel_report(s, p, sizeof(p)));
        changed |= input_rim_update(rim, s);
    }
    return changed;
}

static void test_rim_detection(void) {
    input_state_t s;
    input_rim_t rim = { 0 };
    memset(&s, 0, sizeof(s));
    CHECK(!input_rim_update(&rim, &s));  // no report yet
    s.wheel_layout_ok = true;
    s.wheel_layout.report_id = 1;
    s.wheel_layout.payload_bits = 504;
    CHECK(!feed_rim(&rim, &s, 0x00, 1000));  // no wheel yet
    CHECK(!feed_rim(&rim, &s, CFG_RIM_ID_GT_NEO, INPUT_RIM_STABLE - 1));
    CHECK(feed_rim(&rim, &s, CFG_RIM_ID_GT_NEO, 1));
    CHECK_EQ(rim.current, CFG_RIM_ID_GT_NEO);
    CHECK(!feed_rim(&rim, &s, CFG_RIM_ID_GT_NEO, 1000));  // reported once
    // A short glitch is ignored, and does not add up over time.
    for (int i = 0; i < 10; i++) {
        CHECK(!feed_rim(&rim, &s, CFG_RIM_ID_330, INPUT_RIM_STABLE / 2));
        CHECK(!feed_rim(&rim, &s, CFG_RIM_ID_GT_NEO, 1));
    }
    // Swap while running: removed, then the other wheel.
    CHECK(!feed_rim(&rim, &s, 0x00, 1000));
    CHECK_EQ(rim.current, CFG_RIM_ID_GT_NEO);
    CHECK(feed_rim(&rim, &s, CFG_RIM_ID_330, INPUT_RIM_STABLE));
    CHECK_EQ(rim.current, CFG_RIM_ID_330);
    // The same wheel put back is not a change.
    CHECK(!feed_rim(&rim, &s, 0x00, 1000));
    CHECK(!feed_rim(&rim, &s, CFG_RIM_ID_330, 1000));
    // A base with shorter reports never reaches the byte.
    s.wheel_len = INPUT_RIM_PAYLOAD_OFS;
    CHECK(!input_rim_update(&rim, &s));
}

int main(void) {
    RUN(test_scale);
    RUN(test_shipped_button_map);
    RUN(test_shipped_button_map_330);
    RUN(test_rim_detection);
    RUN(test_captured_real_descriptors);
    RUN(test_min_hold_for_encoder_pulses);
    RUN(test_neutral_without_sources);
    RUN(test_steering_full_resolution);
    RUN(test_hat_and_dpad_buttons);
    RUN(test_ps_button_independent);
    RUN(test_pedals);
    RUN(test_base_pedals);
    RUN(test_four_way_hat_of_real_wheel);
    RUN(test_reject_and_loss);
    RUN(test_layout_validation);
    RUN(test_routing_by_vid_pid_and_descriptor);
    RUN(test_port_expectations);
    TEST_MAIN_END();
}
