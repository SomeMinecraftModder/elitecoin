// Copyright (c) The ELITE developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit.

#include <script/falcon_sighash.h>

#include <crypto/falcon.h>
#include <hash.h>
#include <serialize.h>

#include <cassert>

namespace falcon {
namespace {
const HashWriter HASHER_ELITE_FALCON_SIGHASH{TaggedHash("ELITE/FalconSighash")};
} // namespace

uint256 TransactionSignatureHash(
    const CTransaction& tx,
    uint32_t input_index,
    const CTxOut& spent_output,
    const uint256& chain_genesis)
{
    // This function is called by validation code with an already range-checked
    // input index. Keep a defensive check here as well; invalid indices must
    // never produce a digest that could accidentally be signed.
    assert(input_index < tx.vin.size());
    if (input_index >= tx.vin.size()) return {};

    HashWriter writer{HASHER_ELITE_FALCON_SIGHASH};
    static constexpr uint8_t EPOCH{0};
    writer << EPOCH;
    writer << chain_genesis;
    writer << tx.version;
    writer << tx.nLockTime;
    writer << input_index;

    // Commit to the complete input set while intentionally excluding scriptSig
    // and witness data, which contain unlocking data and would be circular.
    writer << static_cast<uint32_t>(tx.vin.size());
    for (const auto& input : tx.vin) {
        writer << input.prevout;
        writer << input.nSequence;
    }

    // Commit to the amount and locking script of the output being spent.
    writer << spent_output.nValue;
    writer << spent_output.scriptPubKey;

    // Fixed SIGHASH_ALL semantics: every output is committed.
    writer << static_cast<uint32_t>(tx.vout.size());
    for (const auto& output : tx.vout) {
        writer << output;
    }

    return writer.GetSHA256();
}

bool VerifyWitness(
    const CTransaction& tx,
    uint32_t input_index,
    const CTxOut& spent_output,
    const uint256& chain_genesis,
    std::span<const std::vector<unsigned char>> witness,
    const uint256& witness_program)
{
    if (witness.size() != WITNESS_ITEM_COUNT) return false;

    const auto& signature = witness[0];
    const auto& public_key = witness[1];
    if (signature.size() != SIGNATURE_SIZE || public_key.size() != PUBLIC_KEY_SIZE) return false;
    if (signature.size() + public_key.size() > WITNESS_MAX_BYTES) return false;

    // Check the commitment before doing the expensive signature verification.
    if (PublicKeyCommitment(public_key) != witness_program) return false;

    return VerifyTransactionSignature(tx, input_index, spent_output, chain_genesis, signature, public_key);
}

bool VerifyTransactionSignature(
    const CTransaction& tx,
    uint32_t input_index,
    const CTxOut& spent_output,
    const uint256& chain_genesis,
    std::span<const unsigned char> signature,
    std::span<const unsigned char> public_key)
{
    if (input_index >= tx.vin.size()) return false;
    const uint256 digest = TransactionSignatureHash(tx, input_index, spent_output, chain_genesis);
    return Verify(signature, MakeUCharSpan(digest), public_key);
}

} // namespace falcon
