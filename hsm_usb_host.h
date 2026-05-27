// hsm_usb_host.h
//
// USB host driver for the mini-HSM token (VID 0xCAFE / PID 0x1312).
//
// This module hides the asynchronous nature of the ESP-IDF usb_host
// library behind a small synchronous API. Internally it spawns two
// FreeRTOS tasks :
//   - "usb_daemon"  pumps usb_host_lib_handle_events().
//   - "usb_client"  pumps usb_host_client_handle_events() and reacts to
//                   device connect / disconnect events.
//
// The user-facing API is sync : begin() once, then poll isConnected()
// and call exchange() to send a 128-byte report and wait up to a
// timeout for the matching 128-byte reply.
//
// Thread-safety : begin() must be called from setup(). After that,
// isConnected() and exchange() can be called from any task (typically
// the Arduino main loop). Calls to exchange() are serialised by an
// internal mutex.
//
// Protocol-agnostic : this module knows nothing about HSM opcodes. It
// just shuttles 128-byte reports. Interpretation lives in HsmClient.

#pragma once

#include <cstdint>
#include <cstddef>
#include "hsm_protocol.h"

namespace hsm
{
    // Result codes for HsmUsbHost operations.
    //
    // Distinguishing the failure modes lets the upper layer log
    // something useful and decide whether to retry. Most fields map
    // 1:1 to ESP-IDF transfer status values, with NotConnected and
    // Timeout being our own additions.

    enum class UsbResult : uint8_t
    {
        Ok                = 0,
        NotConnected      = 1,    // no HSM token currently enumerated
        Timeout           = 2,    // transfer did not complete in time
        TransferError     = 3,    // USB stack reported a transfer error
        StallError        = 4,    // endpoint stalled (device protocol bug)
        WrongDevice       = 5,    // a USB device was plugged but VID/PID differ
        Busy              = 6,    // another exchange() is in progress
        InternalError     = 7,    // unexpected internal state
    };

    // One-shot initialisation of the USB host stack.
    // Must be called once from setup() before any other call.
    // Returns true on success, false if the USB host install failed.

    bool usbHostBegin();

    // True iff a token matching HSM_USB_VID / HSM_USB_PID is currently
    // enumerated and the IN/OUT endpoints have been claimed.
    // Polled from the Arduino main loop, cheap.

    bool usbHostIsConnected();

    // Send a 128-byte report to the token, then wait up to timeout_ms
    // for a 128-byte reply.
    //
    // req     : pointer to the request buffer, must be exactly
    //           HID_REPORT_SIZE bytes.
    // resp    : pointer to the response buffer, must be exactly
    //           HID_REPORT_SIZE bytes. Written only on UsbResult::Ok.
    // timeout_ms : upper bound for the round-trip in milliseconds. The
    //           Sign opcode waits for a user touch on the token (up to
    //           30 s on the token side), so callers must pass at least
    //           35 s for Sign requests.
    //
    // This call is blocking. While it is in flight, the calling task is
    // blocked on an internal FreeRTOS semaphore that is signalled by
    // the USB transfer completion callback.

    UsbResult usbHostExchange
    (
        const uint8_t* req,
        uint8_t* resp,
        uint32_t timeout_ms
    );

    // Convert a UsbResult to a short human-readable label. Useful for
    // Serial logging. Returned pointer is static, do not free.

    const char* usbResultName(UsbResult r);
}
