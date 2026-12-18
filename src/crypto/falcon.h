// Copyright (c) The ELITE developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit.

#ifndef BITCOIN_CRYPTO_FALCON_H
#define BITCOIN_CRYPTO_FALCON_H

#include <cstddef>
#include <array>
#include <span>
#include <uint256.h>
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

/**
 * Owns Falcon private key material and wipes it on destruction.
 *
 * The type is intentionally non-copyable to avoid accidental secret-key
 * duplication. Move operations wipe the source object.
 */
class SecretKey
{
private:
    std::array<unsigned char, SECRET_KEY_SIZE> m_bytes{};
    bool m_valid{false};

public:
    SecretKey() = default;
    ~SecretKey();

    SecretKey(const SecretKey&) = delete;
    SecretKey& operator=(const SecretKey&) = delete;

    SecretKey(SecretKey&& other) noexcept;
    SecretKey& operator=(SecretKey&& other) noexcept;

    [[nodiscard]] bool IsValid() const noexcept { return m_valid; }
    [[nodiscard]] std::span<const unsigned char> Bytes() const noexcept
    {
        return m_valid ? std::span<const unsigned char>{m_bytes} : std::span<const unsigned char>{};
    }

    /** Explicitly wipe this key before its owner goes out of scope. */
    void Clear() noexcept;

    friend bool GenerateKeyPair(std::vector<unsigned char>& public_key, SecretKey& secret_key);
};

/** Generate a keypair using liboqs' system CSPRNG and RAII secret-key storage. */
[[nodiscard]] bool GenerateKeyPair(std::vector<unsigned char>& public_key, SecretKey& secret_key);

/**
 * Compatibility API for callers that manage their own buffers.
 * Prefer SecretKey: it guarantees wiping on every exit path.
 */
[[nodiscard]] bool GenerateKeyPair(std::vector<unsigned char>& public_key,
                                   std::vector<unsigned char>& secret_key);

/** Securely wipe a caller-owned secret-key buffer. */
void ClearSecretKey(std::vector<unsigned char>& secret_key);

/** Return the versioned SHA-256 commitment to a canonical Falcon-padded-512 public key. */
[[nodiscard]] uint256 PublicKeyCommitment(std::span<const unsigned char> public_key);

/** Sign an arbitrary message with an RAII-owned secret key. */
[[nodiscard]] bool Sign(std::span<unsigned char> signature,
                        std::size_t& signature_size,
                        std::span<const unsigned char> message,
                        const SecretKey& secret_key);

/** Compatibility API for callers that manage their own secret-key buffers. */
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
