# usb-pwm-fan-rp2040 firmware

This directory contains the source code for the USB device firmware, as an
Arduino sketch: [UsbPwmFan](UsbPwmFan). Open `UsbPwmFan/UsbPwmFan.ino`
directly in the Arduino IDE.

## One-time Arduino IDE setup

1. Install the **Raspberry Pi Pico/RP2040** board package by Earle F.
   Philhower, III:
   * In the Arduino IDE, go to File > Preferences, and add this URL to
     "Additional boards manager URLs":
     `https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json`
   * Then open Tools > Board > Boards Manager, search for "Raspberry Pi Pico",
     and install it.
2. Install two libraries via Tools > Manage Libraries:
   * **Adafruit TinyUSB Library** (provides the USB stack this firmware's
     custom vendor interface is built on)
   * **Adafruit NeoPixel** (only needed if your board has a WS2812 status LED
     instead of a plain one; see [Config.h](UsbPwmFan/Config.h))
3. Open `firmware/UsbPwmFan/UsbPwmFan.ino`.
4. Under Tools > Board, select:
   * **"Waveshare RP2040-Zero"**, if that's your board (this is the primary
     board this firmware is written for: small, cheap, and popular), or
   * **"Generic RP2040"** for a Raspberry Pi Pico or other RP2040 board. You
     will then likely need to adjust the pin and LED settings in
     [Config.h](UsbPwmFan/Config.h) to match your specific board.
5. Under Tools > USB Stack, select **"Adafruit TinyUSB"**. This is required;
   the default "Pico SDK" USB stack does not support the custom descriptors
   this firmware needs.

### Tested with

This exact combination has been used to build and verify this firmware
compiles cleanly (`arduino-cli compile --warnings all`) for both
`rp2040:rp2040:waveshare_rp2040_zero` and `rp2040:rp2040:generic`:

| Component | Version |
| --- | --- |
| `rp2040:rp2040` board package (earlephilhower) | 4.5.2 |
| Adafruit TinyUSB Library | 3.8.3 |
| Adafruit NeoPixel | 1.16.0 |

Newer versions will very likely work too; these are just what was actually
tested. Compiling is not the same as running on real hardware, though — see
[Status](#status) below.

## Status

This RP2040 port has been **compiled and verified error/warning-free**, but
has **not yet been tested on real hardware** (no actual fan, RP2040 board, or
logic analyzer was available while porting it). Treat it as a solid starting
point that still needs a first real bring-up: flash it, check the USB device
enumerates and is found by `usb_fan_config.py list`, then verify PWM output
and tachometer readback with a scope/logic analyzer or an actual fan before
trusting it with hardware you care about. See
[../README.md](../README.md#porting-notes-avr--rp2040) for the reasoning
behind the design choices, which is the first place to look if something
doesn't behave as expected.

## Configuration

All pin assignments, the choice between a plain LED and a WS2812 status LED,
and the USB VID/PID are in [UsbPwmFan/Config.h](UsbPwmFan/Config.h), with
comments explaining each. The actual fan control logic is in
[FanController.cpp](UsbPwmFan/FanController.cpp), and the USB vendor
interface implementation is in
[UsbFanInterface.cpp](UsbPwmFan/UsbFanInterface.cpp).

## Uploading

The easiest way is to click the Arduino IDE's Upload button; it will handle
putting the board in bootloader mode for you via the serial port it normally
uses (as long as it's already running a UF2-bootloader-compatible sketch,
which any previous version of this firmware is).

If the board isn't running anything yet, or the IDE can't find it, hold down
the **BOOTSEL** button while plugging the board in (or while tapping its
reset button, if it's already plugged in). It will show up as a USB mass
storage drive named `RPI-RP2`; the Arduino IDE's upload will still work at
that point, or you can manually copy a `.uf2` file (Sketch > Export Compiled
Binary, then find it under `UsbPwmFan/build/.../UsbPwmFan.ino.uf2`) onto that
drive.

Once the device is running this firmware, you can also use the
[usb_fan_config.py](../util/usb_fan_config.py) tool's `upload` command,
which will ask the device to reboot into the bootloader for you over USB
before copying the `.uf2` file; see that tool's `--help` for details.

## Register protocol

Host tools talk to the device either via USB control transfers (vendor
request, `bRequest` = register number, `wValue` = value to write, no data
stage; for reads, the response comes back as the control transfer's data
stage) directed at the fan interface, or via the same register numbers over
the USB-serial text protocol (`R<reg>`/`W<reg>,<value>`, newline-terminated,
decimal or `0x`-prefixed hex). Both are implemented in
[FanController.cpp](UsbPwmFan/FanController.cpp); this table is the
authoritative list (`FanController.h` has the same numbers as `#define`s):

| Register | R/W | Size | Meaning |
| --- | --- | --- | --- |
| `0x00` | R | 2 bytes | Interface version (minor, major); informational only, not used by host tooling's version check (that uses the BOS descriptor capability data instead) |
| `0x10` | RW | 2 bytes | Fan 1 PWM duty, in PWM clock cycles (0 = off) |
| `0x11` | RW | 2 bytes | PWM period, in PWM clock cycles (shared by all 3 fans); the PWM clock always runs at 16MHz, so e.g. 640 = 25kHz |
| `0x12` | R | 2 bytes | Fan 1 tachometer reading, in RPM (0 if stalled or not spinning) |
| `0x20` | RW | 2 bytes | Fan 2 PWM duty |
| `0x22` | R | 2 bytes | Fan 2 tachometer reading |
| `0x30` | RW | 2 bytes | Fan 3 PWM duty |
| `0x32` | R | 2 bytes | Fan 3 tachometer reading |
| `0xf0` | W | 2 bytes | Reset control: 1 = reload config (saved, or factory default), 2 = reboot, 3 = reboot into the USB bootloader, 4 = erase saved config then reboot, 255 = watchdog test (stop feeding the watchdog and hang) |
| `0xf1` | RW | 2 bytes | LED mode: 0 = auto (blink on stall, else off), 1 = on, 2 = off, 3 = blink |
| `0xf2` | W | 2 bytes | Config control: 1 = save current PWM/LED config to flash as the power-on default |
| `0xf8` | R | 16 bytes | Serial number, as 16 uppercase hex ASCII characters (the RP2040's 64-bit unique flash ID); also used as the USB device's `iSerialNumber` string |

This is unchanged from the original ATmega32U4 firmware except for two
things, both already accounted for in `usb_fan_config.py`: the serial number
is now 16 hex characters instead of 20 base-32-ish characters (a simpler
encoding of a different underlying ID; RP2040 has no ATmega-style "signature
bytes" to read), and the PWM clock is synthesized to exactly 16MHz via the
RP2040 PWM hardware's clock divider (see the comment in
[FanController.cpp](UsbPwmFan/FanController.cpp)) rather than being the
microcontroller's native clock, specifically so register `0x11`'s units
didn't need to change.

## Troubleshooting

* **Compile error about `tud_vendor_control_xfer_cb` or missing
  `Adafruit_TinyUSB.h`**: you don't have the "Adafruit TinyUSB Library"
  installed, or didn't select it under Tools > USB Stack (see setup above).
* **Compile error about `NeoPixel` or `Adafruit_NeoPixel.h`**: install the
  "Adafruit NeoPixel" library, or set `STATUS_LED_IS_NEOPIXEL` to `0` in
  [Config.h](UsbPwmFan/Config.h) if your board has a plain LED instead.
* **"Mehrere Bibliotheken wurden für..."/"Multiple libraries found for
  Adafruit_TinyUSB.h"**: harmless. The board package bundles its own copy of
  the library; arduino-cli/the IDE will prefer the one you installed via the
  Library Manager, which is what you want.
* **Device doesn't show up / `usb_fan_config.py list` finds nothing**: double
  check Tools > USB Stack is "Adafruit TinyUSB" (not "Pico SDK", which is the
  default) — the sketch will still compile either way, but the custom vendor
  interface and BOS descriptor this firmware needs are only available in
  that mode.
* **Upload seems to hang / device not found by the IDE**: hold BOOTSEL while
  plugging the board in to force it into the bootloader manually (see
  [Uploading](#uploading) above).

## Command-line build (arduino-cli)

This is what the project's CI workflow uses, and is useful if you want to
build from a script instead of the IDE:

```shell script
arduino-cli compile --fqbn rp2040:rp2040:waveshare_rp2040_zero:usbstack=tinyusb firmware/UsbPwmFan
```

(substitute `rp2040:rp2040:generic` for a different/generic board).
