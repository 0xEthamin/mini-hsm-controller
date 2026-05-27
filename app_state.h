// app_state.h
//
// Finite state machine for the door controller. Single-threaded :
// the main loop calls appStateTick() once per iteration and the FSM
// drives the LCD, numpad, USB client, crypto, and relay.
//
// State diagram (only the happy path drawn ; failure transitions
// always return to Idle after a RESULT_DISPLAY_MS interlude on
// Denied or PinBlocked or Error) :
//
//   Idle
//     | token plugged in
//     v
//   IdentifyingToken
//     | pubkey match
//     v
//   EnterPin <----+
//     | '#'      |
//     v          | wrong pin, retries left
//   VerifyingPin-+
//     | Ok
//     v
//   ChallengeSign
//     | signature received
//     v
//   VerifyingSig
//     | valid
//     v
//   Granted -> Idle  (after RESULT_DISPLAY_MS, relay opens for
//                     RELAY_OPEN_MS in parallel)

#pragma once

#include <cstdint>

namespace app
{
    enum class State : uint8_t
    {
        Idle,
        IdentifyingToken,
        EnterPin,
        VerifyingPin,
        ChallengeSign,
        VerifyingSig,
        Granted,
        Denied,
        PinBlocked,
        TokenUnknown,
        Error,
    };

    // One-time setup. Initialises LCD, numpad, relay, RNG, pubkey
    // store, USB host. Returns true on success ; on failure the
    // sketch halts with a fatal screen.

    bool appBegin();

    // Drives the state machine. Must be called repeatedly from
    // loop(). Non-blocking : each call does at most one transition
    // and a small amount of polling work.

    void appTick();

    // Inspection helpers for debug logging.

    State appCurrentState();
    const char* appStateName(State s);
}
