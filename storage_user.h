// storage_user.h
//
// Plain-old-data representation of an enrolled user. Persistent
// stores convert to/from this struct.

#pragma once

#include <cstdint>
#include <cstddef>

namespace storage
{
    constexpr size_t USER_NAME_MAX = 16;    // includes terminating NUL
    constexpr size_t USER_PUBKEY_LEN = 64;  // X || Y raw, 32+32 big-endian

    struct User
    {
        char    name[USER_NAME_MAX];
        uint8_t pubkey[USER_PUBKEY_LEN];
    };
}
