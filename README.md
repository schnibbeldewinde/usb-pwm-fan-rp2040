# usb-pwm-fan-rp2040

![firmware build](https://github.com/schnibbeldewinde/usb-pwm-fan-rp2040/actions/workflows/firmware_build.yml/badge.svg)
![plugin build](https://github.com/schnibbeldewinde/usb-pwm-fan-rp2040/actions/workflows/plugin_build.yml/badge.svg)

This is a fork of [sparky8512/usb-pwm-fan](https://github.com/sparky8512/usb-pwm-fan), rewritten to run on the Raspberry Pi RP2040 chip (e.g. the Raspberry Pi Pico or the Waveshare RP2040-Zero) instead of the original AVR ATmega32U4-based boards, and built and flashed entirely from the Arduino IDE.

This repository contains microcontroller firmware for a USB device that can set the speed of an attached fan. It does this by using the fan's PWM (Pulse Width Modulation) input, and can also read back its current rotational speed from its tachometer output. It is designed to work with standard PC case or CPU fans.

It also contains some software for using such a device.

## Rationale

This project came about because I had need of a PC cooling fan that could be controlled based on system-reported temperatures, but don't have a motherboard with spare fan headers. There are a few commercial products that can do this, but they are all targeted at high-end PC cooling solutions with multiple fan and RGB LED outputs, and are thus much larger and more expensive than what I was looking for.

Most microcontrollers have hardware PWM outputs these days, so it's not particularly difficult to drive a PC fan and hook it up to a USB device for cheap. I figured someone must have already done this, but if so, I couldn't find it. There are plenty of "PWM fan controller" projects out there, but most of those integrate the temperature feedback loop so they can run without being connected to a PC. In my case, the PC is what is providing the temperature data, so it needs to be the controller. Thus was born a "controllable PWM fan" project.

## Firmware

The [firmware](firmware) directory has the source code for the microcontroller firmware, as an Arduino sketch. See the README file in that directory for build/upload instructions.

### Features

The firmware currently supports the following features:
* Supports up to 3 independently controllable fans
* Set PWM output duty cycle (for fan speed) and period (for PWM frequency), both in units of 16MHz clock cycles
* Get fan rotational speed in RPM (revolutions per minute)
* Set LED state to on, off, blink, or alert mode; default is alert mode, which will blink if fan stall is detected, otherwise off
* Ability to save current fan and LED configurations so they are restored when the USB device is rebooted
* Initiate device reboot, either normal or into bootloader, via configuration register
* All registers accessible via either USB control endpoint or via USB serial port
* On Windows OS (8.1 or later), auto-install device with the WinUSB driver on first plug

### Supported microcontroller hardware

The firmware targets the Raspberry Pi [RP2040](https://www.raspberrypi.com/documentation/microcontrollers/rp2040.html) microcontroller, using the [earlephilhower Arduino core](https://github.com/earlephilhower/arduino-pico) so it can be built and flashed from the Arduino IDE. It should work on any RP2040 board, but is primarily written for and tested on the [Waveshare RP2040-Zero](https://www.waveshare.com/rp2040-zero.htm), a particularly small and cheap option. A plain [Raspberry Pi Pico](https://www.raspberrypi.com/products/raspberry-pi-pico/) works too, and other RP2040 boards should need at most a pin number change; see [firmware/UsbPwmFan/Config.h](firmware/UsbPwmFan/Config.h).

Unlike the ATmega32U4 boards the original project targeted, RP2040 boards run their GPIO pins at 3.3V logic level, not 5V. Most PWM PC fans work fine with a 3.3V PWM control signal (many PC motherboards drive fan PWM at 3.3V themselves), but if in doubt, check your specific fan's datasheet.

### Supported fans

For the speed to be controllable, the fan must have a PWM input line. The standard PC fans with PWM input have 4-pin connectors for plugging into a matching motherboard header, and also include the tach output, which is needed to read back the rotational speed. It should also have 4 separate wires coming out of the fan into the connector. It it only has 2 wires, then that's probably a power supply connector, not a fan header connector.

If a fan has a 3-pin connector, it won't have the PWM input, but does have tach output. The firmware will still work with such a fan, but it will always run at full speed, and the only thing you'll be able to do with the firmware is read its rotational speed.

Standard PC fans are designed to run with 12V power supply, so usually cannot be run directly from power provided by USB. These would require either an extra power supply (such as a wall wart) or a boost converter to step up from 5V USB power to 12V.

An alternative would be to use a 5V fan. 5V fans that have PWM input are much less common, but they do exist. For example, Noctua makes a 120mm model [NF-F12 5V PWM](https://noctua.at/en/products/fan/nf-f12-5v-pwm), as well as a number of 5V PWM fans with other sizes and max speeds. With a 5V PWM fan, the only components that need to be added to the microcontroller board are a single pull-up resistor and the header for connecting the fan.

In all cases, if you are using USB power, make sure you do not exceed the maximum current of the USB port, usually 500mA. If using a boost converter to step up to 12V, this limit is on the 5V current, which will be significantly higher than the 12V current supplied to the fan.

### Connecting the fan to the microcontroller board

The firmware supports up to three fan connections. Default pin assignments (see [firmware/UsbPwmFan/Config.h](firmware/UsbPwmFan/Config.h) to change them) use GPIO numbers, which are the same on every RP2040 board regardless of how its edge connector or header is labelled; look for the `GP<n>` labels printed on your board (or its pinout diagram) to find them.

The first PWM output is on `GP2`. This must be connected to the PWM input pin on the fan connector. This is the pin at the end of the connector outside the notches and fans usually have a blue wire going to this pin on the connector.

The first tachometer input is on `GP6`. This must be connected to the tachometer (sometimes labelled as "sense") output on the fan connector. This is the next pin down from the PWM input and fans usually have a green wire going to this pin on the connector, but it could also be yellow if the wire for power is red. Unlike the original AVR version of this firmware, no external pull-up resistor is needed here: the firmware enables the RP2040's internal pull-up on this pin in software.

Power and ground lines must also be connected to the fan:

If you are using USB (5V) to power the fan, most RP2040 boards have a `VBUS` pin exposing raw 5V straight from the USB connector; use that. If you are using 12V to power the fan, this will need to connect to your additional power supply or the output of a boost converter. Connect this to the power pin on the fan connector, which is the next pin down from the tachometer output pin and fans usually have a yellow or red wire going to this pin.

Finally, connect `GND` (Ground) from your microcontroller board to the ground pin on the fan connector. This is is the pin on the opposite end of the connector from the PWM input, will be inside the notches, and fans almost always have a black wire going to this pin on the connector.

If you have a second fan to connect, its PWM output is on `GP3`, and its tachometer input is on `GP7`. Otherwise, follow the above directions, including connecting power and ground.

If you have a third fan to connect, its PWM output is on `GP4`, and its tachometer input is on `GP8`. Otherwise, follow the above directions, including connecting power and ground.

Note that most boards will not have all these pins available for connection. It's OK to connect just the PWM output or just the tachometer input for a fan if that's all the functionality you need for that fan. It's also OK to skip the earlier fan connections if only the later ones have pins available.

**Be very careful** not to connect the wires wrong. PC motherboard fan headers are keyed to the notches on the connector in order to prevent plugging the fan in backwards or off center. If you are using a bare 4-pin header to connect the fan you won't have that protection. Connecting the fan wrong can easily fry the fan, and if using 12V can also fry your microcontroller board or even the USB port on your PC. If in doubt, do a web search for "4-pin fan header pinout" and look for pictures that show how the fan notches line up with the wires for PWM, tach, power, and ground.

### Uploading the firmware

Firmware is built and flashed directly from the Arduino IDE; there are no pre-built firmware files. RP2040 boards have a built-in USB bootloader (no separate bootloader chip or driver needed): holding the **BOOTSEL** button while plugging the board in makes it show up as a `RPI-RP2` USB mass storage drive, and the Arduino IDE's upload uses that automatically. See [firmware/README.md](firmware/README.md) for full build/upload instructions.

If your board is already running firmware from this project, you can instead use the `upload` command of the `usb_fan_config.py` tool, which will ask the device to reboot into the bootloader over USB for you. See details for that tool below.

## Tools

The [util](util) directory has some [Python](https://www.python.org/) scripts that can be used to interact with USB devices running this project's firmware.

### Installation

 To install their prerequisites, in that directory, you can run:
```shell script
python -m pip -r requirements.txt
```
This should work on most platforms, but if you have a more exotic setup, you may need to skip the `libusb-package` package and install [`pyusb`](https://github.com/pyusb/pyusb) by hand, including whatever backend is appropriate for your system.

To run as non-root user on Linux, you will probably also have to open up device permissions, see the [pyusb FAQ](https://github.com/pyusb/pyusb/blob/master/docs/faq.rst#how-to-practically-deal-with-permission-issues-on-linux) for more info.

### usb_fan_config.py

`usb_fan_config.py` can perform most operations that are available in the USB device firmware, including setting fan speed, getting tachometer reading, and various configuration settings. For usage details, you can run:
```shell script
python usb_fan_config.py --help
```

### rp2040_upload.py

`rp2040_upload.py` can be used to upload a `.uf2` firmware file to an RP2040 board's built-in USB bootloader (the `RPI-RP2` mass storage drive). It's mostly just a wrapper around copying the file onto that drive once it shows up.

There are 2 main operating modes for this script:
1) If you already have firmware from this project running on your development board, invoke it by running `usb_fan_config.py` with the `upload` command. This will ask the device to reboot into the bootloader over USB for you.
2) Otherwise, hold down the **BOOTSEL** button while plugging the board in (or while tapping its reset button, if already plugged in), and run this script directly with the `--manual-reboot` option.

For full usage details, you can run:
```shell script
python rp2040_upload.py --help
```

### safe_removal_config.py

`safe_removal_config.py` is a Windows-specific device installation helper that can be used to remove a USB Fan device from the list of USB devices in the "Safely Remove Hardware" menu (the tray icon that looks like a USB plug).

While USB Fan devices should be usable without any special driver installation, at least on Linux or Windows, the WinUSB driver that Windows auto-configures for it will always put devices in that menu. This tool can be used to override that behavior.

For full usage details, you can run:
```shell script
python safe_removal_config.py --help
```

## FanControl plugin

The [plugin](plugin) directory has the source code for a plugin to Rémi Mercier's [Fan Control](https://getfancontrol.com/) program that will allow it to access fans connected to USB devices running this project's firmware. Note that this is a Windows-only application.

This plugin currently only supports the first fan (the one connected on `GP2` and `GP6`) per USB device. It talks to the device purely via the USB vendor control protocol described above and does not care what microcontroller the device runs on, so it works unchanged with this RP2040 firmware.

### Installation

Build the plugin from source (see [plugin](plugin)), or check this repository's [Releases](https://github.com/schnibbeldewinde/usb-pwm-fan-rp2040/releases) section for a binary build.

To install the plugin, place the file `FanControl.UsbFanPlugin.dll` into the `Plugins` directory of your FanControl installation. If it doesn't detect your USB device, there may be useful messages in Fan Control log file, which is located in the FanControl installation directory.

## Porting notes (AVR → RP2040)

This section documents what changed (and what deliberately didn't) when
porting from the original ATmega32U4 firmware, for anyone maintaining or
reviewing this fork.

### What changed

* **USB stack**: AVR's `PluggableUSB`/`USBCore` (Arduino AVR core) →
  [Adafruit TinyUSB](https://github.com/adafruit/Adafruit_TinyUSB_Arduino),
  selected via Tools > USB Stack in the Arduino IDE. The device's vendor
  interface is a hand-built descriptor with **no endpoints** (same as the
  original — everything goes over control transfers on endpoint 0), wired up
  via `Adafruit_USBD_Interface::getInterfaceDescriptor()` and a
  `tud_vendor_control_xfer_cb()` callback. See
  [firmware/UsbPwmFan/UsbFanInterface.cpp](firmware/UsbPwmFan/UsbFanInterface.cpp).
* **PWM output**: AVR Timer1 (16-bit, `ICR1`/`OCR1A/B/C`, manual
  `COM1x`-bit twiddling deferred to the next PWM period via an ISR) → RP2040
  hardware PWM slices (`hardware/pwm.h`). The RP2040's PWM clock divider is
  set at startup so the PWM counter always ticks at exactly 16MHz, regardless
  of the chip's actual system clock — this means `REGISTER_PWM_PERIOD` and
  the duty registers keep the exact same units as the AVR firmware, and
  `usb_fan_config.py`'s frequency math needed no changes. Each RP2040 PWM
  slice's "wrap" (period) is shared by its 2 channels, which conveniently
  matches the original design already sharing one period across all 3 fans.
* **Tachometer input**: AVR `INT0`/`INT1` (external interrupts) + `PCINT0`
  (pin-change interrupt, with a manual current-level check to emulate an
  edge-select it doesn't have) → plain RP2040 GPIO interrupts
  (`attachInterrupt(pin, isr, RISING)`) for all three fans uniformly; RP2040
  doesn't have AVR's distinction between "external interrupt" pins and
  "pin-change interrupt" pins, so this is simpler on the new platform.
* **Persistent config storage**: AVR's built-in EEPROM (`avr/eeprom.h`) →
  arduino-pico's flash-backed `EEPROM.h` emulation. The config struct and its
  CRC-based validity check work the same way, just with a from-scratch CRC-8
  implementation (`avr-libc`'s `_crc8_ccitt_update` isn't available outside
  AVR) and a simpler "stored CRC must equal recomputed CRC" check instead of
  the original's CRC residue-is-zero trick (equivalent in effect, just
  doesn't depend on a CRC-variant-specific property holding).
* **Reboot / bootloader entry**: AVR's approach (write a "magic key" to a
  fixed RAM location, arm a 15ms watchdog, spin with interrupts disabled so
  the Caterina bootloader sees the key on its next boot) → RP2040's
  `watchdog_reboot()` for a normal reboot and `reset_usb_boot()`
  (`pico/bootrom.h`) for the bootloader — RP2040 has a ROM bootloader built
  into the chip itself, so there's no key-passing trick needed; asking for
  the bootloader just works immediately.
* **Firmware upload tooling**: AVR's `atmega32u4_upload.py` (wraps AVRDUDE
  talking to a Caterina bootloader's serial port) → new
  [util/rp2040_upload.py](util/rp2040_upload.py) (just copies a `.uf2` file
  onto the `RPI-RP2` USB mass-storage drive RP2040's ROM bootloader exposes —
  no external tool dependency at all). `usb_fan_config.py`'s `upload`
  subcommand was repointed at it; its own register-based "ask the device to
  reboot into its bootloader" mechanism (`REGISTER_RESET_CONTROL` = 3) didn't
  need to change.
* **Serial number**: AVR's boot signature bytes, bit-packed into 20
  base-32-ish characters → the RP2040's 64-bit unique flash ID
  (`pico_get_unique_board_id()`), formatted as 16 uppercase hex characters.
  `usb_fan_config.py`'s `read_register` buffer length for this register was
  updated accordingly (serial number is read only once and cached; the same
  string is also used as the standard USB `iSerialNumber` descriptor, exactly
  as on the original firmware).
* **Build system**: PlatformIO (`platformio.ini`, AVR `atmelavr` platform) →
  plain Arduino IDE sketch (per explicit request, to keep the Arduino IDE as
  the primary dev environment) plus `arduino-cli` for CI.

### What stayed identical on purpose

So that none of the host-side tooling needed protocol-level changes:
* All register numbers and their read/write semantics (see
  [firmware/README.md](firmware/README.md#register-protocol)).
* The exact BOS descriptor bytes, including the custom UUID
  `1AD9F93B-494C-4DDA-A1E5-2E2BAB181052` that `usb_fan_config.py` and the
  FanControl plugin use to find the device — this is architecture/VID/PID
  independent, so it carried over as a byte-for-byte copy.
* The MS OS 2.0 descriptor set (for Windows WinUSB auto-install) — also a
  byte-for-byte copy.
* The USB-serial text protocol syntax (`R<reg>`/`W<reg>,<value>`).
* The [FanControl plugin](plugin) (C#) and
  [safe_removal_config.py](util/safe_removal_config.py) — both talk to the
  device only via WinUSB + the BOS UUID above, with no AVR- or
  microcontroller-specific assumptions, so neither needed any changes at all.

### Caveats / what to check if something misbehaves

* This port has been **compiled and verified warning-free** for both the
  Waveshare RP2040-Zero and generic RP2040 boards, but has **not been tested
  on real hardware** (no board or fan was available while porting). See
  [firmware/README.md](firmware/README.md#status) for what a first bring-up
  should check.
* One real bug was found and fixed during review: the register-number-to-
  fan-index formula (`(reg >> 4) - 1`) is correct, but an earlier version of
  it (`(reg >> 4) & 0x3`) would have read/written the wrong fan's state and,
  for fan 3 (register `0x30`/`0x32`), indexed one past the end of the
  3-element config array. If you ever touch that formula again, double check
  it against `0x10→0`, `0x20→1`, `0x30→2`.
* The Adafruit TinyUSB control-transfer wiring was modeled directly on a
  real, working example from the Adafruit_TinyUSB_Arduino repository (its
  `examples/Vendor/i2c_tiny_usb_adapter`), not written from scratch, to avoid
  guessing at undocumented behavior — but it's still worth re-checking against
  that example if a future TinyUSB library update changes behavior.

## Project TODO list

Things that may happen at some point of the future, but for which no work is currently planned:
* **Verify the RP2040 port on real hardware** (board, fan, scope/logic analyzer) — see [Status](firmware/README.md#status); this is the most important thing left to do
* Better documentation... *much* better documentation
* ~~Python script for configuration and status~~
* ~~Python script for firmware upload~~
* ~~Workflow actions for builds~~
* ~~Port firmware to RP2040~~
* Firmware features
  * ~~Extend for multiple fans~~
  * ~~Save default configuration to EEPROM, restore on boot~~
  * Allow software configuration of which GPIO to use for LED/PWM/tach pins, instead of needing to edit and rebuild Config.h
  * Allow change serial number via software configuration
  * Allow disable serial port interface via software configuration
  * Use RP2040's onboard temperature sensor and report it via a register
* FanControl plugin features
  * ~~Handle hot unplug/replug better~~
  * Handle multiple fans per USB device
