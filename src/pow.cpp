// Copyright (c) 2009-2010 Satoshi Nakamoto
// Copyright (c) 2009-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <pow.h>

#include <arith_uint256.h>
#include <chain.h>
#include <primitives/block.h>
#include <uint256.h>
#include <util/check.h>

#include <boost/multiprecision/cpp_int.hpp>


// Convert through the canonical big-endian hex representation. ASERT's
// intermediate product can require up to 264 bits for ELITE's 247-bit
// proof-of-work limit, so it must not be evaluated in arith_uint256.
static boost::multiprecision::cpp_int ToBigInt(const arith_uint256& value)
{
    boost::multiprecision::cpp_int result{0};
    for (const char digit : value.GetHex()) {
        result <<= 4;
        if (digit >= '0' && digit <= '9') result += digit - '0';
        else if (digit >= 'a' && digit <= 'f') result += digit - 'a' + 10;
        else if (digit >= 'A' && digit <= 'F') result += digit - 'A' + 10;
        else assert(false);
    }
    return result;
}

static arith_uint256 FromBigInt(boost::multiprecision::cpp_int value)
{
    uint256 blob;
    for (unsigned int i = 0; i < 32; ++i) {
        blob.begin()[i] = static_cast<unsigned char>((value & 0xff).convert_to<unsigned int>());
        value >>= 8;
    }
    assert(value == 0);
    return UintToArith256(blob);
}

// Calculate the next target using the canonical BCH ASERT approximation.
// The first mined block is the immutable anchor (height 1, its timestamp and nBits).
unsigned int CalculateASERT(const CBlockIndex* pindexLast, int64_t nTime, int nHeight, const Consensus::Params& params)
{
    assert(pindexLast != nullptr);
    assert(pindexLast->nHeight >= 1);
    assert(nHeight > 1);
    assert(params.nASERTHalfLife > 0);
    // Anchor to the first mined block rather than the fixed genesis timestamp.
    // This lets the network start later without remaining permanently behind schedule.
    const CBlockIndex* anchor = pindexLast->GetAncestor(1);
    assert(anchor != nullptr);

    const int64_t time_diff = nTime - anchor->GetBlockTime();
    const int64_t height_diff = static_cast<int64_t>(nHeight - anchor->nHeight);
    const int64_t ideal_time = params.nPowTargetSpacing * height_diff;
    // Heights and timestamps are bounded by their consensus types, so this
    // fixed-point multiplication remains within int64_t for supported chains.
    // ASERT specifies truncation toward zero for this division.
    const int64_t exponent = ((time_diff - ideal_time) * 65536) / params.nASERTHalfLife;

    // Split the signed 16.16 exponent using arithmetic-shift semantics,
    // leaving frac in [0, 65535].
    int64_t shifts = exponent / 65536;
    int64_t frac_signed = exponent % 65536;
    if (frac_signed < 0) {
        --shifts;
        frac_signed += 65536;
    }
    const uint64_t frac = static_cast<uint64_t>(frac_signed);

    // Integer polynomial approximation to 2^(frac/65536), rounded at bit 48.
    const uint64_t factor = 65536 + ((
        195766423245049ULL * frac +
        971821376ULL * frac * frac +
        5127ULL * frac * frac * frac +
        (1ULL << 47)) >> 48);

    arith_uint256 target;
    target.SetCompact(anchor->nBits);
    const arith_uint256 pow_limit = UintToArith256(params.powLimit);

    // Keep the full 16.16 product and shift order. ELITE's mainnet target is
    // 247 bits, so target * factor can require 264 bits; doing this in
    // arith_uint256 silently discards the carry and changes consensus.
    // The intermediate is bounded: shifts outside [-256, 255] can be
    // saturated without constructing an unnecessarily large integer.
    if (shifts >= 256) return pow_limit.GetCompact();
    if (shifts <= -256) return arith_uint256{1}.GetCompact();

    boost::multiprecision::cpp_int target_wide = ToBigInt(target);
    target_wide *= factor;
    if (shifts > 0) {
        target_wide <<= static_cast<unsigned int>(shifts);
    } else if (shifts < 0) {
        target_wide >>= static_cast<unsigned int>(-shifts);
    }
    target_wide >>= 16;

    const boost::multiprecision::cpp_int pow_limit_wide = ToBigInt(pow_limit);
    if (target_wide == 0) target_wide = 1;
    if (target_wide > pow_limit_wide) target_wide = pow_limit_wide;
    return FromBigInt(target_wide).GetCompact();
}

unsigned int GetNextWorkRequired(const CBlockIndex* pindexLast, const CBlockHeader *pblock, const Consensus::Params& params)
{
    assert(pindexLast != nullptr);
    unsigned int nProofOfWorkLimit = UintToArith256(params.powLimit).GetCompact();

    // ASERT adjusts every block after height 1 relative to the first-block anchor. Keep the
    // explicit regtest no-retargeting behavior for deterministic test mining.
    if (params.fPowNoRetargeting) return pindexLast->nBits;
    // The first mined block inherits the genesis target; ASERT begins with block 2.
    if (params.fPowUseASERT && pindexLast->nHeight == 0) return pindexLast->nBits;
    if (params.fPowUseASERT) {
        const int next_height = pindexLast->nHeight + 1;
        const int64_t next_time = pblock ? pblock->GetBlockTime() : pindexLast->GetBlockTime() + params.nPowTargetSpacing;
        return CalculateASERT(pindexLast, next_time, next_height, params);
    }

    // Only change once per difficulty adjustment interval
    if ((pindexLast->nHeight+1) % params.DifficultyAdjustmentInterval() != 0)
    {
        if (params.fPowAllowMinDifficultyBlocks)
        {
            // Special difficulty rule for testnet:
            // If the new block's timestamp is more than 2* 10 minutes
            // then it MUST be a min-difficulty block.
            if (pblock->GetBlockTime() > pindexLast->GetBlockTime() + params.nPowTargetSpacing*2)
                return nProofOfWorkLimit;
            else
            {
                // Return the last non-special-min-difficulty-rules-block
                const CBlockIndex* pindex = pindexLast;
                while (pindex->pprev && pindex->nHeight % params.DifficultyAdjustmentInterval() != 0 && pindex->nBits == nProofOfWorkLimit)
                    pindex = pindex->pprev;
                return pindex->nBits;
            }
        }
        return pindexLast->nBits;
    }

    // Go back by what we want to be 14 days worth of blocks
    int nHeightFirst = pindexLast->nHeight - (params.DifficultyAdjustmentInterval()-1);
    assert(nHeightFirst >= 0);
    const CBlockIndex* pindexFirst = pindexLast->GetAncestor(nHeightFirst);
    assert(pindexFirst);

    return CalculateNextWorkRequired(pindexLast, pindexFirst->GetBlockTime(), params);
}

unsigned int CalculateNextWorkRequired(const CBlockIndex* pindexLast, int64_t nFirstBlockTime, const Consensus::Params& params)
{
    if (params.fPowNoRetargeting)
        return pindexLast->nBits;

    // Limit adjustment step
    int64_t nActualTimespan = pindexLast->GetBlockTime() - nFirstBlockTime;
    if (nActualTimespan < params.nPowTargetTimespan/4)
        nActualTimespan = params.nPowTargetTimespan/4;
    if (nActualTimespan > params.nPowTargetTimespan*4)
        nActualTimespan = params.nPowTargetTimespan*4;

    // Retarget
    const arith_uint256 bnPowLimit = UintToArith256(params.powLimit);
    arith_uint256 bnNew;

    // Special difficulty rule for Testnet4
    if (params.enforce_BIP94) {
        // Here we use the first block of the difficulty period. This way
        // the real difficulty is always preserved in the first block as
        // it is not allowed to use the min-difficulty exception.
        int nHeightFirst = pindexLast->nHeight - (params.DifficultyAdjustmentInterval()-1);
        const CBlockIndex* pindexFirst = pindexLast->GetAncestor(nHeightFirst);
        bnNew.SetCompact(pindexFirst->nBits);
    } else {
        bnNew.SetCompact(pindexLast->nBits);
    }

    bnNew *= nActualTimespan;
    bnNew /= params.nPowTargetTimespan;

    if (bnNew > bnPowLimit)
        bnNew = bnPowLimit;

    return bnNew.GetCompact();
}

// Check that on difficulty adjustments, the new difficulty does not increase
// or decrease beyond the permitted limits.
bool PermittedDifficultyTransition(const Consensus::Params& params, int64_t height, uint32_t old_nbits, uint32_t new_nbits)
{
    if (params.fPowNoRetargeting || params.fPowUseASERT) return true;
    if (params.fPowAllowMinDifficultyBlocks) return true;

    if (height % params.DifficultyAdjustmentInterval() == 0) {
        int64_t smallest_timespan = params.nPowTargetTimespan/4;
        int64_t largest_timespan = params.nPowTargetTimespan*4;

        const arith_uint256 pow_limit = UintToArith256(params.powLimit);
        arith_uint256 observed_new_target;
        observed_new_target.SetCompact(new_nbits);

        // Calculate the largest difficulty value possible:
        arith_uint256 largest_difficulty_target;
        largest_difficulty_target.SetCompact(old_nbits);
        largest_difficulty_target *= largest_timespan;
        largest_difficulty_target /= params.nPowTargetTimespan;

        if (largest_difficulty_target > pow_limit) {
            largest_difficulty_target = pow_limit;
        }

        // Round and then compare this new calculated value to what is
        // observed.
        arith_uint256 maximum_new_target;
        maximum_new_target.SetCompact(largest_difficulty_target.GetCompact());
        if (maximum_new_target < observed_new_target) return false;

        // Calculate the smallest difficulty value possible:
        arith_uint256 smallest_difficulty_target;
        smallest_difficulty_target.SetCompact(old_nbits);
        smallest_difficulty_target *= smallest_timespan;
        smallest_difficulty_target /= params.nPowTargetTimespan;

        if (smallest_difficulty_target > pow_limit) {
            smallest_difficulty_target = pow_limit;
        }

        // Round and then compare this new calculated value to what is
        // observed.
        arith_uint256 minimum_new_target;
        minimum_new_target.SetCompact(smallest_difficulty_target.GetCompact());
        if (minimum_new_target > observed_new_target) return false;
    } else if (old_nbits != new_nbits) {
        return false;
    }
    return true;
}

// Bypasses the actual proof of work check during fuzz testing with a simplified validation checking whether
// the most significant bit of the last byte of the hash is set.
bool CheckProofOfWork(uint256 hash, unsigned int nBits, const Consensus::Params& params)
{
    if (EnableFuzzDeterminism()) return (hash.data()[31] & 0x80) == 0;
    return CheckProofOfWorkImpl(hash, nBits, params);
}

std::optional<arith_uint256> DeriveTarget(unsigned int nBits, const uint256 pow_limit)
{
    bool fNegative;
    bool fOverflow;
    arith_uint256 bnTarget;

    bnTarget.SetCompact(nBits, &fNegative, &fOverflow);

    // Check range
    if (fNegative || bnTarget == 0 || fOverflow || bnTarget > UintToArith256(pow_limit))
        return {};

    return bnTarget;
}

bool CheckProofOfWorkImpl(uint256 hash, unsigned int nBits, const Consensus::Params& params)
{
    auto bnTarget{DeriveTarget(nBits, params.powLimit)};
    if (!bnTarget) return false;

    // Check proof of work matches claimed amount
    if (UintToArith256(hash) > bnTarget)
        return false;

    return true;
}
