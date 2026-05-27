// app_config.h
//
// Single source of truth for hardware pin assignments, timeouts, and
// behaviour constants. ANY tweak you would do during integration goes
// here, not in the modules. The rest of the firmware reads from this
// file and nothing else for these values.
//
// Convention : all pin numbers are Arduino logical names (D0..D13,
// A0..A7) unless a comment says otherwise.

#pragma once

#include <cstdint>

namespace app
{
    // -----------------------------------------------------------------
    // LCD (I2C 2x16, PCF8574 backpack)
    // -----------------------------------------------------------------
    //
    // The Nano ESP32 default I2C is on A4 (SDA) / A5 (SCL). We use it
    // as-is.
    //
    // Most PCF8574 backpacks ship with address 0x27. Some clones use
    // 0x3F. If you get a blank display, flip this value.

    constexpr uint8_t  LCD_I2C_ADDR = 0x27;
    constexpr uint8_t  LCD_COLS     = 16;
    constexpr uint8_t  LCD_ROWS     = 2;

    // -----------------------------------------------------------------
    // 4x4 numpad matrix
    // -----------------------------------------------------------------
    //
    // 4 ROWS as inputs with internal pull-up.
    // 4 COLS as outputs, driven LOW one at a time during scan.
    //
    // Layout (standard 4x4 phone style) :
    //     col0 col1 col2 col3
    // row0   1    2    3    A
    // row1   4    5    6    B
    // row2   7    8    9    C
    // row3   *    0    #    D
    //
    // We use A/B/C/D as application-specific keys later if needed.
    // For now : digits feed the PIN, '#' validates, '*' clears.
    //
    // Pin assignments below are placeholders. Adjust them to the actual
    // wiring on your breadboard. They must be GPIOs that support
    // INPUT_PULLUP and digital I/O. On Nano ESP32 almost all D pins
    // qualify.

    constexpr uint8_t  NUMPAD_ROW_PINS[4] = { 2, 3, 4, 5 };       // D2..D5
    constexpr uint8_t  NUMPAD_COL_PINS[4] = { 6, 7, 8, 9 };       // D6..D9
    constexpr uint32_t NUMPAD_DEBOUNCE_MS = 20;

    // -----------------------------------------------------------------
    // Relay (drives the 12V electric strike via a opto-isolated module)
    // -----------------------------------------------------------------
    //
    // Active-HIGH or active-LOW depends on the relay module. Most cheap
    // 1-channel modules are active-LOW : you pull the IN line LOW to
    // energise the coil. Confirm with the module's datasheet ; if the
    // relay clicks when you do not want it to, flip RELAY_ACTIVE_HIGH.

    constexpr uint8_t  RELAY_PIN          = 10;     // D10
    constexpr bool     RELAY_ACTIVE_HIGH  = false;  // most modules : LOW = relay closed
    constexpr uint32_t RELAY_OPEN_MS      = 3000;   // door unlocked for 3 s

    // -----------------------------------------------------------------
    // Application timeouts and limits
    // -----------------------------------------------------------------

    // Number of WRONG-PIN attempts the controller tolerates in one
    // session before going back to Idle. The TOKEN has its own
    // independent counter (anti-brute-force in the ATECC) ; this
    // controller-side counter is just to avoid frustrating the user.

    constexpr uint8_t  MAX_PIN_ATTEMPTS = 3;

    // After this much idle time on the PIN entry screen we drop back
    // to Idle (token still plugged but user walked away).

    constexpr uint32_t PIN_ENTRY_TIMEOUT_MS = 30000;

    // Time the LCD lingers on the "Acces autorise" / "Acces refuse"
    // message before returning to Idle.

    constexpr uint32_t RESULT_DISPLAY_MS = 2000;

    // -----------------------------------------------------------------
    // HSM token interaction
    // -----------------------------------------------------------------

    // Slot number where the door-controller key lives on the token.
    // Changeable here so we can swap to slot 2 later without touching
    // any other file.

    constexpr uint8_t  TOKEN_KEY_SLOT = 0;
}
