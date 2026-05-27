// crypto_ecdsa.cpp
//
// ECDSA P-256 verification on raw R||S signatures.
//
// We avoid poking at the private members of mbedtls_ecp_point (which
// requires the MBEDTLS_PRIVATE macro and is brittle across mbedTLS
// versions). Instead we use the public API mbedtls_ecp_point_read_binary,
// which expects the SEC1 "uncompressed point" format :
//   { 0x04, X[32], Y[32] } = 65 bytes
// We prepend 0x04 on the fly and feed our 64-byte raw pubkey through.

#include "crypto_ecdsa.h"
#include "util_log.h"

#include <mbedtls/ecdsa.h>
#include <mbedtls/ecp.h>
#include <mbedtls/bignum.h>
#include <cstring>

namespace crypto
{
    namespace
    {
        static const char* TAG = "ecdsa";
    }

    bool ecdsaP256Verify
    (
        const uint8_t pubkey_xy[64],
        const uint8_t digest[32],
        const uint8_t signature_rs[64]
    )
    {
        if (pubkey_xy == nullptr || digest == nullptr || signature_rs == nullptr)
        {
            return false;
        }

        mbedtls_ecp_group grp;
        mbedtls_ecp_point Q;
        mbedtls_mpi r;
        mbedtls_mpi s;

        mbedtls_ecp_group_init(&grp);
        mbedtls_ecp_point_init(&Q);
        mbedtls_mpi_init(&r);
        mbedtls_mpi_init(&s);

        bool ok = false;
        int rc = 0;

        rc = mbedtls_ecp_group_load(&grp, MBEDTLS_ECP_DP_SECP256R1);
        if (rc != 0)
        {
            LOG_E(TAG, "group_load rc=%d", rc);
            goto cleanup;
        }

        // Build the SEC1 uncompressed form : 0x04 || X || Y.

        {
            uint8_t sec1[65];
            sec1[0] = 0x04;
            std::memcpy(sec1 + 1, pubkey_xy, 64);

            rc = mbedtls_ecp_point_read_binary(&grp, &Q, sec1, sizeof(sec1));
            if (rc != 0)
            {
                LOG_E(TAG, "point_read_binary rc=%d", rc);
                goto cleanup;
            }
        }

        // Sanity check : Q must lie on the curve.

        rc = mbedtls_ecp_check_pubkey(&grp, &Q);
        if (rc != 0)
        {
            LOG_E(TAG, "check_pubkey rc=%d (point not on curve)", rc);
            goto cleanup;
        }

        // Load R and S as big-endian mpi.

        rc = mbedtls_mpi_read_binary(&r, signature_rs, 32);
        if (rc != 0)
        {
            LOG_E(TAG, "read R rc=%d", rc);
            goto cleanup;
        }
        rc = mbedtls_mpi_read_binary(&s, signature_rs + 32, 32);
        if (rc != 0)
        {
            LOG_E(TAG, "read S rc=%d", rc);
            goto cleanup;
        }

        // Verify.

        rc = mbedtls_ecdsa_verify(&grp, digest, 32, &Q, &r, &s);
        if (rc == 0)
        {
            ok = true;
        }
        else
        {
            LOG_W(TAG, "verify rc=%d (signature invalid)", rc);
        }

    cleanup:
        mbedtls_mpi_free(&r);
        mbedtls_mpi_free(&s);
        mbedtls_ecp_point_free(&Q);
        mbedtls_ecp_group_free(&grp);
        return ok;
    }
}
