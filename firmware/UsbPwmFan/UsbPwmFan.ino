//
// Sketch entry point.
//
// RP2040 port of the usb-pwm-fan firmware. Open this sketch folder directly
// in the Arduino IDE. You will need:
//   - Board package "Raspberry Pi Pico/RP2040" by Earle F. Philhower, III
//     (install via Boards Manager, board URL:
//     https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json)
//   - Board: "Waveshare RP2040-Zero" (or "Generic RP2040" for other boards)
//   - Tools > USB Stack: "Adafruit TinyUSB"
//   - Library "Adafruit NeoPixel" (only if STATUS_LED_IS_NEOPIXEL is 1 in
//     Config.h, which is the default, matching the RP2040-Zero board)
//
// See ../README.md for wiring and build/upload instructions.
//

#include <Arduino.h>
#include <hardware/watchdog.h>

#include "Config.h"
#include "FanController.h"
#include "UsbFanInterface.h"

#if STATUS_LED_IS_NEOPIXEL
#include <Adafruit_NeoPixel.h>
static Adafruit_NeoPixel statusPixel(1, NEOPIXEL_LED_PIN, NEO_GRB + NEO_KHZ800);
#endif

static void ledSet(bool on)
{
#if STATUS_LED_IS_NEOPIXEL
    if (on) {
        statusPixel.setPixelColor(0, statusPixel.Color(NEOPIXEL_LED_R, NEOPIXEL_LED_G, NEOPIXEL_LED_B));
    } else {
        statusPixel.setPixelColor(0, 0);
    }
    statusPixel.show();
#else
    digitalWrite(STATUS_LED_PIN, on ? HIGH : LOW);
#endif
}

#define STATE_IDLE 0
#define STATE_READ_REGISTER 1
#define STATE_WRITE_REGISTER 2
#define STATE_WRITE_VALUE 3
#define STATE_ERROR 4
static int command_state = STATE_IDLE;
static int command_register;
static long command_value;
static bool command_hex_mode;

static void serialChar(char c)
{
    if (c == '\n' || c == '\r') {
        Serial.println();
        if (command_state == STATE_READ_REGISTER && command_register >= 0) {
            uint16_t len = 0;
            const void* data = TheFanController.readRegister(command_register, &len);
            if (data) {
                if (command_register == REGISTER_SERIAL_NUMBER) {
                    Serial.write((const uint8_t*)data, len);
                    Serial.println();
                } else {
                    Serial.println(*(const uint16_t*)data);
                }
            } else {
                Serial.println(F("READ ERROR"));
            }
        } else if (command_state == STATE_WRITE_VALUE && command_value >= 0) {
            bool rv = TheFanController.writeRegister(command_register, command_value);
            if (!rv) {
                Serial.println(F("WRITE ERROR"));
            }
        } else if (command_state != STATE_IDLE) {
            Serial.println(F("ERROR"));
        }

        command_state = STATE_IDLE;
        return;
    }

    // Don't echo back control or non-ASCII chars
    if (c < 0x20 || c >= 127) {
        c = '~';
        command_state = STATE_ERROR;
    }

    Serial.write(c);
    if (command_state == STATE_IDLE) {
        if (c == 'R') {
            command_state = STATE_READ_REGISTER;
        } else if (c == 'W') {
            command_state = STATE_WRITE_REGISTER;
        } else {
            command_state = STATE_ERROR;
        }
        command_register = -1;
        command_value = -1;
        command_hex_mode = false;
    } else if (command_state == STATE_READ_REGISTER ||
               command_state == STATE_WRITE_REGISTER ||
               command_state == STATE_WRITE_VALUE) {
        // Convert to lower case
        c |= 0x20;

        long digits = command_state == STATE_WRITE_VALUE ? command_value : command_register;

        if (digits < 0 && c != 'x') {
            // Ignore leading space
            if (c == ' ') {
                return;
            }
            digits = 0;
        } else if (digits == 0 && c != 'x' && c != ',' && !command_hex_mode) {
            // Disallow leading 0, other than hex prefix
            command_state = STATE_ERROR;
            return;
        }

        if (c >= '0' && c <= '9') {
            digits = digits * (command_hex_mode ? 16 : 10) + c - '0';
        } else if (c >= 'a' && c <= 'f' && command_hex_mode) {
            digits = digits * 16 + c - 'a' + 10;
        } else if (c == 'x' && digits == 0 && !command_hex_mode) {
            digits = -1;
            command_hex_mode = true;
        } else if (command_state == STATE_WRITE_REGISTER && c == ',') {
            command_register = digits;
            if (command_register > 0xff) {
                command_state = STATE_ERROR;
            } else {
                command_hex_mode = false;
                command_state = STATE_WRITE_VALUE;
            }
            return;
        } else {
            command_state = STATE_ERROR;
        }

        if (command_state == STATE_WRITE_VALUE) {
            command_value = digits;
            if (command_value > 0xffff) {
                command_state = STATE_ERROR;
            }
        } else {
            command_register = (int)digits;
            if (command_register > 0xff) {
                command_state = STATE_ERROR;
            }
        }
    }
}

void setup()
{
    watchdog_enable(2000, true);

#if STATUS_LED_IS_NEOPIXEL
    statusPixel.begin();
#else
    pinMode(STATUS_LED_PIN, OUTPUT);
#endif

    Serial.begin(115200);

    TheFanController.begin();
    TheUsbFanInterface.begin();
}

static bool blink_state;
static unsigned long next_blink;
static unsigned long stall_time;

void loop()
{
    unsigned long now = millis();
    uint8_t mode = TheFanController.ledMode();
    if (mode == LED_MODE_AUTO) {
        bool stalled = TheFanController.checkStall();
        if (stalled) {
            if (stall_time == 0) {
                stall_time = now;
            }
            // Allow 1 sec for tachometer start up
            stalled = (now - stall_time > 1000);
        } else {
            stall_time = 0;
        }
        mode = stalled ? LED_MODE_BLINK : LED_MODE_OFF;
    }
    if (mode == LED_MODE_ON) {
        ledSet(true);
    } else if (mode == LED_MODE_OFF) {
        ledSet(false);
    } else if (mode == LED_MODE_BLINK) {
        if (now > next_blink) {
            if (blink_state) {
                ledSet(false);
                next_blink += 140;
            } else {
                ledSet(true);
                next_blink += 10;
            }
            blink_state = !blink_state;
        }
    }

    while (Serial.available()) {
        serialChar((char)Serial.read());
    }

    watchdog_update();
}
