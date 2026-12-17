// Copyright (c) The ELITE developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit.

#include <crypto/falcon.h>

#include <oqs/oqs.h>
#include <oqs/sig.h>
#include <oqs/sig_falcon.h>
#include <crypto/sha256.h>
#include <uint256.h>

#if !defined(OQS_ENABLE_SIG_falcon_padded_512)
#error "ELITE requires liboqs built with Falcon-padded-512 enabled"
#endif

#include <algorithm>
#include <memory>

namespace falcon {
namespace {

using SigPtr = std::unique_ptr<OQS_SIG, decltype(&OQS_SIG_free)>;

SigPtr NewFalcon()
{
    return SigPtr{OQS_SIG_new(OQS_SIG_alg_falcon_padded_512), &OQS_SIG_free};
}

void Cleanse(std::vector<unsigned char>& bytes)
{
    if (!bytes.empty()) {
        OQS_MEM_cleanse(bytes.data(), bytes.size());
        bytes.clear();
    }
}

} // namespace

SecretKey::~SecretKey()
{
    Clear();
}

SecretKey::SecretKey(SecretKey&& other) noexcept
    : m_bytes(other.m_bytes), m_valid(other.m_valid)
{
    other.Clear();
}

SecretKey& SecretKey::operator=(SecretKey&& other) noexcept
{
    if (this != &other) {
        Clear();
        m_bytes = other.m_bytes;
        m_valid = other.m_valid;
        other.Clear();
    }
    return *this;
}

void SecretKey::Clear() noexcept
{
    OQS_MEM_cleanse(m_bytes.data(), m_bytes.size());
    m_valid = false;
}

void ClearSecretKey(std::vector<unsigned char>& secret_key)
{
    Cleanse(secret_key);
}

uint256 PublicKeyCommitment(std::span<const unsigned char> public_key)
{
    if (public_key.size() != PUBLIC_KEY_SIZE) return {};

    static constexpr unsigned char DOMAIN[] = "ELITE/FALCON-PADDED-512/PUBKEY/v1";
    uint256 commitment;
    CSHA256()
        .Write(DOMAIN, sizeof(DOMAIN) - 1)
        .Write(public_key.data(), public_key.size())
        .Finalize(commitment.data());
    return commitment;
}

bool GenerateKeyPair(std::vector<unsigned char>& public_key, SecretKey& secret_key)
{
    secret_key.Clear();
    public_key.clear();

    auto sig = NewFalcon();
    if (!sig || sig->length_public_key != PUBLIC_KEY_SIZE ||
        sig->length_secret_key != SECRET_KEY_SIZE ||
        sig->length_signature != SIGNATURE_SIZE) {
        return false;
    }

    public_key.resize(PUBLIC_KEY_SIZE);
    if (OQS_SIG_keypair(sig.get(), public_key.data(), secret_key.m_bytes.data()) != OQS_SUCCESS) {
        secret_key.Clear();
        public_key.clear();
        return false;
    }
    secret_key.m_valid = true;
    return true;
}

bool GenerateKeyPair(std::vector<unsigned char>& public_key,
                     std::vector<unsigned char>& secret_key)
{
    Cleanse(secret_key);
    public_key.clear();

    SecretKey owned_secret;
    if (!GenerateKeyPair(public_key, owned_secret)) return false;
    const auto bytes = owned_secret.Bytes();
    secret_key.assign(bytes.begin(), bytes.end());
    return true;
}

bool Sign(std::span<unsigned char> signature,
          std::size_t& signature_size,
          std::span<const unsigned char> message,
          const SecretKey& secret_key)
{
    if (!secret_key.IsValid()) {
        signature_size = 0;
        if (signature.size() == SIGNATURE_SIZE) OQS_MEM_cleanse(signature.data(), signature.size());
        return false;
    }
    return Sign(signature, signature_size, message, secret_key.Bytes());
}

bool Sign(std::span<unsigned char> signature,
          std::size_t& signature_size,
          std::span<const unsigned char> message,
          std::span<const unsigned char> secret_key)
{
    signature_size = 0;
    if (signature.size() == SIGNATURE_SIZE) {
        OQS_MEM_cleanse(signature.data(), signature.size());
    }
    if (signature.size() != SIGNATURE_SIZE || secret_key.size() != SECRET_KEY_SIZE) {
        return false;
    }

    auto sig = NewFalcon();
    if (!sig || sig->length_signature != SIGNATURE_SIZE ||
        sig->length_secret_key != SECRET_KEY_SIZE) {
        return false;
    }

    std::size_t written{0};
    if (OQS_SIG_sign(sig.get(), signature.data(), &written,
                     message.data(), message.size(), secret_key.data()) != OQS_SUCCESS ||
        written != SIGNATURE_SIZE) {
        OQS_MEM_cleanse(signature.data(), signature.size());
        return false;
    }
    signature_size = written;
    return true;
}

bool Verify(std::span<const unsigned char> signature,
            std::span<const unsigned char> message,
            std::span<const unsigned char> public_key)
{
    if (signature.size() != SIGNATURE_SIZE || public_key.size() != PUBLIC_KEY_SIZE) {
        return false;
    }

    auto sig = NewFalcon();
    if (!sig || sig->length_signature != SIGNATURE_SIZE ||
        sig->length_public_key != PUBLIC_KEY_SIZE) {
        return false;
    }

    return OQS_SIG_verify(sig.get(), message.data(), message.size(),
                          signature.data(), signature.size(), public_key.data()) == OQS_SUCCESS;
}

} // namespace falcon
