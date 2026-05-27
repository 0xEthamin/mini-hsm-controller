// ui_lcd.h
//
// Thin wrapper around LiquidCrystal_I2C with a "show_state(...)" API
// that lets the FSM speak in terms of high-level intent instead of
// raw cursor positioning. The string content is centralised here so
// it can be changed in one place.
//
// All strings are pure ASCII. The HD44780 ROM does support a few
// accented characters but encoding them portably across firmware
// updates is more trouble than it's worth.

#pragma once

#include <cstdint>
#include <cstddef>

namespace ui
{
    enum class LcdScreen : uint8_t
    {
        Booting,              // "Booting..."
        WaitingForToken,      // "Presentez votre" / "  token USB"
        TokenUnknown,         // "Token inconnu" / "Retirez le token"
        EnterPin,             // "Entrez votre PIN" / "****"  (masked)
        PinVerifying,         // "Verification..."
        PinWrong,             // "PIN incorrect" / "N essais restants"
        PinBlocked,           // "PIN bloque" / "Contactez admin"
        PressButton,          // "Appuyez sur le" / "bouton du token"
        Signing,              // "Verification..."
        Granted,              // "Acces autorise" / ""
        Denied,               // "Acces refuse" / ""
        Error,                // "Erreur" / "<short code>"
    };

    // Initialise the LCD over I2C using the address / dimensions from
    // app_config.h. Returns false if the bus does not ACK.

    bool lcdBegin();

    // High-level UI : show one of the predefined screens. Optional
    // numeric argument is interpreted per-screen :
    //   PinWrong       -> number of tries remaining
    //   EnterPin       -> number of digits entered (0..4) for masking
    //   Error          -> a short error code byte to display
    // Other screens ignore the argument.

    void lcdShow(LcdScreen screen, int arg = 0);

    // Low-level helpers : useful for debug and for screens we have
    // not codified yet. Avoid using these from the FSM, prefer
    // adding a new LcdScreen entry.

    void lcdClear();
    void lcdPrintAt(uint8_t col, uint8_t row, const char* text);
}
