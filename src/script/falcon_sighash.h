// Copyright (c) The ELITE developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit.

#ifndef BITCOIN_SCRIPT_FALCON_SIGHASH_H
#define BITCOIN_SCRIPT_FALCON_SIGHASH_H

#include <crypto/falcon.h>
#include <primitives/transaction.h>
#include <uint256.h>

#include <cstdint>
#include <span>
#include <vector>

namespace falcon {

/**
 * Compute the experimental ELITE Falcon transaction digest.
 *
 * The digest is domain-separated and commits to the chain genesis hash,
 * transaction version/locktime, input index, every input outpoint/sequence,
 * the spent output's amount and script, and every transaction output.
 *
 * This deliberately defines one fixed SIGHASH_ALL-like mode. It is not a
 * Bitcoin legacy/BIP143/BIP341 signature hash and must not be reused for
 * another signature scheme or chain.
 */
[[nodiscard]] uint256 TransactionSignatureHash(
    const CTransaction& tx,
    uint32_t input_index,
    const CTxOut& spent_output,
    const uint256& chain_genesis);

/**
 * Initial key-spend witness layout, in stack order:
 *   witness[0] = 666-byte Falcon-padded-512 signature
 *   witness[1] = 897-byte canonical Falcon-padded-512 public key
 *
 * The witness program is the 32-byte PublicKeyCommitment(public_key).
 * This helper performs strict shape/size checks before invoking Falcon.
 * It is not yet wired into the consensus script interpreter.
 */
inline constexpr std::size_t WITNESS_ITEM_COUNT{2};
inline constexpr std::size_t WITNESS_MAX_BYTES{SIGNATURE_SIZE + PUBLIC_KEY_SIZE};
inline constexpr std::size_t WITNESS_MAX_ITEM_BYTES{2'048};
inline constexpr std::size_t WITNESS_MAX_TOTAL_BYTES{10'000};

[[nodiscard]] bool VerifyWitness(
    const CTransaction& tx,
    uint32_t input_index,
    const CTxOut& spent_output,
    const uint256& chain_genesis,
    std::span<const std::vector<unsigned char>> witness,
    const uint256& witness_program);

/** Verify a Falcon-padded-512 signature over TransactionSignatureHash(). */
[[nodiscard]] bool VerifyTransactionSignature(
    const CTransaction& tx,
    uint32_t input_index,
    const CTxOut& spent_output,
    const uint256& chain_genesis,
    std::span<const unsigned char> signature,
    std::span<const unsigned char> public_key);

} // namespace falcon

#endif // BITCOIN_SCRIPT_FALCON_SIGHASH_H
