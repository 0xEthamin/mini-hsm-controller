// io_relay.h
//
// Drives the electric strike via an opto-isolated relay module.
//
// The API is fully non-blocking. relayOpen(ms) energises the coil
// for `ms` milliseconds. relayTick() must be called periodically
// from the main loop to handle the auto-close once the deadline
// passes. We do not use a timer / FreeRTOS task for this : the main
// loop already runs at >50 Hz and ms-level precision is more than
// enough for opening a door.

#pragma once

#include <cstdint>

namespace io
{
    bool relayBegin();

    // Energise the relay for `duration_ms` milliseconds. If the relay
    // is already open, the deadline is reset to now + duration_ms.

    void relayOpen(uint32_t duration_ms);

    // Force the relay closed immediately, regardless of the pending
    // deadline.

    void relayClose();

    // Must be called from the main loop. Closes the relay if its
    // open-deadline has passed.

    void relayTick();

    // Inspection helpers.

    bool relayIsOpen();
}
