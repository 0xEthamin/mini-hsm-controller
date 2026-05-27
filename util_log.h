// util_log.h
//
// Centralised log macros.
//
// We use plain `Serial`, not Serial0. The Arduino-ESP32 core remaps
// `Serial` automatically depending on the USB-CDC On Boot setting :
//   - CDC On  : Serial == USBSerial (USB-C native)
//   - CDC Off : Serial is #define'd to Serial0 = UART0 on D0/D1
// For our project, CDC is always Off (we need the PHY for USB host),
// so `Serial` ends up on UART0, routed to our USB-TTL adapter.
//
// Each macro prepends a one-letter level tag (I/W/E) and the module
// tag at runtime via printf. We do NOT use preprocessor string-literal
// concatenation, because module tags are declared as `const char*`
// variables, not as macros, and the preprocessor cannot glue those.

#pragma once

#include <Arduino.h>

#define LOG_RAW(level, tag, fmt, ...)                              \
    do {                                                           \
        Serial.printf("[%s/%s] " fmt "\n", level, tag, ##__VA_ARGS__); \
    } while (0)

#define LOG_I(tag, fmt, ...)  LOG_RAW("I", tag, fmt, ##__VA_ARGS__)
#define LOG_W(tag, fmt, ...)  LOG_RAW("W", tag, fmt, ##__VA_ARGS__)
#define LOG_E(tag, fmt, ...)  LOG_RAW("E", tag, fmt, ##__VA_ARGS__)

// Bare print helpers for blocks of bytes etc.

inline void log_hex(const uint8_t* buf, size_t len)
{
    for (size_t i = 0; i < len; i = i + 1)
    {
        if (buf[i] < 0x10)
        {
            Serial.print('0');
        }
        Serial.print(buf[i], HEX);
        if ((i + 1) % 32 == 0)
        {
            Serial.println();
        }
        else if ((i + 1) % 4 == 0)
        {
            Serial.print(' ');
        }
    }
    Serial.println();
}
