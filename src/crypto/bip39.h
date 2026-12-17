// Copyright (c) 2026 The Elitecoin developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit.

#ifndef BITCOIN_CRYPTO_BIP39_H
#define BITCOIN_CRYPTO_BIP39_H

#include <support/allocators/secure.h>

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace bip39 {
using SecureBytes = std::vector<unsigned char, secure_allocator<unsigned char>>;

/** Encode 128, 160, 192, 224, or 256 bits of entropy as an English BIP39 mnemonic. */
std::optional<std::string> EntropyToMnemonic(std::span<const unsigned char> entropy);

/** Decode and checksum-validate an English BIP39 mnemonic. */
std::optional<SecureBytes> MnemonicToEntropy(std::string_view mnemonic);

/**
 * Derive the 512-bit BIP39 seed using PBKDF2-HMAC-SHA512 (2048 rounds).
 * Both mnemonic and passphrase MUST already be Unicode NFKD-normalized UTF-8,
 * as required by BIP39. The mnemonic is checksum-validated before derivation.
 * The returned bytes use a secure allocator and are cleansed when released.
 */
std::optional<SecureBytes> MnemonicToSeed(std::string_view normalized_mnemonic,
                                          std::string_view normalized_passphrase);
} // namespace bip39

#endif // BITCOIN_CRYPTO_BIP39_H
