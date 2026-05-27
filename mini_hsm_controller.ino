// mini_hsm_controller.ino
//
// Door controller for the mini-HSM open-source project.
// Hackathon Maker Days 2026, Garage Isep.
//
// Entry point only. All logic lives in the per-module files :
//   - hsm_*       : USB-HID protocol, token client
//   - ui_*        : LCD, numpad
//   - io_*        : relay, RNG
//   - crypto_*    : ECDSA P-256 verification
//   - storage_*   : pubkey store
//   - net_*       : WiFi / log buffer (stubs in Stage 3)
//   - app_*       : config, FSM
//
// IMPORTANT : with USB CDC On Boot disabled (required for USB host),
// Serial output flows over UART0 (D0/D1). The Arduino-ESP32 core
// automatically remaps `Serial` to UART0 when CDC is off, so all
// our calls to Serial.* end up on the USB-TTL adapter.

#include <Arduino.h>
#include "util_log.h"
#include "app_state.h"

static const char* TAG = "main";

void setup()
{
    // UART0 on D0/D1. With CDC disabled, the core remaps Serial to
    // Serial0 = UART0 automatically. We just call Serial.begin().

    Serial.begin(115200);
    delay(1500);

    Serial.println();
    Serial.println("============================================");
    Serial.println("Mini-HSM Controller");
    Serial.println("Hackathon Maker Days 2026 - Garage Isep");
    Serial.println("============================================");

    if (!app::appBegin())
    {
        LOG_E(TAG, "FATAL : appBegin failed, halting");
        while (true)
        {
            delay(1000);
        }
    }

    LOG_I(TAG, "boot complete");
}

void loop()
{
    app::appTick();
    delay(5);
}
