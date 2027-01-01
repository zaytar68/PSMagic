// Input report sent to the console. See wheel_report.h.
//
// wheel_feature_0xf3 is copied byte for byte from jfedor2/wheel-adapter r2026-11-07
// src/adapter.c:
//   Copyright (c) 2026 Jacek Fedorynski
//   SPDX-License-Identifier: MIT
#include "wheel_report.h"

#include <string.h>

void wheel_report_neutral(wheel_report_t* r) {
    memset(r->b, 0, sizeof(r->b));
    r->b[WHEEL_OFS_LX] = 0x80;
    r->b[WHEEL_OFS_LY] = 0x80;
    r->b[WHEEL_OFS_RX] = 0x80;
    r->b[WHEEL_OFS_RY] = 0x80;
    wheel_set_dpad(r, WHEEL_DPAD_NEUTRAL);
    wheel_set_u16(r, WHEEL_OFS_WHEEL, 0x8000);
    wheel_set_u16(r, WHEEL_OFS_THROTTLE, 0xFFFF);
    wheel_set_u16(r, WHEEL_OFS_BRAKE, 0xFFFF);
    wheel_set_u16(r, WHEEL_OFS_CLUTCH, 0xFFFF);
}

void wheel_set_u16(wheel_report_t* r, uint8_t ofs, uint16_t v) {
    r->b[ofs] = (uint8_t) (v & 0xFF);
    r->b[ofs + 1] = (uint8_t) (v >> 8);
}

uint16_t wheel_get_u16(const wheel_report_t* r, uint8_t ofs) {
    return (uint16_t) (r->b[ofs] | (r->b[ofs + 1] << 8));
}

void wheel_set_dpad(wheel_report_t* r, uint8_t dir) {
    if (dir > 8) {
        dir = 8;
    }
    r->b[WHEEL_OFS_BTN0] = (uint8_t) ((r->b[WHEEL_OFS_BTN0] & 0xF0) | dir);
}

uint8_t wheel_get_dpad(const wheel_report_t* r) {
    return r->b[WHEEL_OFS_BTN0] & 0x0F;
}

static bool button_location(wheel_button_t btn, uint8_t* ofs, uint8_t* bit) {
    switch (btn) {
        case WHEEL_BTN_SQUARE: *ofs = WHEEL_OFS_BTN0; *bit = 4; return true;
        case WHEEL_BTN_CROSS: *ofs = WHEEL_OFS_BTN0; *bit = 5; return true;
        case WHEEL_BTN_CIRCLE: *ofs = WHEEL_OFS_BTN0; *bit = 6; return true;
        case WHEEL_BTN_TRIANGLE: *ofs = WHEEL_OFS_BTN0; *bit = 7; return true;
        case WHEEL_BTN_L1: *ofs = WHEEL_OFS_BTN1; *bit = 0; return true;
        case WHEEL_BTN_R1: *ofs = WHEEL_OFS_BTN1; *bit = 1; return true;
        case WHEEL_BTN_L2: *ofs = WHEEL_OFS_BTN1; *bit = 2; return true;
        case WHEEL_BTN_R2: *ofs = WHEEL_OFS_BTN1; *bit = 3; return true;
        case WHEEL_BTN_SHARE: *ofs = WHEEL_OFS_BTN1; *bit = 4; return true;
        case WHEEL_BTN_OPTIONS: *ofs = WHEEL_OFS_BTN1; *bit = 5; return true;
        case WHEEL_BTN_L3: *ofs = WHEEL_OFS_BTN1; *bit = 6; return true;
        case WHEEL_BTN_R3: *ofs = WHEEL_OFS_BTN1; *bit = 7; return true;
        case WHEEL_BTN_PS: *ofs = WHEEL_OFS_BTN2; *bit = 0; return true;
        case WHEEL_BTN_TOUCHPAD: *ofs = WHEEL_OFS_BTN2; *bit = 1; return true;
        case WHEEL_BTN_ENTER: *ofs = WHEEL_OFS_BTN3; *bit = 0; return true;
        case WHEEL_BTN_DIAL_DOWN: *ofs = WHEEL_OFS_BTN3; *bit = 1; return true;
        case WHEEL_BTN_DIAL_UP: *ofs = WHEEL_OFS_BTN3; *bit = 2; return true;
        case WHEEL_BTN_MINUS: *ofs = WHEEL_OFS_BTN3; *bit = 3; return true;
        case WHEEL_BTN_PLUS: *ofs = WHEEL_OFS_BTN3; *bit = 4; return true;
        default: return false;  // dpad pseudo-buttons are folded into the hat
    }
}

void wheel_set_button(wheel_report_t* r, wheel_button_t btn, bool pressed) {
    uint8_t ofs, bit;
    if (!button_location(btn, &ofs, &bit)) {
        return;
    }
    if (pressed) {
        r->b[ofs] |= (uint8_t) (1u << bit);
    } else {
        r->b[ofs] &= (uint8_t) ~(1u << bit);
    }
}

bool wheel_get_button(const wheel_report_t* r, wheel_button_t btn) {
    uint8_t ofs, bit;
    if (!button_location(btn, &ofs, &bit)) {
        return false;
    }
    return (r->b[ofs] >> bit) & 1u;
}

const char* wheel_button_name(wheel_button_t btn) {
    static const char* const names[WHEEL_BTN_COUNT] = {
        "none", "square", "cross", "circle", "triangle", "L1", "R1", "L2", "R2",
        "share", "options", "L3", "R3", "PS", "touchpad", "enter", "dial_down",
        "dial_up", "minus", "plus", "dpad_up", "dpad_right", "dpad_down", "dpad_left",
    };
    return (btn < WHEEL_BTN_COUNT) ? names[btn] : "?";
}

const uint8_t wheel_feature_0xf3[7] = { 0x00, 0x38, 0x38, 0x00, 0x00, 0x00, 0x00 };
