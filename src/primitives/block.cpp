// Copyright (c) 2009-2010 Satoshi Nakamoto
// Copyright (c) 2009-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <primitives/block.h>

#include <hash.h>
#include <streams.h>
#include <crypto/yespower/yespower.h>
#include <tinyformat.h>

#include <algorithm>
#include <iterator>
#include <memory>
#include <sstream>
#include <stdexcept>

uint256 CBlockHeader::GetHash() const
{
    return (HashWriter{} << *this).GetHash();
}

uint256 CBlockHeader::GetPoWHash() const
{
    // ELITE consensus: Yespower 1.0, N=2048, r=32, personalization="ELITE".
    // Serialize the exact 80-byte Bitcoin-style block header before hashing.
    static constexpr uint8_t personalization[] = {'E', 'L', 'I', 'T', 'E'};
    static const yespower_params_t params{
        YESPOWER_1_0,
        2048,
        32,
        personalization,
        sizeof(personalization),
    };

    DataStream serialized;
    serialized << *this;

    yespower_binary_t output{};
    // DataStream stores bytes as std::byte; yespower's API consumes uint8_t.
    // Reinterpret the existing serialized buffer without changing its contents.
    const auto* input = reinterpret_cast<const uint8_t*>(serialized.data());
    if (yespower_tls(input, serialized.size(), &params, &output) != 0) {
        throw std::runtime_error("ELITE Yespower proof-of-work hashing failed");
    }

    uint256 hash;
    std::copy(std::begin(output.uc), std::end(output.uc), hash.begin());
    return hash;
}
std::string CBlock::ToString() const
{
    std::stringstream s;
    s << strprintf("CBlock(hash=%s, ver=0x%08x, hashPrevBlock=%s, hashMerkleRoot=%s, nTime=%u, nBits=%08x, nNonce=%u, vtx=%u)\n",
        GetHash().ToString(),
        nVersion,
        hashPrevBlock.ToString(),
        hashMerkleRoot.ToString(),
        nTime, nBits, nNonce,
        vtx.size());
    for (const auto& tx : vtx) {
        s << "  " << tx->ToString() << "\n";
    }
    return s.str();
}
