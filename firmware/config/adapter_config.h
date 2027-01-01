// User-facing adapter configuration. Rebuild and reflash after editing.
//
// Status of each setting:
//   [spec]     given by the owner
//   [measure]  must be confirmed on the real rig (host-tools/rim_probe.py, host-tools/pull_log.py)
#ifndef ADAPTER_CONFIG_H
#define ADAPTER_CONFIG_H

#include "devices.h"
#include "wheel_report.h"

// ------------------------------------------------------------------ buttons
// { Simagic source button (1-based HID Button usage), console control [, min hold ms] }
// Several sources may drive the same target (logical OR). The optional third value
// keeps a short press (rotary encoder pulse) visible to the console for that long;
// use it only for controls measured as short pulses.
//
// To record another wheel, run host-tools/rim_probe.py with the base on the PC: it asks
// for each function in turn and prints a replacement block.
#define CFG_BUTTON_MAP                                                              \
    /* Second wizard run on the owner's GT Neo, 2026-11-18 (measured press in ms). */  \
    { 6, WHEEL_BTN_PS, 0 },          /* [spec] 140 */                                   \
    { 10, WHEEL_BTN_CROSS, 50 },     /* 36: short tap measured, held 50 ms */           \
    { 9, WHEEL_BTN_CIRCLE, 0 },      /* 160 */                                          \
    { 13, WHEEL_BTN_R1, 0 },         /* [spec] right shift paddle, 156 */               \
    { 14, WHEEL_BTN_L1, 0 },         /* left shift paddle, 120 */                       \
    { 7, WHEEL_BTN_TRIANGLE, 0 },    /* 172 */                                          \
    { 4, WHEEL_BTN_SQUARE, 0 },      /* 144 */                                          \
    { 18, WHEEL_BTN_SHARE, 0 },      /* owner's choice, 2027-01-01 (was Enter) */        \
    { 12, WHEEL_BTN_DIAL_UP, 0 },    /* 176 */                                          \
    { 11, WHEEL_BTN_DIAL_DOWN, 0 },  /* 176 */                                          \
    { 33, WHEEL_BTN_PLUS, 0 },       /* 176 */                                          \
    { 34, WHEEL_BTN_MINUS, 0 },      /* 176 */                                          \
    { 17, WHEEL_BTN_L2, 0 },         /* 176 */                                          \
    { 23, WHEEL_BTN_R2, 0 },         /* 176 */                                          \
    { 38, WHEEL_BTN_L3, 0 },         /* 176 */                                          \
    { 37, WHEEL_BTN_R3, 0 },         /* 176 */                                          \
    { 29, WHEEL_BTN_DPAD_UP, 0 },    /* 36 (holds are not applied to D-pad targets) */   \
    { 30, WHEEL_BTN_DPAD_RIGHT, 0 }, /* 140 */                                          \
    { 28, WHEEL_BTN_DPAD_DOWN, 0 },  /* 140 */                                          \
    { 25, WHEEL_BTN_DPAD_LEFT, 0 },  /* 108 */                                          \
    { 26, WHEEL_BTN_OPTIONS, 0 },    /* Start / pause, owner's choice, 2027-01-01 */

// A second map, used when the owner's 330 mm wheel (Neo X hub) is on the
// base. Recorded with host-tools/rim_probe.py, 2027-01-01. CFG_BUTTON_MAP is the GT Neo's.
#define CFG_BUTTON_MAP_330                                                          \
    { 1, WHEEL_BTN_PS, 0 },                                                           \
    { 4, WHEEL_BTN_CROSS, 0 },                                                        \
    { 3, WHEEL_BTN_CIRCLE, 0 },                                                       \
    { 8, WHEEL_BTN_TRIANGLE, 0 },                                                     \
    { 7, WHEEL_BTN_SQUARE, 0 },                                                       \
    { 13, WHEEL_BTN_R1, 0 },         /* right shift paddle */                         \
    { 14, WHEEL_BTN_L1, 0 },         /* left shift paddle */                          \
    { 26, WHEEL_BTN_OPTIONS, 0 },                                                     \
    { 18, WHEEL_BTN_SHARE, 0 },                                                       \
    { 29, WHEEL_BTN_DPAD_UP, 0 },                                                     \
    { 30, WHEEL_BTN_DPAD_RIGHT, 0 },                                                  \
    { 28, WHEEL_BTN_DPAD_DOWN, 0 },                                                   \
    { 25, WHEEL_BTN_DPAD_LEFT, 0 },                                                   \
    { 6, WHEEL_BTN_L2, 0 },                                                           \
    { 2, WHEEL_BTN_R2, 0 },                                                           \
    { 17, WHEEL_BTN_L3, 0 },                                                          \
    { 23, WHEEL_BTN_R3, 0 },                                                          \
    { 11, WHEEL_BTN_DIAL_UP, 50 },   /* 47: encoder pulse, held 50 ms */              \
    { 12, WHEEL_BTN_DIAL_DOWN, 50 }, /* 50 */                                         \
    { 38, WHEEL_BTN_PLUS, 50 },      /* 48 */                                         \
    { 37, WHEEL_BTN_MINUS, 50 },     /* 50 */

// Byte 28 of the base's input report 1 (report ID included) tells the two wheels apart:
// measured twice each on the owner's base, 2027-01-01; 0 while no wheel is connected. Its
// official meaning is unknown, so any other value keeps the map in use.
#define CFG_RIM_ID_GT_NEO 0x46
#define CFG_RIM_ID_330 0x4B

// ------------------------------------------------------------------ axes
// Steering: Simagic Generic-Desktop X, scaled linearly from its logical range to
// 0..65535 (0 = full left). Set to 1 if the measured direction is reversed.
#define CFG_STEER_INVERT 0  // confirmed 2026-11-18: anticlockwise lowers the reading (0 = left)

// Pedals: VRS Z -> throttle, VRS Y -> brake [spec]. The console expects 0xFFFF
// released and 0 fully pressed. CFG_PEDALS_RISE_WHEN_PRESSED = 1 means the VRS value grows as
// the pedal is pressed (logical minimum = released).
#define CFG_PEDALS_RISE_WHEN_PRESSED 1  // confirmed 2026-11-18: 0 released, rises when pressed

// Pedals plugged into the Simagic base (P1000): the base reports them as extra axes of
// its own input report. Choose which axis is which pedal: WHEEL_AXIS_Y, _Z, _RX, _RY,
// _RZ, _SLIDER, or WHEEL_AXIS_NONE to leave the pedal released. [measure]: press one
// pedal at a time, then read the AXIS lines of the log (host-tools/pull_log.py).
// Measured 2026-12-31 on the P1000 (boot #19, one press / two / three): throttle Y, brake Z,
// clutch Rx. Slider and Rz moved without the pedals (probably the clutch paddles).
// A separate USB pedal set (VRS), when present, takes priority over these.
#define CFG_BASE_THROTTLE_AXIS WHEEL_AXIS_Y
#define CFG_BASE_BRAKE_AXIS WHEEL_AXIS_Z
#define CFG_BASE_CLUTCH_AXIS WHEEL_AXIS_RX
// 1 = the axis value grows when the pedal is pressed (0 at rest in the logs of 2026-12-30).
#define CFG_BASE_PEDALS_RISE_WHEN_PRESSED 1

// VRS clutch only. Clutch stays released (0xFFFF) until its source and behaviour are verified.
#define CFG_CLUTCH_ENABLED 0

// ------------------------------------------------------------------ status LED
// Brightness of the board's LED, 0..100 % (0 = always off). Lowered on request 2026-12-31.
#define CFG_LED_BRIGHTNESS_PERCENT 3

// ------------------------------------------------------------------ force feedback
// Enabled on request [spec]. 0 = no motor torque at all, for tests.
#define CFG_FFB_ENABLED 1

// Direction: set to 1 if, in GT7, the wheel pushes AWAY from centre when driving straight
// (it must pull back towards centre). Confirmed with 0 on PS5 2027-01-01 (Alpha EVO).
// A positive Simagic magnitude turns the wheel anticlockwise.
#define CFG_GPRO_FFB_INVERT 0
//
// Hard cap of force + vibration, % of the wheelbase's range. 30 for the first drives,
// raised to 60 at the owner's request, 2027-01-01.
#define CFG_GPRO_STRENGTH_PERCENT 60
// Vibration (TRUEFORCE) level: 100 = same scale as the force, 0 = off, up to 255.
// Raised from 100 at the owner's request, 2027-01-01.
#define CFG_GPRO_TF_GAIN_PERCENT 150
// Vibration alone never exceeds this share of the force scale (before the cap above).
#define CFG_GPRO_TF_LIMIT_PERCENT 20
// Rotation set in SimPro Manager. GT7 asks a G PRO for a range per car: steering is scaled
// from this one. 0 = no scaling.
#define CFG_BASE_ROTATION_DEGREES 900
// Rev lights: the game's shift lights drive the pattern stored in the rim (colours set in
// SimPro Manager). 0 = nothing sent to the rim.
#define CFG_GPRO_REV_LEDS 1

// Forces stop at boot, console unconfigure/suspend and wheelbase loss.

#endif
