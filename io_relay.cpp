// io_relay.cpp

#include "io_relay.h"
#include "app_config.h"
#include "util_log.h"

#include <Arduino.h>

namespace io
{
    namespace
    {
        static const char* TAG = "relay";

        static bool     s_open           = false;
        static uint32_t s_close_deadline = 0;

        static inline uint8_t active_level()
        {
            return app::RELAY_ACTIVE_HIGH ? HIGH : LOW;
        }

        static inline uint8_t idle_level()
        {
            return app::RELAY_ACTIVE_HIGH ? LOW : HIGH;
        }
    }

    bool relayBegin()
    {
        pinMode(app::RELAY_PIN, OUTPUT);
        digitalWrite(app::RELAY_PIN, idle_level());
        s_open = false;
        s_close_deadline = 0;
        LOG_I(TAG, "relay ready (pin=%u active_high=%d)",
              (unsigned)app::RELAY_PIN,
              (int)app::RELAY_ACTIVE_HIGH);
        return true;
    }

    void relayOpen(uint32_t duration_ms)
    {
        digitalWrite(app::RELAY_PIN, active_level());
        s_open = true;
        s_close_deadline = millis() + duration_ms;
        LOG_I(TAG, "open for %u ms", (unsigned)duration_ms);
    }

    void relayClose()
    {
        digitalWrite(app::RELAY_PIN, idle_level());
        if (s_open)
        {
            LOG_I(TAG, "close");
        }
        s_open = false;
        s_close_deadline = 0;
    }

    void relayTick()
    {
        if (s_open && (int32_t)(millis() - s_close_deadline) >= 0)
        {
            relayClose();
        }
    }

    bool relayIsOpen()
    {
        return s_open;
    }
}
