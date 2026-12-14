// Copyright (c) 2009-2010 Satoshi Nakamoto
// Copyright (c) 2009-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#ifndef BITCOIN_CONSENSUS_AMOUNT_H
#define BITCOIN_CONSENSUS_AMOUNT_H

#include <cstdint>

/** Amount in ELITE base units (can be negative). */
typedef int64_t CAmount;

/** The amount of base units in one ELITE. */
inline constexpr CAmount COIN{100'000'000};

/** No amount larger than this (in ELITE base units) is valid.
 *
 * This constant is a validation sanity limit, not the total ELITE issuance.
 * Tail emission continues indefinitely, but valid transaction amounts must
 * remain within this configured range. As this sanity check is used by consensus-critical
 * validation code, the exact value of the MAX_MONEY constant is consensus
 * critical; in unusual circumstances like a(nother) overflow bug that allowed
 * for the creation of coins out of thin air modification could lead to a fork.
 * */
inline constexpr CAmount MAX_MONEY{21'000'000 * COIN};
inline bool MoneyRange(const CAmount& nValue) { return (nValue >= 0 && nValue <= MAX_MONEY); }

#endif // BITCOIN_CONSENSUS_AMOUNT_H
