// Copyright (c) The ELITE developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit.

#include <crypto/falcon.h>

#include <oqs/oqs.h>

#include <boost/test/unit_test.hpp>

#include <array>
#include <vector>

BOOST_AUTO_TEST_SUITE(falcon_tests)

BOOST_AUTO_TEST_CASE(falcon_padded_512_round_trip)
{
    std::vector<unsigned char> public_key;
    std::vector<unsigned char> secret_key;
    BOOST_REQUIRE(falcon::GenerateKeyPair(public_key, secret_key));
    BOOST_REQUIRE_EQUAL(public_key.size(), falcon::PUBLIC_KEY_SIZE);
    BOOST_REQUIRE_EQUAL(secret_key.size(), falcon::SECRET_KEY_SIZE);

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

    // The secret-key buffer is caller-owned; wipe it before releasing it.
    OQS_MEM_cleanse(secret_key.data(), secret_key.size());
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

BOOST_AUTO_TEST_SUITE_END()
