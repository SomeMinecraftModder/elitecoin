// Copyright (c) The ELITE developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit.

#include <crypto/falcon.h>
#include <script/falcon_sighash.h>
#include <script/interpreter.h>
#include <crypto/sha256.h>

#include <boost/test/unit_test.hpp>

#include <algorithm>
#include <array>
#include <utility>
#include <vector>

BOOST_AUTO_TEST_SUITE(falcon_tests)

BOOST_AUTO_TEST_CASE(falcon_padded_512_round_trip)
{
    std::vector<unsigned char> public_key;
    falcon::SecretKey secret_key;
    BOOST_REQUIRE(falcon::GenerateKeyPair(public_key, secret_key));
    BOOST_REQUIRE_EQUAL(public_key.size(), falcon::PUBLIC_KEY_SIZE);
    BOOST_REQUIRE_EQUAL(secret_key.Bytes().size(), falcon::SECRET_KEY_SIZE);

    const std::array<unsigned char, 23> message{
        'E','L','I','T','E',' ','F','a','l','c','o','n',' ','t','e','s','t',' ','m','s','g','!','!'
    };
    std::vector<unsigned char> signature(falcon::SIGNATURE_SIZE);
    std::size_t signature_size{0};

    BOOST_REQUIRE(falcon::Sign(signature, signature_size, message, secret_key));
    BOOST_REQUIRE_EQUAL(signature_size, falcon::SIGNATURE_SIZE);
    BOOST_CHECK(falcon::Verify(signature, message, public_key));

    auto altered_message = message;
    altered_message[0] ^= 1;
    BOOST_CHECK(!falcon::Verify(signature, altered_message, public_key));

    auto altered_signature = signature;
    altered_signature.back() ^= 1;
    BOOST_CHECK(!falcon::Verify(altered_signature, message, public_key));

    std::vector<unsigned char> truncated_signature(signature.begin(), signature.end() - 1);
    BOOST_CHECK(!falcon::Verify(truncated_signature, message, public_key));

    BOOST_CHECK(falcon::PublicKeyCommitment(public_key) != uint256{});
    BOOST_CHECK(falcon::PublicKeyCommitment(std::span<const unsigned char>{}) == uint256{});

    secret_key.Clear();
}

BOOST_AUTO_TEST_CASE(falcon_padded_512_rejects_wrong_key_sizes)
{
    const std::array<unsigned char, 4> message{1, 2, 3, 4};
    const std::array<unsigned char, 8> signature{};
    const std::array<unsigned char, 8> public_key{};
    BOOST_CHECK(!falcon::Verify(signature, message, public_key));

    std::array<unsigned char, falcon::SIGNATURE_SIZE> output{};
    std::size_t output_size{123};
    BOOST_CHECK(!falcon::Sign(output, output_size, message, public_key));
    BOOST_CHECK_EQUAL(output_size, 0);
}

BOOST_AUTO_TEST_CASE(falcon_transaction_sighash_commits_to_consensus_fields)
{
    CMutableTransaction mutable_tx;
    mutable_tx.version = 2;
    mutable_tx.nLockTime = 42;
    mutable_tx.vin.emplace_back(COutPoint{}, CScript{}, 0xfffffffe);
    mutable_tx.vout.emplace_back(10'000, CScript() << OP_TRUE);
    const CTransaction tx{mutable_tx};

    CTxOut spent_output{20'000, CScript() << OP_2};
    uint256 genesis;
    genesis.SetHex("0000000000000000000000000000000000000000000000000000000000001234");

    const uint256 digest = falcon::TransactionSignatureHash(tx, 0, spent_output, genesis);
    BOOST_CHECK_NE(digest, uint256{});

    auto changed_tx = mutable_tx;
    changed_tx.vout[0].nValue++;
    const CTransaction changed_output_tx{changed_tx};
    BOOST_CHECK_NE(digest, falcon::TransactionSignatureHash(changed_output_tx, 0, spent_output, genesis));

    changed_tx = mutable_tx;
    changed_tx.vin[0].nSequence--;
    const CTransaction changed_sequence_tx{changed_tx};
    BOOST_CHECK_NE(digest, falcon::TransactionSignatureHash(changed_sequence_tx, 0, spent_output, genesis));

    CTxOut changed_prevout{spent_output.nValue + 1, spent_output.scriptPubKey};
    BOOST_CHECK_NE(digest, falcon::TransactionSignatureHash(tx, 0, changed_prevout, genesis));

    uint256 other_genesis;
    other_genesis.SetHex("0000000000000000000000000000000000000000000000000000000000005678");
    BOOST_CHECK_NE(digest, falcon::TransactionSignatureHash(tx, 0, spent_output, other_genesis));

    BOOST_CHECK(!falcon::VerifyTransactionSignature(tx, 1, spent_output, genesis, {}, {}));
}

BOOST_AUTO_TEST_CASE(falcon_transaction_signature_verifies_against_transaction_digest)
{
    std::vector<unsigned char> public_key;
    falcon::SecretKey secret_key;
    BOOST_REQUIRE(falcon::GenerateKeyPair(public_key, secret_key));

    CMutableTransaction mutable_tx;
    mutable_tx.vin.emplace_back(COutPoint{}, CScript{}, 0xfffffffe);
    mutable_tx.vout.emplace_back(5'000, CScript() << OP_TRUE);
    const CTransaction tx{mutable_tx};
    const CTxOut spent_output{8'000, CScript() << OP_2};
    uint256 genesis;
    genesis.SetHex("0000000000000000000000000000000000000000000000000000000000001234");

    const uint256 digest = falcon::TransactionSignatureHash(tx, 0, spent_output, genesis);
    std::vector<unsigned char> signature(falcon::SIGNATURE_SIZE);
    std::size_t signature_size{0};
    BOOST_REQUIRE(falcon::Sign(signature, signature_size, MakeUCharSpan(digest), secret_key));
    BOOST_REQUIRE_EQUAL(signature_size, falcon::SIGNATURE_SIZE);
    BOOST_CHECK(falcon::VerifyTransactionSignature(tx, 0, spent_output, genesis, signature, public_key));

    auto changed_tx = mutable_tx;
    changed_tx.vout[0].nValue++;
    const CTransaction mutated{changed_tx};
    BOOST_CHECK(!falcon::VerifyTransactionSignature(mutated, 0, spent_output, genesis, signature, public_key));

    secret_key.Clear();
}

BOOST_AUTO_TEST_CASE(falcon_witness_enforces_shape_commitment_and_signature)
{
    std::vector<unsigned char> public_key;
    falcon::SecretKey secret_key;
    BOOST_REQUIRE(falcon::GenerateKeyPair(public_key, secret_key));

    CMutableTransaction mutable_tx;
    mutable_tx.vin.emplace_back(COutPoint{}, CScript{}, 0xfffffffe);
    mutable_tx.vout.emplace_back(4'000, CScript() << OP_TRUE);
    const CTransaction tx{mutable_tx};
    const CTxOut spent_output{7'000, CScript() << OP_2};
    uint256 genesis;
    genesis.SetHex("0000000000000000000000000000000000000000000000000000000000001234");

    const uint256 commitment = falcon::PublicKeyCommitment(public_key);
    const uint256 digest = falcon::TransactionSignatureHash(tx, 0, spent_output, genesis);
    std::vector<unsigned char> signature(falcon::SIGNATURE_SIZE);
    std::size_t signature_size{0};
    BOOST_REQUIRE(falcon::Sign(signature, signature_size, MakeUCharSpan(digest), secret_key));

    const std::vector<std::vector<unsigned char>> witness{signature, public_key};
    BOOST_CHECK(falcon::VerifyWitness(tx, 0, spent_output, genesis, witness, commitment));

    uint256 wrong_commitment;
    wrong_commitment.SetHex("0000000000000000000000000000000000000000000000000000000000009999");
    BOOST_CHECK(!falcon::VerifyWitness(tx, 0, spent_output, genesis, witness, wrong_commitment));

    const std::vector<std::vector<unsigned char>> extra_item{signature, public_key, {1}};
    BOOST_CHECK(!falcon::VerifyWitness(tx, 0, spent_output, genesis, extra_item, commitment));

    const std::vector<std::vector<unsigned char>> missing_key{signature};
    BOOST_CHECK(!falcon::VerifyWitness(tx, 0, spent_output, genesis, missing_key, commitment));

    auto altered_signature = signature;
    altered_signature[0] ^= 1;
    const std::vector<std::vector<unsigned char>> altered_witness{altered_signature, public_key};
    BOOST_CHECK(!falcon::VerifyWitness(tx, 0, spent_output, genesis, altered_witness, commitment));

    secret_key.Clear();
}

BOOST_AUTO_TEST_CASE(falcon_secret_key_raii_and_move_semantics)
{
    std::vector<unsigned char> public_key;
    falcon::SecretKey secret_key;
    BOOST_REQUIRE(falcon::GenerateKeyPair(public_key, secret_key));
    BOOST_REQUIRE(secret_key.IsValid());
    BOOST_REQUIRE_EQUAL(secret_key.Bytes().size(), falcon::SECRET_KEY_SIZE);

    falcon::SecretKey moved_secret{std::move(secret_key)};
    BOOST_CHECK(!secret_key.IsValid());
    BOOST_REQUIRE(moved_secret.IsValid());

    const std::array<unsigned char, 5> message{1, 3, 3, 7, 9};
    std::array<unsigned char, falcon::SIGNATURE_SIZE> signature{};
    std::size_t signature_size{0};
    BOOST_CHECK(falcon::Sign(signature, signature_size, message, moved_secret));
    BOOST_CHECK_EQUAL(signature_size, falcon::SIGNATURE_SIZE);
    BOOST_CHECK(falcon::Verify(signature, message, public_key));

    falcon::SecretKey empty_secret;
    signature.fill(0xff);
    signature_size = 99;
    BOOST_CHECK(!falcon::Sign(signature, signature_size, message, empty_secret));
    BOOST_CHECK_EQUAL(signature_size, 0);
    BOOST_CHECK(std::all_of(signature.begin(), signature.end(), [](unsigned char byte) { return byte == 0; }));

    moved_secret.Clear();
    BOOST_CHECK(!moved_secret.IsValid());
}


BOOST_AUTO_TEST_CASE(falcon_witness_v2_key_path_consensus_integration)
{
    std::vector<unsigned char> public_key;
    falcon::SecretKey secret_key;
    BOOST_REQUIRE(falcon::GenerateKeyPair(public_key, secret_key));

    CMutableTransaction mutable_tx;
    mutable_tx.vin.emplace_back(COutPoint{}, CScript{}, 0xfffffffe);
    mutable_tx.vout.emplace_back(5'000, CScript() << OP_TRUE);
    const CTransaction tx{mutable_tx};
    const CAmount amount{8'000};
    uint256 genesis;
    genesis.SetHex("0000000000000000000000000000000000000000000000000000000000001234");

    const uint256 commitment = falcon::PublicKeyCommitment(public_key);
    const std::vector<unsigned char> program(commitment.begin(), commitment.end());
    const CScript script_pub_key = CScript() << OP_2 << program;
    const CTxOut spent_output{amount, script_pub_key};
    const uint256 digest = falcon::TransactionSignatureHash(tx, 0, spent_output, genesis);

    std::vector<unsigned char> signature(falcon::SIGNATURE_SIZE);
    std::size_t signature_size{0};
    BOOST_REQUIRE(falcon::Sign(signature, signature_size, MakeUCharSpan(digest), secret_key));
    const std::vector<std::vector<unsigned char>> witness_items{signature, public_key};
    const CScriptWitness witness{witness_items};
    MutableTransactionSignatureChecker checker(&tx, 0, amount, MissingDataBehavior::FAIL, genesis);
    const script_verify_flags flags = SCRIPT_VERIFY_P2SH | SCRIPT_VERIFY_WITNESS | SCRIPT_VERIFY_FALCON;

    ScriptError error{SCRIPT_ERR_UNKNOWN_ERROR};
    BOOST_CHECK(VerifyScript(CScript{}, script_pub_key, &witness, flags, checker, &error));
    BOOST_CHECK_EQUAL(error, SCRIPT_ERR_OK);

    auto altered_signature = signature;
    altered_signature[0] ^= 1;
    const CScriptWitness bad_witness{std::vector<std::vector<unsigned char>>{altered_signature, public_key}};
    BOOST_CHECK(!VerifyScript(CScript{}, script_pub_key, &bad_witness, flags, checker, &error));

    const CScriptWitness extra_item{std::vector<std::vector<unsigned char>>{signature, public_key, {1}}};
    BOOST_CHECK(!VerifyScript(CScript{}, script_pub_key, &extra_item, flags, checker, &error));
    secret_key.Clear();
}

BOOST_AUTO_TEST_CASE(falcon_witness_v2_script_path_checkfalconsigverify)
{
    std::vector<unsigned char> public_key;
    falcon::SecretKey secret_key;
    BOOST_REQUIRE(falcon::GenerateKeyPair(public_key, secret_key));

    CMutableTransaction mutable_tx;
    mutable_tx.vin.emplace_back(COutPoint{}, CScript{}, 0xfffffffe);
    mutable_tx.vout.emplace_back(4'000, CScript() << OP_TRUE);
    const CTransaction tx{mutable_tx};
    const CAmount amount{7'000};
    uint256 genesis;
    genesis.SetHex("0000000000000000000000000000000000000000000000000000000000001234");

    const CScript witness_script = CScript() << OP_CHECKFALCONSIG << OP_VERIFY << OP_CHECKFALCONSIGVERIFY << OP_TRUE;
    uint256 script_hash;
    CSHA256().Write(witness_script.data(), witness_script.size()).Finalize(script_hash.begin());
    const std::vector<unsigned char> program(script_hash.begin(), script_hash.end());
    const CScript script_pub_key = CScript() << OP_2 << program;
    const CTxOut spent_output{amount, witness_script};
    const uint256 digest = falcon::TransactionSignatureHash(tx, 0, spent_output, genesis);

    std::vector<unsigned char> signature(falcon::SIGNATURE_SIZE);
    std::size_t signature_size{0};
    BOOST_REQUIRE(falcon::Sign(signature, signature_size, MakeUCharSpan(digest), secret_key));
    const std::vector<unsigned char> script_bytes(witness_script.begin(), witness_script.end());
    const CScriptWitness witness{std::vector<std::vector<unsigned char>>{signature, public_key, signature, public_key, script_bytes}};
    MutableTransactionSignatureChecker checker(&tx, 0, amount, MissingDataBehavior::FAIL, genesis);
    const script_verify_flags flags = SCRIPT_VERIFY_P2SH | SCRIPT_VERIFY_WITNESS | SCRIPT_VERIFY_FALCON;

    ScriptError error{SCRIPT_ERR_UNKNOWN_ERROR};
    BOOST_CHECK(VerifyScript(CScript{}, script_pub_key, &witness, flags, checker, &error));
    BOOST_CHECK_EQUAL(error, SCRIPT_ERR_OK);

    auto altered_signature = signature;
    altered_signature.back() ^= 1;
    const CScriptWitness bad_witness{std::vector<std::vector<unsigned char>>{signature, public_key, altered_signature, public_key, script_bytes}};
    BOOST_CHECK(!VerifyScript(CScript{}, script_pub_key, &bad_witness, flags, checker, &error));
    secret_key.Clear();
}

BOOST_AUTO_TEST_SUITE_END()
