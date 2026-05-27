// io_rng.h
//
// Random number generation. Wraps esp_random() which on the ESP32-S3
// is a true hardware RNG (NIST SP 800-90B compliant once WiFi or BLE
// is active for entropy). For our use case (32-byte challenge to be
// signed by the token) this is more than sufficient.

#pragma once

#include <cstdint>
#include <cstddef>

namespace io
{
    // Fill `out` with `len` cryptographically-strong random bytes.

    void rngFill(uint8_t* out, size_t len);

    // Convenience : generate a 32-byte challenge intended to be
    // signed by the token. Equivalent to rngFill(out, 32).

    void rngChallenge(uint8_t out[32]);
}
