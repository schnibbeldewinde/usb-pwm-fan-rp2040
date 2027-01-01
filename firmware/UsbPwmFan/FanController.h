//
// Fan PWM output / tachometer input / persisted configuration.
//
// This is the hardware-facing part of the device: it owns the RP2040 PWM
// slices driving the fans, the GPIO interrupts reading back the tachometers,
// and the flash-backed (EEPROM emulation) persisted configuration. It is
// deliberately independent of USB so it can be driven identically from the
// USB vendor control interface (UsbFanInterface) and the USB-serial text
// command interface (UsbPwmFan.ino).
//
#ifndef FAN_CONTROLLER_H
#define FAN_CONTROLLER_H

#include <Arduino.h>

#include "Config.h"

#define LED_MODE_AUTO 0
#define LED_MODE_ON 1
#define LED_MODE_OFF 2
#define LED_MODE_BLINK 3
#define LED_MODE_MAX LED_MODE_BLINK

// Register numbers. These match the original ATmega32U4 firmware's protocol
// so existing host-side tooling keeps working unchanged.
#define REGISTER_VERSION 0x00
#define REGISTER_PWM_DUTY1 0x10
#define REGISTER_PWM_PERIOD 0x11
#define REGISTER_TACHOMETER1 0x12
#define REGISTER_PWM_DUTY2 0x20
#define REGISTER_TACHOMETER2 0x22
#define REGISTER_PWM_DUTY3 0x30
#define REGISTER_TACHOMETER3 0x32
#define REGISTER_RESET_CONTROL 0xf0
#define REGISTER_LED_CONTROL 0xf1
#define REGISTER_CONFIG_CONTROL 0xf2
#define REGISTER_SERIAL_NUMBER 0xf8

#define SERIAL_NUMBER_LEN 16 // hex digits of the RP2040 64-bit unique board id

class FanController {
public:
    FanController();

    // Loads persisted config (or defaults), and programs the PWM hardware
    // and tachometer interrupts accordingly. Also called to reset to
    // defaults without rebooting (REGISTER_RESET_CONTROL value 1).
    void begin();

    // Returns a pointer to the register's response data and sets *len to its
    // length in bytes, or returns nullptr if reg is not a valid read
    // register. The returned pointer remains valid at least until the next
    // call into this class.
    const void* readRegister(uint8_t reg, uint16_t* len);

    // Returns true if reg is a valid write register (even if value itself
    // ends up being ignored).
    bool writeRegister(uint8_t reg, uint16_t value);

    uint8_t ledMode() const { return _config.led_mode; }

    // True if any currently-running fan has not produced a tachometer pulse
    // recently enough.
    bool checkStall();

    const char* serialNumber();

private:
    struct ConfigData {
        uint8_t struct_rev; // bump by 1 for each rev; 0 and 0xff reserved as blanked/unprogrammed
        uint8_t led_mode;
        uint16_t pwm_period;
        uint16_t pwm_duty[NUM_FANS];
        uint8_t crc; // keep last
    } __attribute__((packed));

    struct PulseData {
        uint8_t index;
        unsigned long times[16];
        volatile unsigned long delta;
    };

    static void isr0();
    static void isr1();
    static void isr2();
    void pulseInterrupt(int ifan);

    void applyPeriod(uint16_t period);
    void applyDuty(int ifan, uint16_t value);
    uint16_t rpmFor(int ifan);

    void loadConfig();
    void saveConfig();
    static uint8_t crcBytes(const uint8_t* bytes, uint8_t n);

    static const uint8_t _fanPwmPin[NUM_FANS];
    static const uint8_t _fanTachPin[NUM_FANS];

    ConfigData _config;
    PulseData _pulse[NUM_FANS];
    char _serial[SERIAL_NUMBER_LEN + 1];
    uint16_t _respBuf;

    static FanController* _instance; // for static ISR trampolines
};

extern FanController TheFanController;

#endif
