// storage_static_pubkey_store.cpp
//
// Hard-coded pubkey table for the demo. To add a user, paste their
// 32-byte X and 32-byte Y under the SECP256R1 curve in HEX, then
// run the firmware. To swap to a fully dynamic store, swap the
// constructor call in main_hsm_controller.ino.
//
// The pubkey hex below is Simon's, paired with the only HSM token we
// have for the hackathon :
//   X: 10BDF519E9E7560ABE30434F571047AF5F2D637A17D69FE567A714E9D5B79755
//   Y: 775D85ACD6693C70FE5376C473B7F0907F6D10F6C4A774FEBA53C03C8355419D

#include "storage_static_pubkey_store.h"
#include "util_log.h"

#include <cstring>

namespace storage
{
    namespace
    {
        static const char* TAG = "pkstore";

        // Static table. Add more entries as needed.
        // Layout : 64 raw bytes = X || Y big-endian.

        static const User TABLE[] =
        {
            {
                "Simon",
                {
                    // X (32 bytes)
                    0xCF, 0x29, 0x00, 0x1C, 0x0B, 0x29, 0x9C, 0xC8,
                    0x9A, 0x8B, 0x7C, 0x87, 0xA3, 0xFF, 0xB3, 0xDE,
                    0x2B, 0x03, 0xC9, 0x53, 0x32, 0xAF, 0x16, 0xF0,
                    0x71, 0x1A, 0xC4, 0x3C, 0x9D, 0x8A, 0x9E, 0xB5,
                    // Y (32 bytes)
                    0x45, 0x10, 0x61, 0x70, 0xAB, 0x2A, 0xBD, 0x8D,
                    0x03, 0xB8, 0x95, 0xE1, 0xFD, 0x06, 0xF8, 0xF5,
                    0x67, 0xB2, 0x92, 0xC3, 0x5B, 0xD7, 0x00, 0xB8,
                    0x94, 0x93, 0x92, 0x4B, 0xE3, 0x49, 0xB7, 0x32,
                },
            },
        };

        static constexpr size_t TABLE_SIZE = sizeof(TABLE) / sizeof(TABLE[0]);
    }

    bool StaticPubkeyStore::findByPubkey(const uint8_t pubkey[USER_PUBKEY_LEN],
                                         User& out)
    {
        for (size_t i = 0; i < TABLE_SIZE; i = i + 1)
        {
            if (std::memcmp(TABLE[i].pubkey, pubkey, USER_PUBKEY_LEN) == 0)
            {
                out = TABLE[i];
                LOG_I(TAG, "match : %s", TABLE[i].name);
                return true;
            }
        }
        LOG_W(TAG, "no match");
        return false;
    }

    size_t StaticPubkeyStore::count() const
    {
        return TABLE_SIZE;
    }
}
