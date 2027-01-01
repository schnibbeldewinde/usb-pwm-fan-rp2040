#include "FanController.h"

#include <EEPROM.h>
#include <hardware/clocks.h>
#include <hardware/gpio.h>
#include <hardware/pwm.h>
#include <hardware/watchdog.h>
#include <pico/bootrom.h>
#include <pico/unique_id.h>

#define NUM_PULSE_TIMES 16
#define CONFIG_STRUCT_REV 1
#define EEPROM_SIZE 64

// All three fans share one global PWM period, so their PWM counters are
// always clocked at exactly 16MHz, regardless of the RP2040's actual system
// clock speed. This keeps REGISTER_PWM_PERIOD/REGISTER_PWM_DUTYn using the
// exact same units (16MHz clock cycles) as the original ATmega32U4 firmware,
// so host-side tooling needs no changes to its frequency math.
#define PWM_TICK_HZ 16000000.0f

const uint8_t FanController::_fanPwmPin[NUM_FANS] = { FAN1_PWM_PIN, FAN2_PWM_PIN, FAN3_PWM_PIN };
const uint8_t FanController::_fanTachPin[NUM_FANS] = { FAN1_TACH_PIN, FAN2_TACH_PIN, FAN3_TACH_PIN };

FanController* FanController::_instance = nullptr;

FanController::FanController()
{
    _instance = this;
    memset(&_pulse, 0, sizeof(_pulse));
    _serial[0] = 0;
}

uint8_t FanController::crcBytes(const uint8_t* bytes, uint8_t n)
{
    // Simple CRC-8-CCITT, matching the polynomial used by the original
    // firmware's avr-libc _crc8_ccitt_update, re-implemented here since
    // that header isn't available outside AVR.
    uint8_t crc = 0xff;
    while (n--) {
        crc ^= *bytes++;
        for (uint8_t i = 0; i < 8; i++) {
            crc = (crc & 0x80) ? (crc << 1) ^ 0x07 : (crc << 1);
        }
    }
    return crc;
}

void FanController::loadConfig()
{
    EEPROM.begin(EEPROM_SIZE);
    EEPROM.get(0, _config);
    uint8_t expected_crc = crcBytes((uint8_t*)&_config, sizeof(_config) - 1);
    if (_config.struct_rev != CONFIG_STRUCT_REV || _config.crc != expected_crc) {
        _config.struct_rev = CONFIG_STRUCT_REV;
        _config.led_mode = LED_MODE_AUTO;
        _config.pwm_period = 640; // 640 cycles at 16MHz = 25KHz
        for (int i = 0; i < NUM_FANS; i++) {
            _config.pwm_duty[i] = 0;
        }
        _config.crc = 0;
    }
}

void FanController::saveConfig()
{
    _config.crc = crcBytes((uint8_t*)&_config, sizeof(_config) - 1);
    EEPROM.put(0, _config);
    EEPROM.commit();
}

void FanController::begin()
{
    loadConfig();

    float divider = (float)clock_get_hz(clk_sys) / PWM_TICK_HZ;
    uint8_t slices_done = 0;
    for (int i = 0; i < NUM_FANS; i++) {
        gpio_set_function(_fanPwmPin[i], GPIO_FUNC_PWM);
        uint slice = pwm_gpio_to_slice_num(_fanPwmPin[i]);
        if (!(slices_done & (1 << slice))) {
            slices_done |= (1 << slice);
            pwm_set_clkdiv(slice, divider);
            pwm_set_enabled(slice, true);
        }
    }

    applyPeriod(_config.pwm_period);
    for (int i = 0; i < NUM_FANS; i++) {
        applyDuty(i, _config.pwm_duty[i]);
    }

    pinMode(_fanTachPin[0], INPUT_PULLUP);
    pinMode(_fanTachPin[1], INPUT_PULLUP);
    pinMode(_fanTachPin[2], INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(_fanTachPin[0]), isr0, RISING);
    attachInterrupt(digitalPinToInterrupt(_fanTachPin[1]), isr1, RISING);
    attachInterrupt(digitalPinToInterrupt(_fanTachPin[2]), isr2, RISING);
}

void FanController::applyPeriod(uint16_t period)
{
    uint8_t slices_done = 0;
    for (int i = 0; i < NUM_FANS; i++) {
        uint slice = pwm_gpio_to_slice_num(_fanPwmPin[i]);
        if (slices_done & (1 << slice)) {
            continue;
        }
        slices_done |= (1 << slice);
        pwm_set_wrap(slice, period - 1);
        pwm_set_counter(slice, 0);
    }
}

void FanController::applyDuty(int ifan, uint16_t value)
{
    uint slice = pwm_gpio_to_slice_num(_fanPwmPin[ifan]);
    uint chan = pwm_gpio_to_channel(_fanPwmPin[ifan]);
    bool was_running = _config.pwm_duty[ifan] != 0;
    pwm_set_chan_level(slice, chan, value);
    if (value && !was_running) {
        // Fan was not running before; prime stall detection so we don't
        // immediately report a stall before the tachometer has had a
        // chance to start producing pulses.
        noInterrupts();
        _pulse[ifan].times[_pulse[ifan].index] = micros();
        interrupts();
    }
}

void FanController::pulseInterrupt(int ifan)
{
    PulseData* pdata = &_pulse[ifan];
    uint8_t i = (pdata->index + 1) % NUM_PULSE_TIMES;
    pdata->index = i;
    unsigned long old_time = pdata->times[i];
    unsigned long new_time = micros();
    pdata->times[i] = new_time;
    pdata->delta = new_time - old_time;
}

void FanController::isr0() { _instance->pulseInterrupt(0); }
void FanController::isr1() { _instance->pulseInterrupt(1); }
void FanController::isr2() { _instance->pulseInterrupt(2); }

uint16_t FanController::rpmFor(int ifan)
{
    PulseData* pdata = &_pulse[ifan];
    noInterrupts();
    unsigned long delta = pdata->delta;
    unsigned long check_time = pdata->times[pdata->index];
    interrupts();

    if (delta == 0 || micros() - check_time > 1000000UL) {
        // No pulse in over a second, assume stalled (or not running).
        return 0;
    }
    // 2 pulses per revolution, as is standard for PC fan tachometers.
    unsigned long rpm = 60000000UL * (NUM_PULSE_TIMES / 2) / delta;
    return rpm > 0xffff ? 0xffff : (uint16_t)rpm;
}

bool FanController::checkStall()
{
    bool stalled = false;
    for (int i = 0; i < NUM_FANS; i++) {
        if (_config.pwm_duty[i] == 0) {
            continue;
        }
        noInterrupts();
        unsigned long delta = _pulse[i].delta;
        unsigned long check_time = _pulse[i].times[_pulse[i].index];
        interrupts();
        if (delta == 0 || micros() - check_time > 500000UL) {
            stalled = true;
        }
    }
    return stalled;
}

const char* FanController::serialNumber()
{
    if (_serial[0] == 0) {
        pico_unique_board_id_t id;
        pico_get_unique_board_id(&id);
        static const char hex[] = "0123456789ABCDEF";
        for (int i = 0; i < SERIAL_NUMBER_LEN / 2; i++) {
            _serial[i * 2] = hex[id.id[i] >> 4];
            _serial[i * 2 + 1] = hex[id.id[i] & 0xf];
        }
        _serial[SERIAL_NUMBER_LEN] = 0;
    }
    return _serial;
}

const void* FanController::readRegister(uint8_t reg, uint16_t* len)
{
    if (reg == REGISTER_VERSION) {
        *len = 2;
        _respBuf = 0x0100; // byte order in memory: minor=0x00, major=0x01
        return &_respBuf;
    } else if (reg == REGISTER_PWM_DUTY1 || reg == REGISTER_PWM_DUTY2 || reg == REGISTER_PWM_DUTY3) {
        int ifan = (reg >> 4) - 1;
        *len = 2;
        _respBuf = _config.pwm_duty[ifan];
        return &_respBuf;
    } else if (reg == REGISTER_PWM_PERIOD) {
        *len = 2;
        _respBuf = _config.pwm_period;
        return &_respBuf;
    } else if (reg == REGISTER_TACHOMETER1 || reg == REGISTER_TACHOMETER2 || reg == REGISTER_TACHOMETER3) {
        int ifan = (reg >> 4) - 1;
        *len = 2;
        _respBuf = rpmFor(ifan);
        return &_respBuf;
    } else if (reg == REGISTER_LED_CONTROL) {
        *len = 2;
        _respBuf = _config.led_mode;
        return &_respBuf;
    } else if (reg == REGISTER_SERIAL_NUMBER) {
        *len = SERIAL_NUMBER_LEN;
        return serialNumber();
    }
    return nullptr;
}

bool FanController::writeRegister(uint8_t reg, uint16_t value)
{
    if (reg == REGISTER_PWM_DUTY1 || reg == REGISTER_PWM_DUTY2 || reg == REGISTER_PWM_DUTY3) {
        int ifan = (reg >> 4) - 1;
        applyDuty(ifan, value);
        _config.pwm_duty[ifan] = value;
        return true;
    } else if (reg == REGISTER_PWM_PERIOD) {
        applyPeriod(value);
        _config.pwm_period = value;
        return true;
    } else if (reg == REGISTER_RESET_CONTROL) {
        if (value == 1) {
            // Reset configuration to default (the persisted one, or factory
            // default if none was ever saved).
            begin();
            return true;
        } else if (value == 2) {
            // Regular reboot.
        } else if (value == 3) {
            // Reboot into the USB (BOOTSEL) bootloader.
            reset_usb_boot(0, 0);
            // Never returns.
        } else if (value == 4) {
            // Reset persisted config to factory default, then regular reboot.
            uint8_t blank = 0xff;
            EEPROM.put(0, blank);
            EEPROM.commit();
        } else if (value == 255) {
            // Watchdog test: stop feeding the watchdog and hang so it fires.
            while (true) {
                tight_loop_contents();
            }
        } else {
            // Silently ignore any other value.
            return true;
        }
        watchdog_reboot(0, 0, 10);
        while (true) {
            tight_loop_contents();
        }
        // Never returns.
    } else if (reg == REGISTER_LED_CONTROL) {
        if (value <= LED_MODE_MAX) {
            _config.led_mode = (uint8_t)value;
        }
        return true;
    } else if (reg == REGISTER_CONFIG_CONTROL) {
        if (value == 1) {
            saveConfig();
        }
        // all other values are currently reserved
        return true;
    }
    return false;
}

FanController TheFanController;
