/*
 * auth_responder.ino — PS5 auth bench responder on Arduino Micro (ATmega32u4).
 *
 * Purpose
 * -------
 * Emulate the PS5 "licensed controller" auth feature-report interface so the
 * RP2350 bridge (firmware ROLE_AUTH) can complete the PS5 authentication
 * handshake on the bench, before a real licensed controller is available.
 *
 * The RP2350 enumerates this device on its PIO-USB host port (Port A,
 * GPIO12/13) and relays the console's auth challenges to it. Wire formats
 * mirror firmware/src/auth.c exactly:
 *
 *   GET FEATURE F3 (8 B)  -> {0xF3, 0x00, 0x38, 0x38, 0x00, 0x00, 0x00, 0x00}
 *   SET FEATURE F0 (64 B) -> [0]=0xF0 [1]=nonce_id [2]=page(0..4) [3..63]=data
 *                            (5 pages; console injects these via SET_REPORT)
 *   GET FEATURE F2 (16 B) -> [0]=0xF2 [1]=nonce_id [2]=status(0x00 ready /
 *                            0x10 busy) [3..11]=0 [12..15]=CRC32-LE(wire[0..11])
 *   GET FEATURE F1 (64 B) -> [0]=0xF1 [1]=nonce_id [2]=page(0..18)
 *                            [3..59]=signature data [60..63]=CRC32-LE(wire[0..59])
 *
 * The signature payload is a dummy deterministic pattern (the RP2350 checks
 * lengths/IDs/pages but does not enforce the CRC or the ECDSA content).
 *
 * Report descriptor: 4 vendor Feature reports (Usage Page 0xFF00) with bit
 * counts 504/504/120/56, satisfying firmware/src/devices.c auth_desc_check().
 *
 * Diagnostics go out the Arduino Micro CDC serial port (Serial @ 115200).
 *
 * Bench usage:
 *   1. Flash this sketch to the Arduino Micro.
 *   2. Plug the Micro into the RP2350 USB-A socket (Port A).
 *   3. Plug the RP2350 USB-C into the PC (bench) or the PS5.
 *   4. Inject the 5 nonce pages (SET F0) with the bench tool to start a job.
 */

#include <Arduino.h>
#include <HID.h>

// ---------------------------------------------------------------------------
// Protocol constants (mirror firmware/src/auth.h)
// ---------------------------------------------------------------------------
#define AUTH_NONCE_PAGES   5
#define AUTH_SIG_PAGES    19
#define AUTH_PAGE_LEN     63   // feature payload bytes after the report ID
#define AUTH_STATUS_BUSY  0x10
#define AUTH_STATUS_READY 0x00

#define RID_F0 0xF0
#define RID_F1 0xF1
#define RID_F2 0xF2
#define RID_F3 0xF3

// ---------------------------------------------------------------------------
// CRC32 — mirrors firmware/src/crc32.c (reflected, init 0, pre/post inversion,
// poly 0xEDB88320). The RP2350 logs but does not enforce it; included for
// fidelity with the real wire format.
// ---------------------------------------------------------------------------
static uint32_t crc32_calc(const uint8_t* data, size_t len)
{
  uint32_t crc = 0xFFFFFFFFu;
  while (len--) {
    crc ^= *data++;
    for (uint8_t k = 0; k < 8; k++) {
      crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
  }
  return ~crc;
}

// ---------------------------------------------------------------------------
// Report descriptor: four vendor Feature reports matching the wheel's auth layout.
//   F0: 63 B nonce page (SET)    F1: 63 B signature page (GET)
//   F2: 15 B status     (GET)    F3:  7 B page sizes  (GET)
// ---------------------------------------------------------------------------
static const uint8_t report_desc[] = {
  0x06, 0x00, 0xFF,              // Usage Page (Vendor 0xFF00)
  0x09, 0x01,                    // Usage (0x01)
  0xA1, 0x01,                    // Collection (Application)
  0x85, RID_F0,                  //   Report ID 0xF0
  0x09, 0x01,                    //   Usage (0x01)
  0x75, 0x08,                    //   Report Size 8
  0x95, AUTH_PAGE_LEN,           //   Report Count 63
  0xB1, 0x02,                    //   Feature (Data, Var, Abs)
  0x85, RID_F1,                  //   Report ID 0xF1
  0x09, 0x02,                    //   Usage (0x02)
  0x75, 0x08,
  0x95, AUTH_PAGE_LEN,
  0xB1, 0x02,
  0x85, RID_F2,                  //   Report ID 0xF2
  0x09, 0x03,                    //   Usage (0x03)
  0x75, 0x08,
  0x95, 15,
  0xB1, 0x02,
  0x85, RID_F3,                  //   Report ID 0xF3
  0x09, 0x04,                    //   Usage (0x04)
  0x75, 0x08,
  0x95, 7,
  0xB1, 0x02,
  0xC0                           // End Collection
};

// 9-byte HID descriptor (bReportType 0x22, wReportLength = report_desc size).
static const uint8_t hid_desc[] = {
  9, 0x21, 0x01, 0x01, 0x00, 0x01, 0x22,
  (uint8_t)(sizeof(report_desc) & 0xFF),
  (uint8_t)(sizeof(report_desc) >> 8)
};

// ---------------------------------------------------------------------------
// Responder state
// ---------------------------------------------------------------------------
static uint8_t nonce_pages[AUTH_NONCE_PAGES][AUTH_PAGE_LEN]; // stored verbatim
static uint8_t nonce_mask;   // bit set per received F0 page
static uint8_t nonce_id;     // from F0 page 0, echoed in F1/F2
static uint8_t serve_page;   // next F1 page to serve (0..18, wraps)

// Fixed F3 reply (mirror of wheel_report.c wheel_feature_0xf3 wire form).
static const uint8_t f3_wire[8] = { RID_F3, 0x00, 0x38, 0x38, 0x00, 0x00, 0x00, 0x00 };
static uint8_t f2_wire[16];
static uint8_t f1_wire[64];
static uint8_t rxbuf[64];

// ---------------------------------------------------------------------------
// USB class module: one HID interface, one interrupt-IN endpoint.
// CDC takes interface 0-1 and endpoints 1-3, so this module gets
// interface 2 and endpoint 4 (assigned by PluggableUSBModule).
// ---------------------------------------------------------------------------
static uint8_t epType[1] = { EP_TYPE_INTERRUPT_IN };

class AuthResponder : public PluggableUSBModule {
public:
  AuthResponder() : PluggableUSBModule(1, 1, epType)
  {
    PluggableUSB().plug(this);
  }

protected:
  int getInterface(uint8_t* interfaceCount) override
  {
    *interfaceCount += 1;
    struct {
      InterfaceDescriptor hid;
      HIDDescDescriptor   desc;
      EndpointDescriptor  in;
    } desc = {
      D_INTERFACE(pluggedInterface, 1, USB_DEVICE_CLASS_HUMAN_INTERFACE, 0, 0),
      D_HIDREPORT(sizeof(report_desc)),
      D_ENDPOINT(USB_ENDPOINT_IN(pluggedEndpoint),
                 USB_ENDPOINT_TYPE_INTERRUPT, 64, 1)
    };
    return USB_SendControl(0, &desc, sizeof(desc));
  }

  int getDescriptor(USBSetup& setup) override
  {
    // Only interface-recipient standard GET_DESCRIPTOR (0x81).
    if (setup.bmRequestType != REQUEST_DEVICETOHOST_STANDARD_INTERFACE) return 0;
    if (setup.wIndex != pluggedInterface) return 0;

    if (setup.wValueH == HID_HID_DESCRIPTOR_TYPE) {          // 0x21
      return USB_SendControl(0, hid_desc, sizeof(hid_desc));
    }
    if (setup.wValueH == HID_REPORT_DESCRIPTOR_TYPE) {       // 0x22
      return USB_SendControl(0, report_desc, sizeof(report_desc));
    }
    return 0;
  }

  bool setup(USBSetup& setup) override
  {
    if (pluggedInterface != setup.wIndex) return false;

    // Device -> host class requests (GET_REPORT).
    if (setup.bmRequestType == REQUEST_DEVICETOHOST_CLASS_INTERFACE) {
      if (setup.bRequest != HID_GET_REPORT) return true; // swallow GET_IDLE/PROTOCOL
      if (setup.wValueH != HID_REPORT_TYPE_FEATURE) return true;
      switch (setup.wValueL) {
        case RID_F3: serve_f3(); break;
        case RID_F2: serve_f2(); break;
        case RID_F1: serve_f1(); break;
        default: break;
      }
      return true;
    }

    // Host -> device class requests (SET_REPORT).
    if (setup.bmRequestType == REQUEST_HOSTTODEVICE_CLASS_INTERFACE) {
      if (setup.bRequest != HID_SET_REPORT) return true; // swallow SET_IDLE/PROTOCOL
      if (setup.wValueH == HID_REPORT_TYPE_FEATURE && setup.wValueL == RID_F0) {
        handle_f0();
      }
      return true;
    }
    return false;
  }

  uint8_t getShortName(char* name) override
  {
    memcpy(name, "AUTH", 4);
    return 4;
  }

private:
  static void serve_f3()
  {
    // New auth round: reset nonce/signature serving state.
    nonce_mask = 0;
    nonce_id = 0;
    serve_page = 0;
    USB_SendControl(0, f3_wire, sizeof(f3_wire));
    Serial.println(F("[auth] GET F3 -> page sizes"));
  }

  static void serve_f2()
  {
    f2_wire[0] = RID_F2;
    f2_wire[1] = nonce_id;
    f2_wire[2] = (nonce_mask == (uint8_t)((1u << AUTH_NONCE_PAGES) - 1u))
                 ? AUTH_STATUS_READY : AUTH_STATUS_BUSY;
    memset(&f2_wire[3], 0, 9);
    uint32_t crc = crc32_calc(f2_wire, 12);
    f2_wire[12] = (uint8_t)(crc);
    f2_wire[13] = (uint8_t)(crc >> 8);
    f2_wire[14] = (uint8_t)(crc >> 16);
    f2_wire[15] = (uint8_t)(crc >> 24);
    USB_SendControl(0, f2_wire, sizeof(f2_wire));
    Serial.print(F("[auth] GET F2 -> status="));
    Serial.println(f2_wire[2] == AUTH_STATUS_READY ? F("READY") : F("BUSY"));
  }

  static void serve_f1()
  {
    f1_wire[0] = RID_F1;
    f1_wire[1] = nonce_id;
    f1_wire[2] = serve_page;
    // Dummy signature payload: 57 deterministic bytes.
    for (uint8_t i = 0; i < 57; i++) {
      f1_wire[3 + i] = (uint8_t)(0xA5u ^ (serve_page * 7u) ^ (i * 13u));
    }
    uint32_t crc = crc32_calc(f1_wire, 60);
    f1_wire[60] = (uint8_t)(crc);
    f1_wire[61] = (uint8_t)(crc >> 8);
    f1_wire[62] = (uint8_t)(crc >> 16);
    f1_wire[63] = (uint8_t)(crc >> 24);
    serve_page++;
    if (serve_page >= AUTH_SIG_PAGES) serve_page = 0;
    USB_SendControl(0, f1_wire, sizeof(f1_wire));
    Serial.print(F("[auth] GET F1 -> page "));
    Serial.println((uint8_t)(serve_page == 0 ? AUTH_SIG_PAGES - 1 : serve_page - 1));
  }

  static void handle_f0()
  {
    int n = USB_RecvControl(rxbuf, 64);
    if (n != 64) {
      Serial.print(F("[auth] SET F0 short data ("));
      Serial.print(n);
      Serial.println(F(")"));
      return;
    }
    if (rxbuf[0] != RID_F0) return;
    uint8_t page = rxbuf[2];
    if (page >= AUTH_NONCE_PAGES) return;
    if (page == 0) {
      // New nonce round: reset state, derive nonce id from the first page.
      nonce_mask = 0;
      nonce_id = rxbuf[1];
      serve_page = 0;
    }
    memcpy(nonce_pages[page], &rxbuf[1], AUTH_PAGE_LEN);
    nonce_mask |= (uint8_t)(1u << page);
    Serial.print(F("[auth] SET F0 page "));
    Serial.print(page);
    Serial.print(F(" nonce_id=0x"));
    if (rxbuf[1] < 0x10) Serial.print('0');
    Serial.println(rxbuf[1], HEX);
  }
};

static AuthResponder authResponder;

void setup()
{
  Serial.begin(115200);
  // Best effort: wait up to 2 s for the CDC port to open so that early
  // diagnostics are visible on the host.
  uint32_t t0 = millis();
  while (!Serial && (millis() - t0) < 2000) {
    delay(10);
  }
  Serial.println(F("[auth] Arduino Micro PS5 auth responder ready"));
}

void loop()
{
  // The interrupt-IN endpoint is never polled by the RP2350 host during the
  // auth flow; all traffic is control-transfer feature reports.
  delay(1000);
}