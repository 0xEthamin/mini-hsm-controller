// net_log_buffer.h
//
// BONUS / STUB. Ring buffer of structured access events. The FSM
// calls logBufferPush(event) on every Granted / Denied / Error
// outcome. When the WiFi bonus is implemented, a background task
// will pop events and POST them to the backend.
//
// For Stage 2 / 3 this is a no-op : push() drops on the floor.

#pragma once

#include <cstdint>

namespace net
{
    enum class EventKind : uint8_t
    {
        Granted = 0,
        Denied  = 1,
        Error   = 2,
    };

    struct AccessEvent
    {
        uint32_t  unix_time;        // 0 if no RTC, otherwise epoch seconds
        EventKind kind;
        char      user_name[16];    // empty if not identified
        uint8_t   detail;           // generic detail byte, kind-specific
    };

    bool logBufferBegin();

    // Non-blocking. Push an event. In stub mode the event is dropped.

    void logBufferPush(const AccessEvent& ev);
}
