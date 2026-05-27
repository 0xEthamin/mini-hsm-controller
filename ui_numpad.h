// ui_numpad.h
//
// 4x4 keypad matrix driver. Non-blocking polling : the FSM calls
// numpadPoll() once per main-loop iteration and gets back either
// NoKey or the character of a freshly-pressed key (single edge).
//
// Debouncing : a key has to be stably pressed for NUMPAD_DEBOUNCE_MS
// before it is reported. Releases are also debounced so we do not
// emit phantom presses while the contact bounces back open.
//
// Pin assignments come from app_config.h. ROW pins are configured
// INPUT_PULLUP. COL pins are configured OUTPUT, idle HIGH, pulled
// LOW one at a time during scan.

#pragma once

#include <cstdint>

namespace ui
{
    // Special return values for numpadPoll().
    // Anything else is the raw ASCII character of the key.

    constexpr char NUMPAD_NO_KEY = '\0';

    // Initialise the pins. Idempotent. Returns true.

    bool numpadBegin();

    // Non-blocking : returns a freshly pressed key once and only once,
    // or NUMPAD_NO_KEY if no new key edge has fired since the last call.
    //
    // The mapping is :
    //   1 2 3 A
    //   4 5 6 B
    //   7 8 9 C
    //   * 0 # D
    //
    // ROW order in app_config.h must match the physical wiring : row 0
    // is the topmost row (1/2/3/A). Same for columns left-to-right.

    char numpadPoll();
}
