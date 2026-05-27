// net_wifi_manager.cpp
//
// STUB. Real impl will use WiFi.h from Arduino-ESP32. For now we
// leave the module empty so that the build still compiles.

#include "net_wifi_manager.h"
#include "util_log.h"

namespace net
{
    namespace
    {
        static const char* TAG = "wifi";
    }

    bool wifiBegin()
    {
        LOG_I(TAG, "stub : WiFi disabled");
        return true;
    }

    bool wifiIsConnected()
    {
        return false;
    }
}
