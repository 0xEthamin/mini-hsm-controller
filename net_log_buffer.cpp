// net_log_buffer.cpp
//
// STUB. Real impl will use a FreeRTOS queue + an HTTP-POST task.

#include "net_log_buffer.h"
#include "util_log.h"

namespace net
{
    namespace
    {
        static const char* TAG = "logbuf";
    }

    bool logBufferBegin()
    {
        LOG_I(TAG, "stub : log buffer disabled");
        return true;
    }

    void logBufferPush(const AccessEvent& ev)
    {
        // Stub : no-op. Still echo to local Serial0 so we get a trail
        // during development.
        const char* k = "?";
        switch (ev.kind)
        {
            case EventKind::Granted: k = "GRANTED"; break;
            case EventKind::Denied:  k = "DENIED";  break;
            case EventKind::Error:   k = "ERROR";   break;
        }
        LOG_I(TAG, "event %s user=%s detail=0x%02X", k, ev.user_name, ev.detail);
    }
}
