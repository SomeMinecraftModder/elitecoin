// Copyright (c) The ELITE developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit.

#ifndef BITCOIN_CRYPTO_FALCON_H
#define BITCOIN_CRYPTO_FALCON_H

#include <cstddef>
#include <uint256.h>
#include <span>
#include <vector>

namespace falcon {

/**
 * Experimental Falcon-padded-512 profile from the Falcon round-3 submission.
 *
 * This is NOT FN-DSA/FIPS 206. The profile is deliberately named
 * Falcon-padded-512 because its signature encoding is fixed at 666 bytes.
 */
inline constexpr unsigned int PUBLIC_KEY_SIZE{897};
inline constexpr unsigned int SECRET_KEY_SIZE{1281};
inline constexpr unsigned int SIGNATURE_SIZE{666};

/** Generate a keypair using liboqs' system CSPRNG. Existing output buffers are cleared. */
[[nodiscard]] bool GenerateKeyPair(std::vector<unsigned char>& public_key,
                                   std::vector<unsigned char>& secret_key);

/** Securely wipe a caller-owned secret-key buffer. */
void ClearSecretKey(std::vector<unsigned char>& secret_key);

/** Return the versioned SHA-256 commitment to a canonical Falcon-padded-512 public key. */
[[nodiscard]] uint256 PublicKeyCommitment(std::span<const unsigned char> public_key);

/** Sign an arbitrary message. The caller must provide a 666-byte output buffer. */
[[nodiscard]] bool Sign(std::span<unsigned char> signature,
                        std::size_t& signature_size,
                        std::span<const unsigned char> message,
                        std::span<const unsigned char> secret_key);

/** Verify a Falcon-padded-512 signature. Invalid sizes and encodings fail closed. */
[[nodiscard]] bool Verify(std::span<const unsigned char> signature,
                          std::span<const unsigned char> message,
                          std::span<const unsigned char> public_key);

} // namespace falcon

#endif // BITCOIN_CRYPTO_FALCON_H
