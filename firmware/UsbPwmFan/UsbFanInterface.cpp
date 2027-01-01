#include "UsbFanInterface.h"
#include "Config.h"
#include "FanController.h"

// MS OS 2.0 "get descriptor set" sub-request, as specified in the BOS
// descriptor's vendor code field below.
#define MS_OS_20_VENDOR_CODE 0x02

//
// USB Binary Device Object Store (BOS) descriptor.
//
// This includes 2 platform device capability descriptors: one that points to
// the Microsoft OS descriptor set below, and one that uniquely identifies
// this device as having the PWM fan register interface implemented by this
// firmware (this is how usb_fan_config.py and the FanControl plugin find the
// device, independent of VID/PID or which microcontroller it runs on).
//
// These are the exact same bytes as the original ATmega32U4 firmware used
// (USB descriptors are architecture-independent), so existing host tooling
// keeps working unchanged.
//
static const uint8_t BOS_DESCRIPTOR[] = {
    0x05, 0x0f, 0x38, 0x00, 0x02, 0x1c, 0x10, 0x05,
    0x00, 0xdf, 0x60, 0xdd, 0xd8, 0x89, 0x45, 0xc7,
    0x4c, 0x9c, 0xd2, 0x65, 0x9d, 0x9e, 0x64, 0x8a,
    0x9f, 0x00, 0x00, 0x03, 0x06, 0xb2, 0x00, 0x02,
    0x00, 0x17, 0x10, 0x05, 0x00, 0x3b, 0xf9, 0xd9,
    0x1a, 0x4c, 0x49, 0xda, 0x4d, 0xa1, 0xe5, 0x2e,
    0x2b, 0xab, 0x18, 0x10, 0x52, 0x00, 0x01, 0x02
};

//
// Magic Microsoft Goo (TM)
//
// Along with part of the BOS descriptor above, this allows Windows OS (8.1
// and later) to detect this device as needing the WinUSB driver installed,
// which it will do automatically when first plugged in. It also assigns a
// device interface GUID, needed for user applications to enumerate it.
//
static const uint8_t MS_OS_20_DESCRIPTORS[] = {
    0x0a, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0x06,
    0xb2, 0x00, 0x08, 0x00, 0x01, 0x00, 0x00, 0x00,
    0xa8, 0x00, 0x08, 0x00, 0x02, 0x00, 0x02, 0x00,
    0xa0, 0x00, 0x14, 0x00, 0x03, 0x00, 0x57, 0x49,
    0x4e, 0x55, 0x53, 0x42, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x84, 0x00,
    0x04, 0x00, 0x07, 0x00, 0x2a, 0x00, 0x44, 0x00,
    0x65, 0x00, 0x76, 0x00, 0x69, 0x00, 0x63, 0x00,
    0x65, 0x00, 0x49, 0x00, 0x6e, 0x00, 0x74, 0x00,
    0x65, 0x00, 0x72, 0x00, 0x66, 0x00, 0x61, 0x00,
    0x63, 0x00, 0x65, 0x00, 0x47, 0x00, 0x55, 0x00,
    0x49, 0x00, 0x44, 0x00, 0x73, 0x00, 0x00, 0x00,
    0x50, 0x00, 0x7b, 0x00, 0x31, 0x00, 0x41, 0x00,
    0x44, 0x00, 0x39, 0x00, 0x46, 0x00, 0x39, 0x00,
    0x33, 0x00, 0x42, 0x00, 0x2d, 0x00, 0x34, 0x00,
    0x39, 0x00, 0x34, 0x00, 0x43, 0x00, 0x2d, 0x00,
    0x34, 0x00, 0x44, 0x00, 0x44, 0x00, 0x41, 0x00,
    0x2d, 0x00, 0x41, 0x00, 0x31, 0x00, 0x45, 0x00,
    0x35, 0x00, 0x2d, 0x00, 0x32, 0x00, 0x45, 0x00,
    0x32, 0x00, 0x42, 0x00, 0x41, 0x00, 0x42, 0x00,
    0x31, 0x00, 0x38, 0x00, 0x31, 0x00, 0x30, 0x00,
    0x35, 0x00, 0x32, 0x00, 0x7d, 0x00, 0x00, 0x00,
    0x00, 0x00
};

UsbFanInterface::UsbFanInterface()
    : _itfnum(0)
{
    setStringDescriptor("PWM Fan");
}

uint16_t UsbFanInterface::getInterfaceDescriptor(uint8_t itfnum_deprecated, uint8_t* buf, uint16_t bufsize)
{
    (void)itfnum_deprecated;
    uint8_t itfnum = 0;
    if (buf) {
        itfnum = TinyUSBDevice.allocInterface(1);
        _itfnum = itfnum;
    }

    // A bare vendor-specific interface descriptor with no endpoints: all
    // communication happens via control transfers on endpoint 0.
    uint8_t const desc[] = {
        9, TUSB_DESC_INTERFACE, itfnum, 0, /*bNumEndpoints=*/0,
        TUSB_CLASS_VENDOR_SPECIFIC, 0xFD, 0xFF, _strid
    };
    uint16_t const len = sizeof(desc);

    if (buf) {
        if (bufsize < len) {
            return 0;
        }
        memcpy(buf, desc, len);
    }
    return len;
}

bool UsbFanInterface::begin()
{
    TinyUSBDevice.setID(USB_VID, USB_PID);
    TinyUSBDevice.setManufacturerDescriptor("u/CenterSpark");
    TinyUSBDevice.setProductDescriptor("PWM Fan");
    TinyUSBDevice.setSerialDescriptor(TheFanController.serialNumber());
    if (!TinyUSBDevice.addInterface(*this)) {
        return false;
    }

    // If USB was already enumerated (e.g. Serial already mounted it), force
    // re-enumeration so this interface is included.
    if (TinyUSBDevice.mounted()) {
        TinyUSBDevice.detach();
        delay(10);
        TinyUSBDevice.attach();
    }
    return true;
}

bool UsbFanInterface::handleControlTransfer(uint8_t rhport, uint8_t stage, tusb_control_request_t const* request)
{
    if (stage != CONTROL_STAGE_SETUP) {
        return true;
    }

    if (request->bmRequestType_bit.recipient == TUSB_REQ_RCPT_DEVICE) {
        if (request->bRequest == MS_OS_20_VENDOR_CODE && request->wIndex == 0x07) {
            return tud_control_xfer(rhport, request, (void*)MS_OS_20_DESCRIPTORS, sizeof(MS_OS_20_DESCRIPTORS));
        }
        return false;
    }

    if (request->bmRequestType_bit.recipient == TUSB_REQ_RCPT_INTERFACE && request->wIndex == _itfnum) {
        if (request->bmRequestType_bit.direction == TUSB_DIR_IN) {
            uint16_t len = 0;
            const void* data = TheFanController.readRegister(request->bRequest, &len);
            if (!data) {
                return false;
            }
            uint16_t xfer_len = request->wLength < len ? request->wLength : len;
            return tud_control_xfer(rhport, request, (void*)data, xfer_len);
        } else {
            if (!TheFanController.writeRegister(request->bRequest, request->wValue)) {
                return false;
            }
            return tud_control_status(rhport, request);
        }
    }

    return false;
}

const uint8_t* UsbFanInterface::bosDescriptor()
{
    return BOS_DESCRIPTOR;
}

UsbFanInterface TheUsbFanInterface;

// TinyUSB callbacks

uint8_t const* tud_descriptor_bos_cb(void)
{
    return UsbFanInterface::bosDescriptor();
}

bool tud_vendor_control_xfer_cb(uint8_t rhport, uint8_t stage, tusb_control_request_t const* request)
{
    return TheUsbFanInterface.handleControlTransfer(rhport, stage, request);
}
