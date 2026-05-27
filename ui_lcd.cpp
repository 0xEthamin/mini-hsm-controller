// ui_lcd.cpp

#include "ui_lcd.h"
#include "app_config.h"
#include "util_log.h"

#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <cstdio>
#include <cstring>

namespace ui
{
    namespace
    {
        static const char* TAG = "lcd";

        // We new the LCD on first call. It is not constructible at
        // global scope because LiquidCrystal_I2C's constructor touches
        // Wire which is itself a global with init order issues.
        // A static-storage object created lazily avoids that pitfall.

        static LiquidCrystal_I2C* s_lcd = nullptr;
        static bool s_ready = false;

        static void ensure_constructed()
        {
            if (s_lcd == nullptr)
            {
                s_lcd = new LiquidCrystal_I2C(app::LCD_I2C_ADDR,
                                              app::LCD_COLS,
                                              app::LCD_ROWS);
            }
        }

        // Write a centered string on a given row. Truncates if too long.

        static void print_centered(uint8_t row, const char* text)
        {
            if (!s_ready)
            {
                return;
            }
            const size_t len = strlen(text);
            uint8_t col = 0;
            if (len < app::LCD_COLS)
            {
                col = (app::LCD_COLS - len) / 2;
            }
            // Pad left
            s_lcd->setCursor(0, row);
            for (uint8_t i = 0; i < col; i = i + 1)
            {
                s_lcd->print(' ');
            }
            s_lcd->print(text);
            // Pad right
            for (size_t i = col + len; i < app::LCD_COLS; i = i + 1)
            {
                s_lcd->print(' ');
            }
        }

        // Two-line shortcut.

        static void print_two_lines(const char* line0, const char* line1)
        {
            print_centered(0, line0);
            print_centered(1, line1 == nullptr ? "" : line1);
        }
    }

    bool lcdBegin()
    {
        ensure_constructed();

        // LiquidCrystal_I2C::init() does not return a status. We probe
        // the bus first via Wire to fail explicitly if the backpack
        // is missing or has the wrong address.

        Wire.begin();
        Wire.beginTransmission(app::LCD_I2C_ADDR);
        const uint8_t err = Wire.endTransmission();
        if (err != 0)
        {
            LOG_E(TAG, "no ACK at 0x%02X (err=%u)", (unsigned)app::LCD_I2C_ADDR,
                  (unsigned)err);
            s_ready = false;
            return false;
        }

        s_lcd->init();
        s_lcd->backlight();
        s_lcd->clear();
        s_ready = true;
        LOG_I(TAG, "LCD ready");
        return true;
    }

    void lcdClear()
    {
        if (!s_ready) return;
        s_lcd->clear();
    }

    void lcdPrintAt(uint8_t col, uint8_t row, const char* text)
    {
        if (!s_ready) return;
        s_lcd->setCursor(col, row);
        s_lcd->print(text);
    }

    void lcdShow(LcdScreen screen, int arg)
    {
        if (!s_ready) return;

        char line0[app::LCD_COLS + 1];
        char line1[app::LCD_COLS + 1];
        line0[0] = '\0';
        line1[0] = '\0';

        switch (screen)
        {
            case LcdScreen::Booting:
                print_two_lines("Mini-HSM", "Booting...");
                return;

            case LcdScreen::WaitingForToken:
                print_two_lines("Presentez votre", "token USB");
                return;

            case LcdScreen::TokenUnknown:
                print_two_lines("Token inconnu", "Retirez le token");
                return;

            case LcdScreen::EnterPin:
            {
                // arg = number of digits already typed (0..4). Render
                // the masked PIN as "* * * *" with grey dots for
                // unfilled. We use space + asterisk for readability.
                std::snprintf(line0, sizeof(line0), "Entrez PIN");
                const int n = (arg < 0) ? 0 : (arg > 4 ? 4 : arg);
                int p = 0;
                for (int i = 0; i < 4; i = i + 1)
                {
                    line1[p] = (i < n) ? '*' : '_';
                    p = p + 1;
                    line1[p] = ' ';
                    p = p + 1;
                }
                line1[p] = '\0';
                print_two_lines(line0, line1);
                return;
            }

            case LcdScreen::PinVerifying:
                print_two_lines("Verification...", "");
                return;

            case LcdScreen::PinWrong:
                std::snprintf(line1, sizeof(line1), "%d essais restants", arg);
                print_two_lines("PIN incorrect", line1);
                return;

            case LcdScreen::PinBlocked:
                print_two_lines("PIN bloque", "Contactez admin");
                return;

            case LcdScreen::PressButton:
                print_two_lines("Appuyez sur le", "bouton du token");
                return;

            case LcdScreen::Signing:
                print_two_lines("Verification...", "");
                return;

            case LcdScreen::Granted:
                print_two_lines("Acces autorise", "");
                return;

            case LcdScreen::Denied:
                print_two_lines("Acces refuse", "");
                return;

            case LcdScreen::Error:
                std::snprintf(line1, sizeof(line1), "code 0x%02X", arg & 0xFF);
                print_two_lines("Erreur", line1);
                return;
        }
    }
}
