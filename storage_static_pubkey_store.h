// storage_static_pubkey_store.h
//
// Compile-time table of enrolled users. Useful for the demo and as a
// fallback when WiFi is not available. The pubkey is hard-coded here ;
// any change requires a reflash.

#pragma once

#include "storage_pubkey_store.h"

namespace storage
{
    class StaticPubkeyStore : public PubkeyStore
    {
        public:

        StaticPubkeyStore() = default;
        ~StaticPubkeyStore() override = default;

        bool findByPubkey(const uint8_t pubkey[USER_PUBKEY_LEN],
                          User& out) override;
        size_t count() const override;
    };
}
