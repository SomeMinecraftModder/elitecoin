// Copyright (c) 2026 The Elitecoin developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit.

#include <boost/test/unit_test.hpp>

#include <crypto/bip39.h>
#include <util/strencodings.h>

#include <algorithm>
#include <array>
#include <string>
#include <utility>

BOOST_AUTO_TEST_SUITE(bip39_tests)

BOOST_AUTO_TEST_CASE(bip39_entropy_mnemonic_roundtrip)
{
    const std::array<unsigned char, 16> zero_entropy{};
    const auto mnemonic{bip39::EntropyToMnemonic(zero_entropy)};
    BOOST_REQUIRE(mnemonic);
    BOOST_CHECK_EQUAL(*mnemonic, "abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon about");
    const auto decoded{bip39::MnemonicToEntropy(*mnemonic)};
    BOOST_REQUIRE(decoded);
    const auto expected_entropy{ParseHex("00000000000000000000000000000000")};
    BOOST_CHECK(std::equal(decoded->begin(), decoded->end(), expected_entropy.begin(), expected_entropy.end()));

    const std::array<unsigned char, 32> max_entropy = [] {
        std::array<unsigned char, 32> value{};
        value.fill(0xff);
        return value;
    }();
    const auto long_mnemonic{bip39::EntropyToMnemonic(max_entropy)};
    BOOST_REQUIRE(long_mnemonic);
    const auto long_decoded{bip39::MnemonicToEntropy(*long_mnemonic)};
    BOOST_REQUIRE(long_decoded);
    BOOST_CHECK(std::equal(long_decoded->begin(), long_decoded->end(), max_entropy.begin(), max_entropy.end()));
}

BOOST_AUTO_TEST_CASE(bip39_supports_all_entropy_sizes)
{
    const std::array<std::pair<size_t, size_t>, 5> sizes{{
        {16, 12}, {20, 15}, {24, 18}, {28, 21}, {32, 24},
    }};
    for (const auto& [entropy_size, word_count] : sizes) {
        const std::vector<unsigned char> entropy(entropy_size, 0);
        const auto mnemonic{bip39::EntropyToMnemonic(entropy)};
        BOOST_REQUIRE(mnemonic);
        BOOST_CHECK_EQUAL(std::count(mnemonic->begin(), mnemonic->end(), ' ') + 1, word_count);

        const auto decoded{bip39::MnemonicToEntropy(*mnemonic)};
        BOOST_REQUIRE(decoded);
        BOOST_CHECK(std::equal(decoded->begin(), decoded->end(), entropy.begin(), entropy.end()));
    }
}

BOOST_AUTO_TEST_CASE(bip39_rejects_invalid_mnemonics)
{
    BOOST_CHECK(!bip39::MnemonicToEntropy("abandon abandon abandon"));
    BOOST_CHECK(!bip39::MnemonicToEntropy("abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon"));
    BOOST_CHECK(!bip39::MnemonicToEntropy("abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon invalidword"));

    // All words are valid English words, but the final word has invalid checksum bits.
    const std::string bad_checksum{"abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon above"};
    BOOST_CHECK(!bip39::MnemonicToEntropy(bad_checksum));
    BOOST_CHECK(!bip39::MnemonicToSeed(bad_checksum, "TREZOR"));

    const std::string valid_mnemonic{"abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon about"};
    BOOST_CHECK(!bip39::MnemonicToEntropy(" " + valid_mnemonic));
    BOOST_CHECK(!bip39::MnemonicToEntropy(valid_mnemonic + " "));
    std::string repeated_separator{valid_mnemonic};
    repeated_separator.insert(repeated_separator.find(' '), 1, ' ');
    BOOST_CHECK(!bip39::MnemonicToEntropy(repeated_separator));
    BOOST_CHECK(!bip39::MnemonicToSeed(repeated_separator, "TREZOR"));
}

BOOST_AUTO_TEST_CASE(bip39_seed_vector)
{
    const std::string mnemonic{"abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon about"};
    const auto seed{bip39::MnemonicToSeed(mnemonic, "TREZOR")};
    BOOST_REQUIRE(seed);
    const auto expected_seed{ParseHex("c55257c360c07c72029aebc1b53c05ed0362ada38ead3e3e9efa3708e53495531f09a6987599d18264c1e1c92f2cf141630c7a3c4ab7c81b2f001698e7463b04")};
    BOOST_CHECK(std::equal(seed->begin(), seed->end(), expected_seed.begin(), expected_seed.end()));
}

BOOST_AUTO_TEST_CASE(bip39_unicode_passphrase_seed_vector)
{
    const std::string mnemonic{"abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon about"};
    // U+00E9 decomposes to U+0065 U+0301 under NFKD. The low-level API expects
    // the normalized UTF-8 bytes that the Qt recovery boundary supplies.
    const std::string normalized_passphrase{"e\xCC\x81"};
    const auto seed{bip39::MnemonicToSeed(mnemonic, normalized_passphrase)};
    BOOST_REQUIRE(seed);
    const auto expected_seed{ParseHex("f37f8652bf7004d4bd4ba7702e70e647f54965758656423dde58d64fa725c1e8be1b0416864e10f714c0730e46f9676079b4fd4f72fcf0c09a120ae65589c091")};
    BOOST_CHECK(std::equal(seed->begin(), seed->end(), expected_seed.begin(), expected_seed.end()));
}

BOOST_AUTO_TEST_SUITE_END()
