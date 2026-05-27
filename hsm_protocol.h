// hsm_protocol.h
//
// Mirror of the Rust crate hsm-usb-protocol.
// Source of truth : https://github.com/0xEthamin/pico-hsm-rs
//                   crates/hsm-usb-protocol/src/{commands,responses,lib}.rs
//
// Any change to opcode values, status codes, or report layout MUST be
// reflected here byte-for-byte. Do not improvise.

#pragma once

#include <cstdint>
#include <cstddef>

namespace hsm
{
    // USB identifiers (lib.rs).
    //
    // Note : the Arduino-ESP32 core already defines USB_VID and USB_PID
    // as macros for the device side of the USB stack (its own VID/PID
    // when the board acts as a HID device). We use HSM_USB_VID and
    // HSM_USB_PID to avoid that collision. These are the VID/PID we
    // look for when enumerating devices on the USB host side.

    constexpr uint16_t HSM_USB_VID = 0xCAFE;
    constexpr uint16_t HSM_USB_PID = 0x1312;

    // Wire format constants (lib.rs).
    //
    // Every HID report is exactly 128 bytes in either direction.
    // Layout :
    //   byte 0       : opcode (host->token) or status (token->host)
    //   bytes 1..3   : payload length, little-endian u16
    //   bytes 3..3+N : payload
    //   rest         : zero padding

    constexpr size_t HID_REPORT_SIZE  = 128;
    constexpr size_t HEADER_SIZE      = 3;
    constexpr size_t MAX_PAYLOAD_SIZE = HID_REPORT_SIZE - HEADER_SIZE;   // 125

    // Command opcodes (commands.rs).
    //
    // We only need the runtime opcodes for the door controller :
    //   VerifyPin, Sign, GetPinStatus, GetPubkey, CloseSession.
    // The full set is documented for reference but the controller will
    // never emit provisioning or lock opcodes.

    enum class CommandOpcode : uint8_t
    {
        Info                = 0x01,
        GetPubkey           = 0x02,
        Sign                = 0x03,
        GenKey              = 0x04,
        ReadConfigZone      = 0x05,
        ReadConfigSlot      = 0x06,
        VerifyPin           = 0x07,
        SetPin              = 0x08,
        UnblockPin          = 0x09,
        GetPinStatus        = 0x0A,
        SetPuk              = 0x0B,
        CloseSession        = 0x0C,
        EmergencyReset      = 0x0D,
        ReadSlotBlock       = 0x0E,
        ReadSlotWord        = 0x0F,
        WriteConfigZone     = 0x10,
        ProvisionSlot       = 0x11,
        ProvisionInitialPin = 0x12,
        ProvisionInitialPuk = 0x13,
        ProvisionIoKey      = 0x14,
        ReadCounter         = 0x15,
        LockConfigZone      = 0xF0,
        LockDataZone        = 0xF1,
        LockSlot            = 0xF2,
    };

    // Response status codes (responses.rs).
    //
    // Returned in byte 0 of every token->host report. Anything not in
    // this enum is treated as a protocol violation by the controller.

    enum class ResponseStatus : uint8_t
    {
        Ok                         = 0x00,
        InvalidCommand             = 0x01,
        InvalidPayload             = 0x02,
        InvalidSlot                = 0x03,
        AteccCommunicationError    = 0x04,
        AteccChipError             = 0x05,
        TouchTimeout               = 0x06,
        NotProvisioned             = 0x07,
        LockMagicMismatch          = 0x08,
        LockCrcMismatch            = 0x09,
        Busy                       = 0x0A,
        WrongPin                   = 0x0B,
        PinRequired                = 0x0C,
        PinBlocked                 = 0x0D,
        WrongPuk                   = 0x0E,
        Bricked                    = 0x0F,
        EmergencyResetNotPermitted = 0x10,
    };

    // Per-command payload sizes (commands.rs).
    //
    // Used by the framer to validate before sending and by the client
    // to extract response data without magic numbers in the call sites.

    constexpr size_t PIN_LEN          = 4;    // ASCII '0'..'9'
    constexpr size_t DIGEST_LEN       = 32;   // SHA-256
    constexpr size_t SIGNATURE_LEN    = 64;   // ECDSA P-256, R || S big-endian
    constexpr size_t PUBKEY_LEN       = 64;   // P-256, X || Y big-endian
    constexpr size_t SIGN_PAYLOAD_LEN = 1 + DIGEST_LEN;   // slot || digest

    // Helpers : promote an opcode or status to its u8 wire value.

    constexpr uint8_t op(CommandOpcode c)
    {
        return static_cast<uint8_t>(c);
    }

    constexpr uint8_t st(ResponseStatus s)
    {
        return static_cast<uint8_t>(s);
    }
}
