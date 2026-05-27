// ui_numpad.cpp
//
// Implementation notes :
//
// We scan COL by COL : drive COL[k] LOW, leave others HIGH, then read
// each ROW. A LOW reading on ROW[r] means the key (r, k) is pressed
// (because ROWs are pull-ups).
//
// Edge detection : we keep a "current_key" which is the key currently
// debounced as pressed (or NO_KEY). When the scanned-key changes and
// has been stable for NUMPAD_DEBOUNCE_MS, we update current_key. We
// only return a key from numpadPoll() the first time we see it
// freshly-pressed ; subsequent polls return NO_KEY until a release
// happens.

#include "ui_numpad.h"
#include "app_config.h"
#include "util_log.h"

#include <Arduino.h>

namespace ui
{
    namespace
    {
        static const char* TAG = "numpad";

        // Key mapping. KEYMAP[row][col] gives the character.

        static constexpr char KEYMAP[4][4] = {
            { '1', '2', '3', 'A' },
            { '4', '5', '6', 'B' },
            { '7', '8', '9', 'C' },
            { '*', '0', '#', 'D' },
        };

        // Debounce state.

        static char     s_stable_key      = NUMPAD_NO_KEY;
        static char     s_candidate_key   = NUMPAD_NO_KEY;
        static uint32_t s_candidate_since = 0;

        // Edge-detection : true the moment a new key becomes stable.

        static bool     s_fresh_edge      = false;

        // Scan once : return the key currently pressed, or NO_KEY.
        // Multi-key presses are not supported : we return the first key
        // we find in row-major order.

        static char scan_once()
        {
            for (uint8_t c = 0; c < 4; c = c + 1)
            {
                // Drive this column LOW, others HIGH.
                for (uint8_t cc = 0; cc < 4; cc = cc + 1)
                {
                    digitalWrite(app::NUMPAD_COL_PINS[cc], (cc == c) ? LOW : HIGH);
                }
                // Small settle delay so the line actually reaches LOW
                // through any wiring capacitance.
                delayMicroseconds(5);

                for (uint8_t r = 0; r < 4; r = r + 1)
                {
                    if (digitalRead(app::NUMPAD_ROW_PINS[r]) == LOW)
                    {
                        // Reset all columns HIGH before returning.
                        for (uint8_t cc = 0; cc < 4; cc = cc + 1)
                        {
                            digitalWrite(app::NUMPAD_COL_PINS[cc], HIGH);
                        }
                        return KEYMAP[r][c];
                    }
                }
            }
            // Idle : all columns HIGH.
            for (uint8_t cc = 0; cc < 4; cc = cc + 1)
            {
                digitalWrite(app::NUMPAD_COL_PINS[cc], HIGH);
            }
            return NUMPAD_NO_KEY;
        }
    }

    bool numpadBegin()
    {
        for (uint8_t r = 0; r < 4; r = r + 1)
        {
            pinMode(app::NUMPAD_ROW_PINS[r], INPUT_PULLUP);
        }
        for (uint8_t c = 0; c < 4; c = c + 1)
        {
            pinMode(app::NUMPAD_COL_PINS[c], OUTPUT);
            digitalWrite(app::NUMPAD_COL_PINS[c], HIGH);
        }
        s_stable_key = NUMPAD_NO_KEY;
        s_candidate_key = NUMPAD_NO_KEY;
        s_fresh_edge = false;
        LOG_I(TAG, "numpad ready");
        return true;
    }

    char numpadPoll()
    {
        const char raw = scan_once();
        const uint32_t now = millis();

        if (raw != s_candidate_key)
        {
            s_candidate_key = raw;
            s_candidate_since = now;
        }
        else
        {
            if ((now - s_candidate_since) >= app::NUMPAD_DEBOUNCE_MS)
            {
                if (s_candidate_key != s_stable_key)
                {
                    s_stable_key = s_candidate_key;
                    if (s_stable_key != NUMPAD_NO_KEY)
                    {
                        s_fresh_edge = true;
                    }
                }
            }
        }

        if (s_fresh_edge)
        {
            s_fresh_edge = false;
            return s_stable_key;
        }
        return NUMPAD_NO_KEY;
    }
}
