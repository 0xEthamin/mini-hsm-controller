// storage_pubkey_store.h
//
// Abstract interface for the pubkey store. The door controller uses
// only this interface ; concrete implementations live in
// storage_static_pubkey_store.{h,cpp} (compile-time table) and
// storage_http_pubkey_store.{h,cpp} (BONUS, fetched over WiFi).
//
// Lookup is by full pubkey : the token's GetPubkey response is matched
// against each entry's pubkey field. If a match is found, the user
// struct is returned and the FSM proceeds to PIN entry. If none
// matches, the FSM rejects the token.
//
// Future extensions (enroll / revoke) are deliberately not in this
// minimal interface ; they can be added later without breaking the
// FSM call sites.

#pragma once

#include "storage_user.h"

namespace storage
{
    class PubkeyStore
    {
        public:

        virtual ~PubkeyStore() = default;

        // Look up by full pubkey. On match, fills `out` with a copy
        // of the matched entry and returns true. On miss, returns
        // false without touching `out`.

        virtual bool findByPubkey(const uint8_t pubkey[USER_PUBKEY_LEN],
                                  User& out) = 0;

        // Number of currently enrolled users. Used for diagnostic
        // logging at boot.

        virtual size_t count() const = 0;
    };
}
