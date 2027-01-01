// Input report sent to the console: layout, buttons and axes.
//
// The layout and the fixed F3 reply are taken from jfedor2/wheel-adapter (MIT,
// Copyright (c) 2026 Jacek Fedorynski), whose author reports PS5/GT7 operation with them.
#ifndef WHEEL_REPORT_H
#define WHEEL_REPORT_H

#include <stdbool.h>
#include <stdint.h>

#define WHEEL_INPUT_REPORT_ID 1
#define WHEEL_INPUT_PAYLOAD_LEN 63  // bytes after the report ID

// Byte offsets inside the 63-byte input payload (report ID excluded).
#define WHEEL_OFS_LX 0
#define WHEEL_OFS_LY 1
#define WHEEL_OFS_RX 2
#define WHEEL_OFS_RY 3
#define WHEEL_OFS_BTN0 4  // bits 0-3 dpad, 4 square, 5 cross, 6 circle, 7 triangle
#define WHEEL_OFS_BTN1 5  // L1 R1 L2 R2 share options L3 R3
#define WHEEL_OFS_BTN2 6  // bit 0 PS, bit 1 touchpad, bits 2-7 counter
#define WHEEL_OFS_WHEEL 42  // uint16 LE, 0 = full left, 0x8000 centre
#define WHEEL_OFS_THROTTLE 44  // uint16 LE, 0xFFFF released, 0 fully pressed
#define WHEEL_OFS_BRAKE 46
#define WHEEL_OFS_CLUTCH 48
#define WHEEL_OFS_GEARS 50
#define WHEEL_OFS_BTN3 53  // bit 0 enter, 1 dial down, 2 dial up, 3 minus, 4 plus

#define WHEEL_DPAD_NEUTRAL 8

typedef enum {
    WHEEL_BTN_NONE = 0,
    WHEEL_BTN_SQUARE,
    WHEEL_BTN_CROSS,
    WHEEL_BTN_CIRCLE,
    WHEEL_BTN_TRIANGLE,
    WHEEL_BTN_L1,
    WHEEL_BTN_R1,
    WHEEL_BTN_L2,
    WHEEL_BTN_R2,
    WHEEL_BTN_SHARE,
    WHEEL_BTN_OPTIONS,
    WHEEL_BTN_L3,
    WHEEL_BTN_R3,
    WHEEL_BTN_PS,
    WHEEL_BTN_TOUCHPAD,
    WHEEL_BTN_ENTER,
    WHEEL_BTN_DIAL_DOWN,
    WHEEL_BTN_DIAL_UP,
    WHEEL_BTN_MINUS,
    WHEEL_BTN_PLUS,
    WHEEL_BTN_DPAD_UP,  // combined with the source hat
    WHEEL_BTN_DPAD_RIGHT,
    WHEEL_BTN_DPAD_DOWN,
    WHEEL_BTN_DPAD_LEFT,
    WHEEL_BTN_COUNT
} wheel_button_t;

typedef struct {
    uint8_t b[WHEEL_INPUT_PAYLOAD_LEN];
} wheel_report_t;

void wheel_report_neutral(wheel_report_t* r);
void wheel_set_button(wheel_report_t* r, wheel_button_t btn, bool pressed);
bool wheel_get_button(const wheel_report_t* r, wheel_button_t btn);
void wheel_set_dpad(wheel_report_t* r, uint8_t dir);  // 0-7 clockwise from north, 8 neutral
uint8_t wheel_get_dpad(const wheel_report_t* r);
void wheel_set_u16(wheel_report_t* r, uint8_t ofs, uint16_t v);
uint16_t wheel_get_u16(const wheel_report_t* r, uint8_t ofs);
const char* wheel_button_name(wheel_button_t btn);

// Fixed GET_REPORT(feature) reply, payload only (report ID excluded).
extern const uint8_t wheel_feature_0xf3[7];

#endif
