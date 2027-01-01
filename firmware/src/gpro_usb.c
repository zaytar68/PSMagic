// USB descriptors of the G PRO trial build (replaces usb_descriptors.c in that target).
//
// Layout and strings as presented by DriveHub, accepted by a PS5 (ghj1214kr/rp-wheel-bridge
// docs/drivehub.md), typos included. The serial number is a placeholder.
#include <string.h>

#include "device/usbd_pvt.h"
#include "gpro.h"
#include "tusb.h"

static const tusb_desc_device_t desc_device = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = 0,
    .bDeviceSubClass = 0,
    .bDeviceProtocol = 0,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = GPRO_VID,
    .idProduct = GPRO_PID,
    .bcdDevice = GPRO_BCD_DEVICE,
    .iManufacturer = 1,
    .iProduct = 2,
    .iSerialNumber = 3,
    .bNumConfigurations = 1,
};

#define CONFIG_LEN 98
#define ITF(n, eps) 9, TUSB_DESC_INTERFACE, n, 0, eps, TUSB_CLASS_HID, 0, 0, 0
#define HID(bcd, len) 9, HID_DESC_TYPE_HID, U16_TO_U8S_LE(bcd), 0, 1, HID_DESC_TYPE_REPORT, U16_TO_U8S_LE(len)
#define EP(addr, size, ms) 7, TUSB_DESC_ENDPOINT, addr, TUSB_XFER_INTERRUPT, U16_TO_U8S_LE(size), ms

static const uint8_t desc_configuration[] = {
    9, TUSB_DESC_CONFIGURATION, U16_TO_U8S_LE(CONFIG_LEN), 3, 1, 0, 0xC0, 100,  // self-powered, 200 mA
    ITF(GPRO_ITF_INPUT, 2), HID(0x0110, GPRO_IF0_DESC_LEN), EP(0x01, 64, 1), EP(0x81, 64, 5),
    ITF(GPRO_ITF_HIDPP, 1), HID(0x0111, GPRO_HIDPP_DESC_LEN), EP(0x83, 20, 5),
    ITF(GPRO_ITF_FFB, 2), HID(0x0111, GPRO_FFB_DESC_LEN), EP(0x82, 64, 1), EP(0x02, 64, 1),
};
_Static_assert(sizeof(desc_configuration) == CONFIG_LEN, "configuration length");

static const char* const strings[] = {
    NULL,
    "Logitech ",
    "PRO Raccing Wheel for Playstation /PC",
    "000000000000",
};

uint8_t const* tud_descriptor_device_cb(void) {
    return (uint8_t const*) &desc_device;
}

uint8_t const* tud_descriptor_configuration_cb(uint8_t index) {
    (void) index;
    return desc_configuration;
}

uint8_t const* tud_hid_descriptor_report_cb(uint8_t itf) {
    return itf == GPRO_ITF_INPUT ? gpro_if0_report_desc : itf == GPRO_ITF_HIDPP ? gpro_hidpp_report_desc
                                                                               : gpro_ffb_report_desc;
}

uint16_t const* tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
    (void) langid;
    static uint16_t buf[40];
    uint8_t n = 0;
    if (index == 0) {
        buf[1] = 0x0409;
        n = 1;
    } else {
        if (index >= TU_ARRAY_SIZE(strings)) {
            return NULL;
        }
        for (const char* s = strings[index]; s[n] != 0 && n < TU_ARRAY_SIZE(buf) - 1; n++) {
            buf[1 + n] = (uint8_t) s[n];
        }
    }
    buf[0] = (uint16_t) ((TUSB_DESC_STRING << 8) | (2 * n + 2));
    return buf;
}

// Feature report 0x31 is 253 bytes, more than TinyUSB's 64-byte HID buffer (which cannot be
// enlarged: it also sets the size of the OUT transfers). TinyUSB lets the application put a
// driver in front of the built-in ones: this one is the HID driver plus that single request.
static uint8_t feature_31[GPRO_FEATURE_31_LEN];

static bool gpro_control_xfer(uint8_t rhport, uint8_t stage, tusb_control_request_t const* req) {
    if (req->bmRequestType == 0xA1 && req->bRequest == HID_REQ_CONTROL_GET_REPORT && req->wValue == 0x0331 &&
        req->wIndex == GPRO_ITF_INPUT) {
        if (stage == CONTROL_STAGE_SETUP) {
            memcpy(feature_31, gpro_feature_0x31_head, sizeof(gpro_feature_0x31_head));
            return tud_control_xfer(rhport, req, feature_31, sizeof(feature_31));
        }
        return true;
    }
    return hidd_control_xfer_cb(rhport, stage, req);
}

usbd_class_driver_t const* usbd_app_driver_get_cb(uint8_t* driver_count) {
    static const usbd_class_driver_t driver = {
        .name = "GPRO",
        .init = hidd_init,
        .deinit = hidd_deinit,
        .reset = hidd_reset,
        .open = hidd_open,
        .control_xfer_cb = gpro_control_xfer,
        .xfer_cb = hidd_xfer_cb,
        .xfer_isr = NULL,
        .sof = NULL,
    };
    *driver_count = 1;
    return &driver;
}
