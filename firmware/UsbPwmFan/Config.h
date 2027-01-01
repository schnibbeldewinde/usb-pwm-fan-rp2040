//
// Board/pin configuration for the RP2040 port.
//
// This firmware runs on any board using the raw RP2040 chip. The primary
// board it's written for is the Waveshare RP2040-Zero (very small, cheap,
// and popular; select board type "Waveshare RP2040-Zero" in the Arduino
// IDE), but plain Raspberry Pi Pico boards and other RP2040 clones work too
// (select board type "Generic RP2040"); adjust the pins below to match
// whatever board you have.
//
// GPIO-to-PWM-slice mapping is fixed in RP2040 silicon (slice = (gpio>>1)&7,
// channel = gpio&1) and is the same on every board. FAN1_PWM_PIN and
// FAN2_PWM_PIN below default to adjacent pins that share one PWM slice
// (channels A and B); FAN3_PWM_PIN uses a different slice. This is fine: all
// three fans always share one global PWM period (see REGISTER_PWM_PERIOD),
// so two fans sharing a slice never causes a conflict. If you change these,
// just make sure no two fan PWM pins are actually the *same* pin.
//
// GP0-GP9 are broken out on essentially every RP2040 board (Pico, Pico W,
// RP2040-Zero, and most clones), so the defaults below stick to that range
// and should work without changes on any of them.
//

#ifndef CONFIG_H
#define CONFIG_H

#define NUM_FANS 3

// PWM (fan speed control) output pins.
#define FAN1_PWM_PIN 2
#define FAN2_PWM_PIN 3
#define FAN3_PWM_PIN 4

// Tachometer (fan speed readback) input pins. Each needs a pull-up (internal
// pull-up is enabled in software, so no external resistor is required, unlike
// the original AVR hardware).
#define FAN1_TACH_PIN 6
#define FAN2_TACH_PIN 7
#define FAN3_TACH_PIN 8

// Status LED.
//
// Set to 1 for boards like the RP2040-Zero or RP2040-Matrix that have a
// single WS2812 ("NeoPixel") RGB LED instead of a plain GPIO LED. This is
// the default, since it matches the RP2040-Zero. Requires the "Adafruit
// NeoPixel" library (install via Library Manager).
//
// Set to 0 for boards with a plain GPIO LED (e.g. Raspberry Pi Pico), and
// set STATUS_LED_PIN below accordingly. Note: on Pico W boards, the onboard
// LED is wired through the CYW43 wifi chip, not a plain GPIO; either pick a
// spare GPIO and wire an external LED, or leave the LED permanently off
// (see REGISTER_LED_CONTROL) by building with neither option wired up.
#define STATUS_LED_IS_NEOPIXEL 1

#if STATUS_LED_IS_NEOPIXEL
// RP2040-Zero / RP2040-Matrix onboard NeoPixel data pin.
#define NEOPIXEL_LED_PIN 16
// Color used for "on"/blink states. Kept dim since this LED is much brighter
// than a typical indicator LED.
#define NEOPIXEL_LED_R 16
#define NEOPIXEL_LED_G 0
#define NEOPIXEL_LED_B 0
#else
#ifdef LED_BUILTIN
#define STATUS_LED_PIN LED_BUILTIN
#else
#define STATUS_LED_PIN 25
#endif
#endif

// USB VID/PID. These use the pid.codes shared "test" PID (0x1209/0x0001),
// which is fine for personal/hobby use but should not be used if you plan to
// distribute this device to others; see https://pid.codes for how to get
// your own PID if you need one. Host-side tooling in this project does not
// rely on VID/PID to find the device (see the BOS descriptor/UUID based
// discovery in UsbFanInterface.cpp), so changing this is always safe.
#define USB_VID 0x1209
#define USB_PID 0x0001

#endif
