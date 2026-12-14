// Copyright (c) The ELITE developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit.

#ifndef BITCOIN_SCRIPT_FALCON_SIGHASH_H
#define BITCOIN_SCRIPT_FALCON_SIGHASH_H

#include <primitives/transaction.h>
#include <uint256.h>

#include <cstdint>
#include <span>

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
