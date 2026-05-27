// crypto_ecdsa.h
//
// ECDSA P-256 signature verification, using mbedTLS (bundled with
// ESP-IDF). This is the only crypto operation the door controller
// performs : the token does the signing, we only check.
//
// Input formats :
//   - public key : 64 raw bytes = X || Y, big-endian, NOT prefixed
//     with the SEC1 0x04 byte. This matches the token's GetPubkey
//     response and the pubkey we hard-code in storage_static_pubkey.
//   - signature  : 64 raw bytes = R || S, big-endian. This matches
//     the token's Sign response.
//   - digest     : 32 bytes (SHA-256, but we accept any 32-byte
//     buffer ; the token treats its input as opaque).

#pragma once

#include <cstdint>
#include <cstddef>

namespace crypto
{
    // Returns true iff the signature is valid for the digest under
    // the given public key. Returns false on any internal error.

    bool ecdsaP256Verify
    (
        const uint8_t pubkey_xy[64],
        const uint8_t digest[32],
        const uint8_t signature_rs[64]
    );
}
