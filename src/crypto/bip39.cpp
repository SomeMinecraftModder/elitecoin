// Copyright (c) 2026 The Elitecoin developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit.

#include <crypto/bip39.h>

#include <crypto/bip39_english.h>
#include <crypto/hmac_sha512.h>
#include <crypto/sha256.h>
#include <support/cleanse.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

namespace bip39 {
namespace {
constexpr size_t WORD_BITS{11};
constexpr size_t CHECKSUM_BITS_PER_ENTROPY_BIT{32};
constexpr size_t SEED_SIZE{64};
constexpr unsigned int PBKDF2_ROUNDS{2048};

bool ValidEntropySize(size_t size)
{
    return size == 16 || size == 20 || size == 24 || size == 28 || size == 32;
}

std::vector<std::string_view> SplitWords(std::string_view mnemonic)
{
    std::vector<std::string_view> result;
    size_t pos{0};
    while (pos < mnemonic.size()) {
        while (pos < mnemonic.size() && mnemonic[pos] == ' ') ++pos;
        if (pos == mnemonic.size()) break;
        const size_t end{mnemonic.find(' ', pos)};
        const size_t length{(end == std::string_view::npos ? mnemonic.size() : end) - pos};
        result.emplace_back(mnemonic.substr(pos, length));
        pos += length;
    }
    return result;
}

std::optional<uint16_t> WordIndex(std::string_view word)
{
    const auto it{std::lower_bound(ENGLISH_WORDS.begin(), ENGLISH_WORDS.end(), word)};
    if (it == ENGLISH_WORDS.end() || *it != word) return std::nullopt;
    return static_cast<uint16_t>(it - ENGLISH_WORDS.begin());
}

} // namespace

std::optional<std::string> EntropyToMnemonic(std::span<const unsigned char> entropy)
{
    if (!ValidEntropySize(entropy.size())) return std::nullopt;

    std::array<unsigned char, CSHA256::OUTPUT_SIZE> hash{};
    CSHA256().Write(entropy.data(), entropy.size()).Finalize(hash.data());
    const size_t entropy_bits{entropy.size() * 8};
    const size_t checksum_bits{entropy_bits / CHECKSUM_BITS_PER_ENTROPY_BIT};
    const size_t word_count{(entropy_bits + checksum_bits) / WORD_BITS};

    std::string mnemonic;
    mnemonic.reserve(word_count * 9);
    for (size_t word = 0; word < word_count; ++word) {
        uint16_t index{0};
        for (size_t bit = 0; bit < WORD_BITS; ++bit) {
            const size_t bit_pos{word * WORD_BITS + bit};
            unsigned char value{0};
            if (bit_pos < entropy_bits) {
                value = (entropy[bit_pos / 8] >> (7 - (bit_pos % 8))) & 1;
            } else {
                const size_t checksum_pos{bit_pos - entropy_bits};
                value = (hash[checksum_pos / 8] >> (7 - (checksum_pos % 8))) & 1;
            }
            index = static_cast<uint16_t>((index << 1) | value);
        }
        if (!mnemonic.empty()) mnemonic.push_back(' ');
        mnemonic.append(ENGLISH_WORDS[index]);
    }
    memory_cleanse(hash.data(), hash.size());
    return mnemonic;
}

std::optional<SecureBytes> MnemonicToEntropy(std::string_view mnemonic)
{
    // BIP39 seed derivation uses the exact normalized sentence. Reject leading,
    // trailing, or repeated separators instead of accepting them as the same
    // word sequence but deriving a different seed from the uncanonicalized text.
    if (mnemonic.empty() || mnemonic.front() == ' ' || mnemonic.back() == ' ') return std::nullopt;
    for (size_t i = 1; i < mnemonic.size(); ++i) {
        if (mnemonic[i] == ' ' && mnemonic[i - 1] == ' ') return std::nullopt;
    }

    const auto words{SplitWords(mnemonic)};
    if (words.size() != 12 && words.size() != 15 && words.size() != 18 &&
        words.size() != 21 && words.size() != 24) return std::nullopt;

    const size_t total_bits{words.size() * WORD_BITS};
    const size_t entropy_bits{total_bits * 32 / 33};
    SecureBytes entropy(entropy_bits / 8, 0);
    std::array<unsigned char, CSHA256::OUTPUT_SIZE> hash{};

    size_t bit_pos{0};
    for (const auto word : words) {
        const auto index{WordIndex(word)};
        if (!index) return std::nullopt;
        for (int bit = WORD_BITS - 1; bit >= 0; --bit, ++bit_pos) {
            const unsigned char value{static_cast<unsigned char>((*index >> bit) & 1)};
            if (bit_pos < entropy_bits) {
                entropy[bit_pos / 8] |= value << (7 - (bit_pos % 8));
            }
        }
    }

    CSHA256().Write(entropy.data(), entropy.size()).Finalize(hash.data());
    bit_pos = 0;
    for (const auto word : words) {
        const auto index{WordIndex(word)};
        for (int bit = WORD_BITS - 1; bit >= 0; --bit, ++bit_pos) {
            if (bit_pos >= entropy_bits) {
                const unsigned char actual{static_cast<unsigned char>((*index >> bit) & 1)};
                const size_t checksum_pos{bit_pos - entropy_bits};
                const unsigned char expected{static_cast<unsigned char>((hash[checksum_pos / 8] >> (7 - (checksum_pos % 8))) & 1)};
                if (actual != expected) {
                    memory_cleanse(hash.data(), hash.size());
                    return std::nullopt;
                }
            }
        }
    }
    memory_cleanse(hash.data(), hash.size());
    return entropy;
}

std::optional<SecureBytes> MnemonicToSeed(std::string_view normalized_mnemonic,
                                          std::string_view normalized_passphrase)
{
    if (!MnemonicToEntropy(normalized_mnemonic)) return std::nullopt;

    std::string salt{"mnemonic"};
    salt.append(normalized_passphrase);
    std::array<unsigned char, 4> block_index{0, 0, 0, 1};
    std::array<unsigned char, SEED_SIZE> u{};
    std::array<unsigned char, SEED_SIZE> result{};
    const auto* const mnemonic_key{reinterpret_cast<const unsigned char*>(normalized_mnemonic.data())};

    CHMAC_SHA512(mnemonic_key, normalized_mnemonic.size())
        .Write(reinterpret_cast<const unsigned char*>(salt.data()), salt.size())
        .Write(block_index.data(), block_index.size())
        .Finalize(u.data());
    result = u;

    for (unsigned int round = 1; round < PBKDF2_ROUNDS; ++round) {
        std::array<unsigned char, SEED_SIZE> next{};
        CHMAC_SHA512(mnemonic_key, normalized_mnemonic.size())
            .Write(u.data(), u.size()).Finalize(next.data());
        for (size_t i = 0; i < result.size(); ++i) result[i] ^= next[i];
        u = next;
        memory_cleanse(next.data(), next.size());
    }

    SecureBytes seed(result.begin(), result.end());
    memory_cleanse(u.data(), u.size());
    memory_cleanse(result.data(), result.size());
    memory_cleanse(salt.data(), salt.size());
    return seed;
}
} // namespace bip39
