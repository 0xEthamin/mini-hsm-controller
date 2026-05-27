# mini_hsm_controller

Door controller firmware for the mini-HSM open-source project.
Hackathon Maker Days 2026, Garage Isep.

The controller talks to a custom USB-HID token (VID 0xCAFE / PID
0x1312) over a vendor-defined HID protocol. It asks for a PIN on a
4x4 numpad, requests a touch-and-sign on a random challenge,
verifies the ECDSA P-256 signature locally with mbedTLS, and on
success opens an electric strike via a relay.

## Hardware wiring

| Function          | Arduino Nano ESP32   | Note                              |
|-------------------|----------------------|-----------------------------------|
| USB host D+       | GPIO20 (USB-C native) | USB-A female pin 3                |
| USB host D-       | GPIO19 (USB-C native) | USB-A female pin 2                |
| USB host VBUS     | from buck 5V          | USB-A female pin 1, NOT from Arduino |
| LCD SDA           | A4                    | I2C default                       |
| LCD SCL           | A5                    | I2C default                       |
| Numpad row0..3    | D2, D3, D4, D5        | INPUT_PULLUP                      |
| Numpad col0..3    | D6, D7, D8, D9        | OUTPUT                            |
| Relay IN          | D10                   | active-LOW (typical opto module)  |
| USB-TTL RX        | D1 (TX0)              | for Serial logs                   |
| USB-TTL TX        | D0 (RX0)              | for Serial logs (input rarely used) |
| USB-TTL GND       | GND                   |                                   |

All pin assignments are centralised in `app_config.h`. Adjust there
to match your actual breadboard wiring.

## One-time Arduino IDE setup

1. Install Arduino IDE 2.x.
2. Boards Manager : install "esp32 by Espressif Systems" version 3.x.
3. Library Manager : install "LiquidCrystal I2C" by Frank de Brabander.
   See LIBRARIES.md.
4. Tools -> Board -> Arduino Nano ESP32.
5. Tools -> **USB CDC On Boot -> Disabled** (mandatory : we need the
   USB PHY for host mode).
6. Tools -> Core Debug Level -> Info.

## Flashing each iteration

With CDC disabled the regular COM port is gone. Use DFU :

1. Double-tap RESET on the Nano ESP32.
2. A "1-x USB DFU" port appears in Arduino IDE Tools -> Port.
3. Select it, upload (Ctrl+U).
4. After flash, the board boots into your firmware. Serial output
   flows over UART0 to the USB-TTL adapter (separate COM port).

## Reading Serial output

Open Arduino IDE Serial Monitor on the **USB-TTL COM port**, 115200
bauds, line ending Newline. Logs are tagged :
  [I/<module>] info
  [W/<module>] warning
  [E/<module>] error

## Module map

    hsm_protocol.h                    constants mirror of the Rust crate
    hsm_frame.{h,cpp}                 128-byte HID frame encode/decode
    hsm_usb_host.{h,cpp}              ESP-IDF USB host wrapper
    hsm_client.{h,cpp}                high-level token API

    ui_lcd.{h,cpp}                    LCD I2C, screen-state API
    ui_numpad.{h,cpp}                 4x4 matrix scan + debounce

    io_relay.{h,cpp}                  relay open with auto-close
    io_rng.{h,cpp}                    32-byte challenge generator

    crypto_ecdsa.{h,cpp}              mbedTLS P-256 verification

    storage_user.h                    User POD struct
    storage_pubkey_store.h            abstract interface
    storage_static_pubkey_store.*     compile-time table (current impl)

    net_wifi_manager.{h,cpp}          STUB (WiFi bonus)
    net_log_buffer.{h,cpp}            STUB (event log for backend)

    app_config.h                      pin map + timeouts (single source of truth)
    app_state.{h,cpp}                 FSM : Idle / EnterPin / ... / Granted
    util_log.h                        LOG_I/LOG_W/LOG_E macros over Serial0

    mini_hsm_controller.ino           tiny setup() + loop(), delegates to app_state

## Validation plan

The firmware integrates many subsystems. To debug, exercise them in
the following order :

1. **UART0** : after flash, do you see the boot banner on the USB-TTL
   COM port ? If not, fix wiring before anything else.
2. **USB host** : on boot, expect a `usb_host_install` success and
   "USB host stack up" line in Serial.
3. **LCD** : `Booting...` then `Presentez votre token` on the screen.
   If blank, check I2C address (0x27 vs 0x3F) in app_config.h.
4. **Numpad** : with no token plugged, switch the firmware temporarily
   to log every key pressed. (TODO : add a debug toggle.)
5. **Relay** : at boot, the relay should be closed (idle). When you
   reach Granted state it should click open.
6. **Token identification** : plug the token. Within ~1 s, the LCD
   should advance to `Entrez PIN` if the token's pubkey matches the
   one in `storage_static_pubkey_store.cpp`.
7. **PIN flow** : type 4 digits, press `#`. Expect Verification...
   then either `Acces autorise` (good PIN + good touch+sign) or
   `PIN incorrect N essais restants` or `Acces refuse` (touch
   timeout or signature mismatch).

## Style conventions

- Allman braces everywhere.
- ASCII only.
- C++ statements terminate with `;`. Prose / comments favour short
  sentences with `.` rather than long ones chained with semicolons.
- One module per concern. No god objects.
- All pin numbers, timeouts, and tunable values live in
  `app_config.h`. Do not hardcode them elsewhere.

## Recovery when the board is bricked

If a firmware deadlocks the board and double-tap RESET no longer
exposes a DFU port :
- Short B1 (BOOT) to GND.
- Press RESET.
- Release B1 once the board re-enumerates as DFU.
- Upload normally.
