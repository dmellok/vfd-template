#include <Arduino.h>
#include <U8g2lib.h>

// ============================================================================
//  Pin map — adjust to your wiring. Defaults match the INBN0BV1287UD carrier
//  connected to a Pico W at:
//      FILMENT_EN -> GP2
//      RESET      -> GP6
//      DATA       -> GP7
//      CS         -> GP8
//      CLOCK      -> GP9
//  Also: share GND between the Pico and the carrier, and power the carrier
//  separately (USB-C or DC005, 4.5-20V, >=2A). The VFD can draw ~1.5A.
// ============================================================================
static constexpr uint8_t PIN_VFD_FIL_EN = 2;
static constexpr uint8_t PIN_VFD_RESET  = 6;
static constexpr uint8_t PIN_VFD_DATA   = 7;
static constexpr uint8_t PIN_VFD_CS     = 8;
static constexpr uint8_t PIN_VFD_CLK    = 9;

// ============================================================================
//  LSB-first software SPI byte driver.
//  GP1287BI uses 8-bit SPI, LSB first (per datasheet). The stock u8g2
//  software SPI byte drivers are hardcoded MSB-first, and none of the
//  hardware-SPI pin options on the RP2040 line up with GP9 as SCK, so we
//  bit-bang it ourselves. A minimal callback is all that's needed: u8g2
//  handles the rest of the protocol (reset, command sequences, frame data).
// ============================================================================
extern "C" uint8_t vfd_byte_sw_spi_lsb(u8x8_t *u8x8, uint8_t msg,
                                       uint8_t arg_int, void *arg_ptr) {
    switch (msg) {
    case U8X8_MSG_BYTE_INIT:
        pinMode(PIN_VFD_CS,   OUTPUT);
        pinMode(PIN_VFD_CLK,  OUTPUT);
        pinMode(PIN_VFD_DATA, OUTPUT);
        digitalWrite(PIN_VFD_CS,  HIGH);
        digitalWrite(PIN_VFD_CLK, HIGH);   // SPI mode 3: clock idles high
        break;

    case U8X8_MSG_BYTE_SEND: {
        uint8_t *data = (uint8_t *)arg_ptr;
        while (arg_int-- > 0) {
            uint8_t b = *data++;
            for (uint8_t i = 0; i < 8; ++i) {
                digitalWrite(PIN_VFD_CLK,  LOW);
                digitalWrite(PIN_VFD_DATA, b & 1);
                b >>= 1;
                digitalWrite(PIN_VFD_CLK,  HIGH);
            }
        }
        break;
    }

    case U8X8_MSG_BYTE_START_TRANSFER: digitalWrite(PIN_VFD_CS, LOW);  break;
    case U8X8_MSG_BYTE_END_TRANSFER:   digitalWrite(PIN_VFD_CS, HIGH); break;
    default: return 0;
    }
    return 1;
}

// ============================================================================
//  VFD class. The library ships the GP1287AI driver — same command set as
//  the GP1287BI — but no pre-built constructor for software SPI, so we call
//  the setup function directly.
// ============================================================================
class VFD : public U8G2 {
public:
    VFD() {
        u8g2_Setup_futaba_vfd_gp1287ai_256x50_f(
            &u8g2, U8G2_R0,
            vfd_byte_sw_spi_lsb,
            u8x8_gpio_and_delay_arduino);
        u8x8_SetPin_4Wire_SW_SPI(getU8x8(),
            PIN_VFD_CLK, PIN_VFD_DATA, PIN_VFD_CS,
            U8X8_PIN_NONE,                   // no DC pin on this chip
            PIN_VFD_RESET);
    }

    void powerOnInit() {
        pinMode(PIN_VFD_FIL_EN, OUTPUT);
        pinMode(PIN_VFD_RESET,  OUTPUT);
        digitalWrite(PIN_VFD_RESET,  LOW);
        digitalWrite(PIN_VFD_FIL_EN, HIGH);  // active-HIGH per datasheet
        delay(500);                          // filament warm-up
        digitalWrite(PIN_VFD_RESET,  HIGH);
        delay(50);
        begin();
        setContrast(128);                    // 0..255 — dim or brighten to taste
    }
};

static VFD vfd;

void setup() {
    Serial.begin(115200);
    vfd.powerOnInit();

    vfd.setFont(u8g2_font_ncenB14_tr);
    vfd.clearBuffer();
    vfd.drawStr(40, 32, "Hello, world!");
    vfd.sendBuffer();
}

void loop() {}
