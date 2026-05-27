// hsm_client.h
//
// High-level API to the mini-HSM token, expressed in terms of the
// business operations the door controller actually needs :
//   - verifyPin(pin)        : open / refresh a PIN session
//   - sign(slot, digest)    : request a touch-and-sign on a 32-byte digest
//   - getPinStatus()        : inspect retry counters
//   - closeSession()        : end the PIN session immediately
//   - getInfo()             : firmware version, chip serial (smoke test)
//
// All calls are blocking. They internally serialise on the USB host
// exchange mutex, so it is safe to call them from a single high-level
// state machine.
//
// Errors are surfaced as a typed Outcome with two layers :
//   - usb : transport-level result (NotConnected, Timeout, ...)
//   - status : protocol-level status code from the token (Ok, WrongPin,
//              TouchTimeout, PinBlocked, ...)
// Callers check `usb == Ok` first ; then read `status` and the typed
// payload.
//
// The payload is union-shaped : only the field corresponding to the
// invoked method is meaningful. For convenience we use plain structs
// per method instead of std::variant (no exceptions on Arduino).

#pragma once

#include <cstdint>
#include <cstddef>
#include "hsm_protocol.h"
#include "hsm_usb_host.h"

namespace hsm
{
    // Common outcome envelope. Every API call returns one of these.

    struct CallOutcome
    {
        UsbResult usb;              // transport layer
        ResponseStatus status;      // protocol layer (only meaningful if usb == Ok)
    };

    // ---- verifyPin ----

    struct VerifyPinOutcome
    {
        CallOutcome base;
        uint8_t tries_remaining;    // valid iff status == WrongPin
    };

    // ---- sign ----

    struct SignOutcome
    {
        CallOutcome base;
        uint8_t signature[SIGNATURE_LEN];   // valid iff status == Ok
    };

    // ---- getPinStatus ----
    //
    // Mirrors the token's get-pin-status response. The exact layout on
    // the wire is documented in commands.rs. We expose the fields we
    // care about for the door controller.

    struct PinStatus
    {
        uint8_t pin_tries_remaining;
        uint8_t puk_tries_remaining;
        bool pin_blocked;
        bool bricked;
    };

    struct PinStatusOutcome
    {
        CallOutcome base;
        PinStatus status;       // valid iff base.status == Ok
    };

    // ---- getInfo ----
    //
    // The Info response shape is firmware-defined. For now we just
    // grab the raw payload and let the caller dump it. Useful as a
    // smoke test : if Info comes back, the link is healthy.

    struct InfoOutcome
    {
        CallOutcome base;
        uint8_t payload[MAX_PAYLOAD_SIZE];
        size_t payload_len;
    };

    // ---- getPubkey ----

    struct PubkeyOutcome
    {
        CallOutcome base;
        uint8_t pubkey[PUBKEY_LEN];     // valid iff status == Ok, X || Y raw
    };

    // ---- closeSession ----
    //
    // Idempotent. Returns Ok even if no session was open.

    struct CloseSessionOutcome
    {
        CallOutcome base;
    };

    // -----------------------------------------------------------------
    // API
    // -----------------------------------------------------------------
    //
    // All methods return their outcome by value. Buffers are owned by
    // the outcome.

    // pin must point to 4 ASCII digit bytes ('0'..'9').
    // Uses a short timeout because PIN verification is fast on the chip.

    VerifyPinOutcome verifyPin(const uint8_t* pin_ascii);

    // digest must point to DIGEST_LEN (32) bytes.
    // Uses a long timeout (default 35000 ms) because the token waits
    // up to 30 s for the user touch.

    SignOutcome sign(uint8_t slot, const uint8_t* digest);

    PinStatusOutcome getPinStatus();

    InfoOutcome getInfo();

    PubkeyOutcome getPubkey(uint8_t slot);

    CloseSessionOutcome closeSession();

    // Logging helpers.
    // The "describe" functions return a short human label for use in
    // Serial output.

    const char* statusName(ResponseStatus s);
}
