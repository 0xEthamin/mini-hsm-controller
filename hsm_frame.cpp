// hsm_frame.cpp
//
// Implementation of Frame encode/decode.
//
// Mirror of crates/hsm-usb-protocol/src/frame.rs.

#include "hsm_frame.h"

namespace hsm
{
    FrameError Frame::parse(const uint8_t* buf, size_t buf_len, Frame& out)
    {
        if (buf == nullptr)
        {
            return FrameError::WrongReportSize;
        }

        if (buf_len != HID_REPORT_SIZE)
        {
            return FrameError::WrongReportSize;
        }

        // Header : opcode (1) + len LE u16 (2).

        const uint8_t opcode = buf[0];
        const uint16_t len_lo = buf[1];
        const uint16_t len_hi = buf[2];
        const size_t len = static_cast<size_t>(len_lo | (len_hi << 8));

        if (len > MAX_PAYLOAD_SIZE)
        {
            return FrameError::PayloadLenTooLarge;
        }

        out.opcode_ = opcode;
        out.payload_ = &buf[HEADER_SIZE];
        out.payload_len_ = len;

        return FrameError::Ok;
    }

    FrameError Frame::write
    (
        uint8_t opcode,
        const uint8_t* payload,
        size_t payload_len,
        uint8_t* out,
        size_t out_len
    )
    {
        if (out == nullptr)
        {
            return FrameError::OutputTooSmall;
        }

        if (out_len != HID_REPORT_SIZE)
        {
            return FrameError::OutputTooSmall;
        }

        if (payload_len > MAX_PAYLOAD_SIZE)
        {
            return FrameError::PayloadTooLarge;
        }

        if (payload_len > 0 && payload == nullptr)
        {
            return FrameError::PayloadTooLarge;
        }

        // Zero the whole buffer first so trailing bytes are explicitly
        // zero on the wire (the protocol mandates it).

        for (size_t i = 0; i < HID_REPORT_SIZE; i = i + 1)
        {
            out[i] = 0;
        }

        out[0] = opcode;

        // payload_len fits in u16 because MAX_PAYLOAD_SIZE = 125 < 256.

        const uint16_t len_u16 = static_cast<uint16_t>(payload_len);
        out[1] = static_cast<uint8_t>(len_u16 & 0xFF);
        out[2] = static_cast<uint8_t>((len_u16 >> 8) & 0xFF);

        for (size_t i = 0; i < payload_len; i = i + 1)
        {
            out[HEADER_SIZE + i] = payload[i];
        }

        return FrameError::Ok;
    }
}
