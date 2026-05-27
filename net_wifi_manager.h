// net_wifi_manager.h
//
// BONUS / STUB. Will connect to a WiFi network, retry on disconnect,
// and expose isConnected() for other modules to gate their work.
// For Stage 2 / 3 this module is a no-op : isConnected() always
// returns false. The state machine reads only isConnected() and so
// behaves transparently whether the bonus is wired up or not.

#pragma once

namespace net
{
    // Idempotent. In stub mode does nothing and returns true.

    bool wifiBegin();

    // Always returns false in stub mode.

    bool wifiIsConnected();
}
