//
// USB-facing part of the PWM fan interface.
//
// Exposes a single vendor-specific interface with no endpoints at all: every
// register read/write goes over control transfers on endpoint 0, exactly as
// the original ATmega32U4/PluggableUSB firmware did. This keeps the register
// protocol (and the BOS descriptor / UUID used by host tools to find the
// device) identical to the original firmware, so usb_fan_config.py and the
// FanControl plugin need no protocol changes.
//
#ifndef USB_FAN_INTERFACE_H
#define USB_FAN_INTERFACE_H

#include <Adafruit_TinyUSB.h>

class UsbFanInterface : public Adafruit_USBD_Interface {
public:
    UsbFanInterface();

    // Registers the interface and sets device VID/PID/strings. Call once
    // from setup(), before the USB device enumerates.
    bool begin();

    // Handles every vendor-type control transfer for the whole device
    // (both device-recipient, for the MS OS 2.0 descriptor, and
    // interface-recipient, for our register protocol).
    bool handleControlTransfer(uint8_t rhport, uint8_t stage, tusb_control_request_t const* request);

    // from Adafruit_USBD_Interface
    virtual uint16_t getInterfaceDescriptor(uint8_t itfnum_deprecated, uint8_t* buf, uint16_t bufsize);

    // Returns this device's custom BOS descriptor (used by tud_descriptor_bos_cb).
    static const uint8_t* bosDescriptor();

private:
    uint8_t _itfnum;
};

extern UsbFanInterface TheUsbFanInterface;

#endif
