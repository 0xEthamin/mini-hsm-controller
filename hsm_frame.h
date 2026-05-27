// hsm_frame.h
//
// Encode and decode 128-byte HID frames used by the mini-HSM.
//
// Layered design : Frame is opcode-agnostic. It owns the byte layout
// (opcode + LE u16 len + payload + zero padding). Interpretation of
// the payload is the caller's job (typically HsmClient).
//
// Mirror of crates/hsm-usb-protocol/src/frame.rs.

#pragma once

#include <cstdint>
#include <cstddef>
#include "hsm_protocol.h"

namespace hsm
{
    // Result of parsing or building a frame.

    enum class FrameError : uint8_t
    {
        Ok                  = 0,
        WrongReportSize     = 1,    // input buffer is not HID_REPORT_SIZE
        PayloadLenTooLarge  = 2,    // declared len > MAX_PAYLOAD_SIZE
        OutputTooSmall      = 3,    // output buffer is not HID_REPORT_SIZE
        PayloadTooLarge     = 4,    // payload to encode > MAX_PAYLOAD_SIZE
    };

    // Frame is a view into a 128-byte report. It does not own memory.
    // The caller keeps the underlying buffer alive for as long as it
    // uses payload(). For receive we typically copy out, so lifetimes
    // are short.

    class Frame
    {
        public:

        // Parse a raw 128-byte report into a Frame.
        // On success, frame.opcode() and frame.payload() are valid.
        // On failure, returns the appropriate FrameError and leaves the
        // Frame in a default-constructed state.
        //
        // buf must point to exactly HID_REPORT_SIZE bytes.

        static FrameError parse(const uint8_t* buf, size_t buf_len, Frame& out);

        // Build a 128-byte report from an opcode and payload.
        // out must point to exactly HID_REPORT_SIZE bytes.
        // The entire output is zeroed first, then header and payload are
        // written, so trailing padding is guaranteed zero on the wire.

        static FrameError write
        (
            uint8_t opcode,
            const uint8_t* payload,
            size_t payload_len,
            uint8_t* out,
            size_t out_len
        );

        // Accessors. Only valid after a successful parse().

        uint8_t opcode() const { return opcode_; }
        const uint8_t* payload() const { return payload_; }
        size_t payload_len() const { return payload_len_; }

        private:

        uint8_t opcode_ = 0;
        const uint8_t* payload_ = nullptr;
        size_t payload_len_ = 0;
    };
}
