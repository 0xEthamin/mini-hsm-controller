// app_state.cpp
//
// FSM implementation. Each tick does at most one transition. Long
// operations (sign with touch wait) are gated on usbHostIsConnected
// so a sudden token unplug terminates them cleanly.
//
// Design notes :
//   - State entries are encoded in `enter_<State>` helpers which
//     refresh the LCD and reset any per-state timers.
//   - State bodies are encoded in `tick_<State>` helpers called from
//     the giant switch in appTick().
//   - Transitions are done by setting s_state then calling the new
//     state's enter_*.

#include "app_state.h"
#include "app_config.h"
#include "util_log.h"

#include "ui_lcd.h"
#include "ui_numpad.h"
#include "io_relay.h"
#include "io_rng.h"
#include "crypto_ecdsa.h"
#include "storage_static_pubkey_store.h"
#include "storage_user.h"
#include "net_log_buffer.h"
#include "net_wifi_manager.h"

#include "hsm_protocol.h"
#include "hsm_usb_host.h"
#include "hsm_client.h"

#include <cstring>
#include <Arduino.h>

namespace app
{
    namespace
    {
        static const char* TAG = "fsm";

        // Module state.

        static State s_state = State::Idle;
        static uint32_t s_state_since_ms = 0;

        // Currently identified user. Valid from EnterPin onwards.

        static storage::User s_user;

        // PIN entry buffer.

        static char     s_pin_buf[5] = "";      // 4 ASCII digits + NUL
        static uint8_t  s_pin_len    = 0;
        static uint8_t  s_pin_attempts_used = 0;

        // Challenge for the current sign. Held across ChallengeSign
        // and VerifyingSig.

        static uint8_t s_challenge[hsm::DIGEST_LEN];
        static uint8_t s_signature[hsm::SIGNATURE_LEN];

        // Pubkey store. We instantiate the static impl ; later we'll
        // swap to an HTTP-backed impl behind the same interface.

        static storage::StaticPubkeyStore s_store;

        // Helpers ------------------------------------------------------

        static void goTo(State s);

        static void enter_Idle()
        {
            s_pin_len = 0;
            s_pin_buf[0] = '\0';
            s_pin_attempts_used = 0;
            std::memset(&s_user, 0, sizeof(s_user));
            ui::lcdShow(ui::LcdScreen::WaitingForToken);
            LOG_I(TAG, "-> Idle");
        }

        static void enter_IdentifyingToken()
        {
            ui::lcdShow(ui::LcdScreen::WaitingForToken);
            LOG_I(TAG, "-> IdentifyingToken");
        }

        static void enter_TokenUnknown()
        {
            ui::lcdShow(ui::LcdScreen::TokenUnknown);
            LOG_I(TAG, "-> TokenUnknown");
        }

        static void enter_EnterPin()
        {
            s_pin_len = 0;
            s_pin_buf[0] = '\0';
            ui::lcdShow(ui::LcdScreen::EnterPin, 0);
            LOG_I(TAG, "-> EnterPin");
        }

        static void enter_VerifyingPin()
        {
            ui::lcdShow(ui::LcdScreen::PinVerifying);
            LOG_I(TAG, "-> VerifyingPin");
        }

        static void enter_ChallengeSign()
        {
            io::rngChallenge(s_challenge);
            ui::lcdShow(ui::LcdScreen::PressButton);
            LOG_I(TAG, "-> ChallengeSign");
        }

        static void enter_VerifyingSig()
        {
            ui::lcdShow(ui::LcdScreen::Signing);
            LOG_I(TAG, "-> VerifyingSig");
        }

        static void enter_Granted()
        {
            ui::lcdShow(ui::LcdScreen::Granted);
            io::relayOpen(app::RELAY_OPEN_MS);
            net::AccessEvent ev = {};
            ev.kind = net::EventKind::Granted;
            std::strncpy(ev.user_name, s_user.name, sizeof(ev.user_name) - 1);
            net::logBufferPush(ev);
            LOG_I(TAG, "-> Granted (%s)", s_user.name);
        }

        static void enter_Denied()
        {
            ui::lcdShow(ui::LcdScreen::Denied);
            net::AccessEvent ev = {};
            ev.kind = net::EventKind::Denied;
            std::strncpy(ev.user_name, s_user.name, sizeof(ev.user_name) - 1);
            net::logBufferPush(ev);
            LOG_W(TAG, "-> Denied");
        }

        static void enter_PinBlocked()
        {
            ui::lcdShow(ui::LcdScreen::PinBlocked);
            net::AccessEvent ev = {};
            ev.kind = net::EventKind::Error;
            ev.detail = 0x0B;   // arbitrary tag for "pin blocked"
            std::strncpy(ev.user_name, s_user.name, sizeof(ev.user_name) - 1);
            net::logBufferPush(ev);
            LOG_W(TAG, "-> PinBlocked");
        }

        static void enter_Error(uint8_t code)
        {
            ui::lcdShow(ui::LcdScreen::Error, code);
            net::AccessEvent ev = {};
            ev.kind = net::EventKind::Error;
            ev.detail = code;
            std::strncpy(ev.user_name, s_user.name, sizeof(ev.user_name) - 1);
            net::logBufferPush(ev);
            LOG_E(TAG, "-> Error 0x%02X", (unsigned)code);
        }

        static void goTo(State s)
        {
            s_state = s;
            s_state_since_ms = millis();
            switch (s)
            {
                case State::Idle:             enter_Idle(); break;
                case State::IdentifyingToken: enter_IdentifyingToken(); break;
                case State::TokenUnknown:     enter_TokenUnknown(); break;
                case State::EnterPin:         enter_EnterPin(); break;
                case State::VerifyingPin:     enter_VerifyingPin(); break;
                case State::ChallengeSign:    enter_ChallengeSign(); break;
                case State::VerifyingSig:     enter_VerifyingSig(); break;
                case State::Granted:          enter_Granted(); break;
                case State::Denied:           enter_Denied(); break;
                case State::PinBlocked:       enter_PinBlocked(); break;
                case State::Error:            enter_Error(0xFF); break;
            }
        }

        // Per-state tick helpers -------------------------------------

        static void tick_Idle()
        {
            if (hsm::usbHostIsConnected())
            {
                goTo(State::IdentifyingToken);
            }
        }

        static void tick_IdentifyingToken()
        {
            // Disconnection during identification -> back to Idle.
            if (!hsm::usbHostIsConnected())
            {
                goTo(State::Idle);
                return;
            }

            // Fetch the token's pubkey for the configured slot.
            hsm::PubkeyOutcome o = hsm::getPubkey(app::TOKEN_KEY_SLOT);
            if (o.base.usb != hsm::UsbResult::Ok)
            {
                LOG_W(TAG, "getPubkey usb=%s", hsm::usbResultName(o.base.usb));
                goTo(State::Error);
                return;
            }
            if (o.base.status != hsm::ResponseStatus::Ok)
            {
                LOG_W(TAG, "getPubkey status=%s", hsm::statusName(o.base.status));
                goTo(State::TokenUnknown);
                return;
            }

            if (!s_store.findByPubkey(o.pubkey, s_user))
            {
                goTo(State::TokenUnknown);
                return;
            }
            goTo(State::EnterPin);
        }

        static void tick_TokenUnknown()
        {
            // Stay on this screen until the user unplugs the token.
            // No timeout : we want them to see the message clearly.
            if (!hsm::usbHostIsConnected())
            {
                goTo(State::Idle);
            }
        }

        static void tick_EnterPin()
        {
            if (!hsm::usbHostIsConnected())
            {
                goTo(State::Idle);
                return;
            }

            // Inactivity timeout.
            if ((millis() - s_state_since_ms) > app::PIN_ENTRY_TIMEOUT_MS)
            {
                LOG_I(TAG, "PIN entry timeout");
                goTo(State::Idle);
                return;
            }

            const char k = ui::numpadPoll();
            if (k == ui::NUMPAD_NO_KEY)
            {
                return;
            }

            // Reset the inactivity counter on every key press.
            s_state_since_ms = millis();

            if (k >= '0' && k <= '9')
            {
                if (s_pin_len < hsm::PIN_LEN)
                {
                    s_pin_buf[s_pin_len] = k;
                    s_pin_len = s_pin_len + 1;
                    s_pin_buf[s_pin_len] = '\0';
                    ui::lcdShow(ui::LcdScreen::EnterPin, s_pin_len);
                }
                return;
            }
            if (k == '*')
            {
                s_pin_len = 0;
                s_pin_buf[0] = '\0';
                ui::lcdShow(ui::LcdScreen::EnterPin, 0);
                return;
            }
            if (k == '#')
            {
                if (s_pin_len == hsm::PIN_LEN)
                {
                    goTo(State::VerifyingPin);
                }
                return;
            }
            // A/B/C/D : ignore for now.
        }

        static void tick_VerifyingPin()
        {
            // Synchronous USB call. We could spawn a task but at this
            // point the LCD already shows "Verification..." and the
            // call takes <100 ms.
            hsm::VerifyPinOutcome o = hsm::verifyPin(
                reinterpret_cast<const uint8_t*>(s_pin_buf));

            if (o.base.usb != hsm::UsbResult::Ok)
            {
                LOG_W(TAG, "verifyPin usb=%s", hsm::usbResultName(o.base.usb));
                goTo(State::Error);
                return;
            }
            switch (o.base.status)
            {
                case hsm::ResponseStatus::Ok:
                    s_pin_attempts_used = 0;
                    goTo(State::ChallengeSign);
                    return;

                case hsm::ResponseStatus::WrongPin:
                {
                    s_pin_attempts_used = s_pin_attempts_used + 1;
                    LOG_W(TAG, "WrongPin token-remaining=%u local-used=%u",
                          (unsigned)o.tries_remaining,
                          (unsigned)s_pin_attempts_used);
                    if (s_pin_attempts_used >= app::MAX_PIN_ATTEMPTS)
                    {
                        // Local limit reached : show, then back to Idle.
                        ui::lcdShow(ui::LcdScreen::PinWrong, 0);
                        delay(1200);
                        goTo(State::Idle);
                    }
                    else
                    {
                        const int remaining = app::MAX_PIN_ATTEMPTS - s_pin_attempts_used;
                        ui::lcdShow(ui::LcdScreen::PinWrong, remaining);
                        delay(1200);
                        goTo(State::EnterPin);
                    }
                    return;
                }

                case hsm::ResponseStatus::PinBlocked:
                    goTo(State::PinBlocked);
                    return;

                default:
                    LOG_E(TAG, "verifyPin unexpected status=%s",
                          hsm::statusName(o.base.status));
                    goTo(State::Error);
                    return;
            }
        }

        static void tick_ChallengeSign()
        {
            // The sign call blocks up to 35 s for the user touch.
            // While blocked, usbHostIsConnected() can't change
            // (the call holds the exchange mutex). On return we
            // check connection again before transitioning.

            hsm::SignOutcome o = hsm::sign(app::TOKEN_KEY_SLOT, s_challenge);

            if (!hsm::usbHostIsConnected())
            {
                goTo(State::Idle);
                return;
            }

            if (o.base.usb != hsm::UsbResult::Ok)
            {
                LOG_W(TAG, "sign usb=%s", hsm::usbResultName(o.base.usb));
                goTo(State::Error);
                return;
            }
            if (o.base.status == hsm::ResponseStatus::Ok)
            {
                std::memcpy(s_signature, o.signature, hsm::SIGNATURE_LEN);
                goTo(State::VerifyingSig);
                return;
            }
            if (o.base.status == hsm::ResponseStatus::TouchTimeout ||
                o.base.status == hsm::ResponseStatus::PinRequired)
            {
                goTo(State::Denied);
                return;
            }
            LOG_E(TAG, "sign unexpected status=%s", hsm::statusName(o.base.status));
            goTo(State::Error);
        }

        static void tick_VerifyingSig()
        {
            const bool ok = crypto::ecdsaP256Verify(s_user.pubkey,
                                                    s_challenge,
                                                    s_signature);
            if (ok)
            {
                goTo(State::Granted);
            }
            else
            {
                goTo(State::Denied);
            }
        }

        static void tick_terminal_after(State terminal_state)
        {
            // Generic handler for Granted / Denied / PinBlocked /
            // TokenUnknown final states : wait RESULT_DISPLAY_MS,
            // then return to Idle. Earlier exit on token unplug for
            // Granted / Denied so the next user can start quickly.
            (void)terminal_state;
            if ((millis() - s_state_since_ms) >= app::RESULT_DISPLAY_MS)
            {
                goTo(State::Idle);
            }
        }

        static void tick_Error()
        {
            // Two-second lingering "Erreur" screen, then Idle.
            if ((millis() - s_state_since_ms) >= app::RESULT_DISPLAY_MS)
            {
                goTo(State::Idle);
            }
        }
    }   // anonymous namespace

    // ---------------------------------------------------------------
    // Public API
    // ---------------------------------------------------------------

    bool appBegin()
    {
        // Init order matters : LCD first so we can show errors visually
        // if downstream init fails. Then peripherals. Then USB host
        // last because it's the slowest to install.

        if (!ui::lcdBegin())
        {
            // No LCD : we can still continue with Serial logs only.
            LOG_E(TAG, "LCD init failed, continuing without LCD");
        }
        ui::lcdShow(ui::LcdScreen::Booting);

        ui::numpadBegin();
        io::relayBegin();
        net::wifiBegin();
        net::logBufferBegin();

        LOG_I(TAG, "pubkey store has %u user(s)", (unsigned)s_store.count());

        if (!hsm::usbHostBegin())
        {
            LOG_E(TAG, "USB host init failed");
            ui::lcdShow(ui::LcdScreen::Error, 0xE1);
            return false;
        }

        s_state = State::Idle;
        s_state_since_ms = millis();
        enter_Idle();
        return true;
    }

    void appTick()
    {
        // Relay auto-close is handled here, irrespective of FSM state.
        io::relayTick();

        switch (s_state)
        {
            case State::Idle:             tick_Idle();             break;
            case State::IdentifyingToken: tick_IdentifyingToken(); break;
            case State::TokenUnknown:     tick_TokenUnknown();     break;
            case State::EnterPin:         tick_EnterPin();         break;
            case State::VerifyingPin:     tick_VerifyingPin();     break;
            case State::ChallengeSign:    tick_ChallengeSign();    break;
            case State::VerifyingSig:     tick_VerifyingSig();     break;
            case State::Granted:          tick_terminal_after(s_state); break;
            case State::Denied:           tick_terminal_after(s_state); break;
            case State::PinBlocked:       tick_terminal_after(s_state); break;
            case State::Error:            tick_Error();            break;
        }
    }

    State appCurrentState()
    {
        return s_state;
    }

    const char* appStateName(State s)
    {
        switch (s)
        {
            case State::Idle:             return "Idle";
            case State::IdentifyingToken: return "IdentifyingToken";
            case State::TokenUnknown:     return "TokenUnknown";
            case State::EnterPin:         return "EnterPin";
            case State::VerifyingPin:     return "VerifyingPin";
            case State::ChallengeSign:    return "ChallengeSign";
            case State::VerifyingSig:     return "VerifyingSig";
            case State::Granted:          return "Granted";
            case State::Denied:           return "Denied";
            case State::PinBlocked:       return "PinBlocked";
            case State::Error:            return "Error";
        }
        return "?";
    }
}
