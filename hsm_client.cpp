// hsm_client.cpp
//
// Implementation of the high-level HSM API. Each method :
//   1. Builds the 128-byte request via Frame::write.
//   2. Calls usbHostExchange().
//   3. Parses the reply via Frame::parse and dispatches on the
//      response status byte.
//
// Timeouts :
//   - Short ops (info, status, verify pin, close session, get pubkey)
//     use SHORT_TIMEOUT_MS. The token answers in a few ms.
//   - Sign uses LONG_TIMEOUT_MS because the token waits up to 30 s
//     for the user's button press.

#include "hsm_client.h"
#include "hsm_frame.h"

#include <Arduino.h>
#include <cstring>
#include "esp_log.h"

namespace hsm
{
    namespace
    {
        static const char* TAG = "hsm_client";

        // Short ops should respond in <100 ms. Pad to 1 s.

        static constexpr uint32_t SHORT_TIMEOUT_MS = 1000;

        // Sign : the token may wait up to 30 s for the touch. Pad to
        // 35 s so the controller-side timeout always loses the race
        // to the token-side TouchTimeout.

        static constexpr uint32_t LONG_TIMEOUT_MS  = 35000;

        // Helper : build req, call exchange, parse resp into a Frame.
        // Returns the CallOutcome populated with both layers. On
        // protocol-level success the caller can inspect resp_frame.

        static CallOutcome do_exchange
        (
            CommandOpcode cmd,
            const uint8_t* payload,
            size_t payload_len,
            uint32_t timeout_ms,
            uint8_t* resp_buf_out,
            Frame& resp_frame_out
        )
        {
            CallOutcome co;
            co.usb = UsbResult::InternalError;
            co.status = ResponseStatus::InvalidCommand;

            uint8_t req[HID_REPORT_SIZE];
            const FrameError wfe = Frame::write(op(cmd), payload, payload_len,
                                                req, HID_REPORT_SIZE);
            if (wfe != FrameError::Ok)
            {
                ESP_LOGW(TAG, "frame write error %d", (int)wfe);
                co.usb = UsbResult::InternalError;
                return co;
            }

            co.usb = usbHostExchange(req, resp_buf_out, timeout_ms);
            if (co.usb != UsbResult::Ok)
            {
                return co;
            }

            const FrameError pfe = Frame::parse(resp_buf_out, HID_REPORT_SIZE,
                                                resp_frame_out);
            if (pfe != FrameError::Ok)
            {
                ESP_LOGW(TAG, "frame parse error %d", (int)pfe);
                co.usb = UsbResult::TransferError;
                return co;
            }

            co.status = static_cast<ResponseStatus>(resp_frame_out.opcode());
            return co;
        }
    }

    // ---- verifyPin ---------------------------------------------------

    VerifyPinOutcome verifyPin(const uint8_t* pin_ascii)
    {
        VerifyPinOutcome out;
        out.base.usb = UsbResult::InternalError;
        out.base.status = ResponseStatus::InvalidPayload;
        out.tries_remaining = 0;

        if (pin_ascii == nullptr)
        {
            return out;
        }

        uint8_t resp[HID_REPORT_SIZE];
        Frame f;
        out.base = do_exchange(CommandOpcode::VerifyPin,
                               pin_ascii, PIN_LEN,
                               SHORT_TIMEOUT_MS,
                               resp, f);
        if (out.base.usb != UsbResult::Ok)
        {
            return out;
        }

        // WrongPin response : payload[0] = tries remaining in this batch.

        if (out.base.status == ResponseStatus::WrongPin && f.payload_len() >= 1)
        {
            out.tries_remaining = f.payload()[0];
        }
        return out;
    }

    // ---- sign --------------------------------------------------------

    SignOutcome sign(uint8_t slot, const uint8_t* digest)
    {
        SignOutcome out;
        out.base.usb = UsbResult::InternalError;
        out.base.status = ResponseStatus::InvalidPayload;
        std::memset(out.signature, 0, sizeof(out.signature));

        if (digest == nullptr)
        {
            return out;
        }

        uint8_t payload[SIGN_PAYLOAD_LEN];
        payload[0] = slot;
        std::memcpy(&payload[1], digest, DIGEST_LEN);

        uint8_t resp[HID_REPORT_SIZE];
        Frame f;
        out.base = do_exchange(CommandOpcode::Sign,
                               payload, SIGN_PAYLOAD_LEN,
                               LONG_TIMEOUT_MS,
                               resp, f);
        if (out.base.usb != UsbResult::Ok)
        {
            return out;
        }

        if (out.base.status == ResponseStatus::Ok && f.payload_len() == SIGNATURE_LEN)
        {
            std::memcpy(out.signature, f.payload(), SIGNATURE_LEN);
        }
        return out;
    }

    // ---- getPinStatus ------------------------------------------------
    //
    // The exact payload layout of GetPinStatus is not documented in the
    // protocol markdown. From a careful reading of responses.rs / the
    // firmware, the natural layout is :
    //   byte 0 : pin_tries_remaining
    //   byte 1 : puk_tries_remaining
    //   byte 2 : pin_blocked   (0 or 1)
    //   byte 3 : bricked       (0 or 1)
    //
    // If the firmware uses a different layout, adjust this parsing to
    // match. Until then, we defensively zero-init and parse only what
    // the payload length allows.

    PinStatusOutcome getPinStatus()
    {
        PinStatusOutcome out;
        out.base.usb = UsbResult::InternalError;
        out.base.status = ResponseStatus::InvalidPayload;
        out.status = {};

        uint8_t resp[HID_REPORT_SIZE];
        Frame f;
        out.base = do_exchange(CommandOpcode::GetPinStatus,
                               nullptr, 0,
                               SHORT_TIMEOUT_MS,
                               resp, f);
        if (out.base.usb != UsbResult::Ok)
        {
            return out;
        }
        if (out.base.status != ResponseStatus::Ok)
        {
            return out;
        }

        const uint8_t* p = f.payload();
        const size_t n = f.payload_len();
        if (n >= 1) out.status.pin_tries_remaining = p[0];
        if (n >= 2) out.status.puk_tries_remaining = p[1];
        if (n >= 3) out.status.pin_blocked = (p[2] != 0);
        if (n >= 4) out.status.bricked     = (p[3] != 0);
        return out;
    }

    // ---- getInfo -----------------------------------------------------

    InfoOutcome getInfo()
    {
        InfoOutcome out;
        out.base.usb = UsbResult::InternalError;
        out.base.status = ResponseStatus::InvalidPayload;
        out.payload_len = 0;

        uint8_t resp[HID_REPORT_SIZE];
        Frame f;
        out.base = do_exchange(CommandOpcode::Info,
                               nullptr, 0,
                               SHORT_TIMEOUT_MS,
                               resp, f);
        if (out.base.usb != UsbResult::Ok)
        {
            return out;
        }
        if (out.base.status != ResponseStatus::Ok)
        {
            return out;
        }

        out.payload_len = f.payload_len();
        if (out.payload_len > 0)
        {
            std::memcpy(out.payload, f.payload(), out.payload_len);
        }
        return out;
    }

    // ---- getPubkey ---------------------------------------------------

    PubkeyOutcome getPubkey(uint8_t slot)
    {
        PubkeyOutcome out;
        out.base.usb = UsbResult::InternalError;
        out.base.status = ResponseStatus::InvalidPayload;
        std::memset(out.pubkey, 0, sizeof(out.pubkey));

        uint8_t payload[1] = { slot };

        uint8_t resp[HID_REPORT_SIZE];
        Frame f;
        out.base = do_exchange(CommandOpcode::GetPubkey,
                               payload, sizeof(payload),
                               SHORT_TIMEOUT_MS,
                               resp, f);
        if (out.base.usb != UsbResult::Ok)
        {
            return out;
        }
        if (out.base.status == ResponseStatus::Ok && f.payload_len() == PUBKEY_LEN)
        {
            std::memcpy(out.pubkey, f.payload(), PUBKEY_LEN);
        }
        return out;
    }

    // ---- closeSession ------------------------------------------------

    CloseSessionOutcome closeSession()
    {
        CloseSessionOutcome out;
        out.base.usb = UsbResult::InternalError;
        out.base.status = ResponseStatus::InvalidCommand;

        uint8_t resp[HID_REPORT_SIZE];
        Frame f;
        out.base = do_exchange(CommandOpcode::CloseSession,
                               nullptr, 0,
                               SHORT_TIMEOUT_MS,
                               resp, f);
        return out;
    }

    // ---- statusName --------------------------------------------------

    const char* statusName(ResponseStatus s)
    {
        switch (s)
        {
            case ResponseStatus::Ok:                         return "Ok";
            case ResponseStatus::InvalidCommand:             return "InvalidCommand";
            case ResponseStatus::InvalidPayload:             return "InvalidPayload";
            case ResponseStatus::InvalidSlot:                return "InvalidSlot";
            case ResponseStatus::AteccCommunicationError:    return "AteccCommunicationError";
            case ResponseStatus::AteccChipError:             return "AteccChipError";
            case ResponseStatus::TouchTimeout:               return "TouchTimeout";
            case ResponseStatus::NotProvisioned:             return "NotProvisioned";
            case ResponseStatus::LockMagicMismatch:          return "LockMagicMismatch";
            case ResponseStatus::LockCrcMismatch:            return "LockCrcMismatch";
            case ResponseStatus::Busy:                       return "Busy";
            case ResponseStatus::WrongPin:                   return "WrongPin";
            case ResponseStatus::PinRequired:                return "PinRequired";
            case ResponseStatus::PinBlocked:                 return "PinBlocked";
            case ResponseStatus::WrongPuk:                   return "WrongPuk";
            case ResponseStatus::Bricked:                    return "Bricked";
            case ResponseStatus::EmergencyResetNotPermitted: return "EmergencyResetNotPermitted";
        }
        return "Unknown";
    }
}
