// io_rng.cpp

#include "io_rng.h"
#include <Arduino.h>
#include "esp_random.h"

namespace io
{
    void rngFill(uint8_t* out, size_t len)
    {
        // esp_fill_random does the job in bulk and is the recommended
        // API on ESP-IDF 5. Falling back to a loop of esp_random() is
        // equivalent functionally but less efficient.
        esp_fill_random(out, len);
    }

    void rngChallenge(uint8_t out[32])
    {
        rngFill(out, 32);
    }
}
