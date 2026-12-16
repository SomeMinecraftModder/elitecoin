// Copyright (c) The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit.

#include <arith_uint256.h>
#include <consensus/amount.h>
#include <consensus/merkle.h>
#include <primitives/block.h>
#include <primitives/transaction.h>
#include <script/script.h>
#include <uint256.h>
#include <util/strencodings.h>

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {
constexpr char DEFAULT_TIMESTAMP[] = "ELITECOIN - Launching an independent chain";
constexpr char DEFAULT_PUBKEY[] =
    "04678afdb0fe5548271967f1a67130b7105cd6a828e03909a67962e0ea1f61de"
    "b649f6bc3f4cef38c4f35504e51ec112de5c384df7ba0b8d578a4c702b6bf11d5f";

struct Options {
    std::string timestamp{DEFAULT_TIMESTAMP};
    std::string pubkey{DEFAULT_PUBKEY};
    uint32_t time{1797278400};
    uint32_t bits{0x1f7fffff};
    int32_t version{1};
    uint32_t nonce_start{0};
    uint32_t nonce_end{std::numeric_limits<uint32_t>::max()};
    unsigned int threads{1};
};

uint64_t ParseInteger(const std::string& value, const char* name)
{
    size_t consumed{0};
    const auto parsed = std::stoull(value, &consumed, 0);
    if (consumed != value.size()) {
        throw std::runtime_error(std::string("Invalid value for ") + name);
    }
    return parsed;
}

void PrintUsage(const char* argv0)
{
    std::cout
        << "Elitecoin Yespower genesis miner\n\n"
        << "Usage: " << argv0 << " [options]\n\n"
        << "Options:\n"
        << "  --timestamp TEXT   Coinbase timestamp (default: Elitecoin launch text)\n"
        << "  --pubkey HEX       Uncompressed public key for the genesis output\n"
        << "  --time INTEGER     Genesis block time (Unix seconds; default: 1797278400)\n"
        << "  --bits HEX         Compact difficulty target (default: 0x1f7fffff)\n"
        << "  --version INTEGER  Block version (default: 1)\n"
        << "  --nonce-start N    First nonce to try (default: 0)\n"
        << "  --nonce-end N      Last nonce to try (default: 0xffffffff)\n"
        << "  --threads N        Worker threads (default: 1)\n"
        << "  --help             Show this help\n\n"
        << "The tool uses Elitecoin's consensus Yespower 1.0 parameters "
           "(N=2048, r=32, personalization=ELITE).\n"
        << "It does not modify chainparams.cpp; copy the reported values there "
           "after independently verifying them.\n";
}

Options ParseOptions(int argc, char** argv)
{
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string arg{argv[i]};
        if (arg == "--help" || arg == "-h") {
            PrintUsage(argv[0]);
            std::exit(0);
        }
        if (i + 1 >= argc) throw std::runtime_error("Missing value for " + arg);
        const std::string value{argv[++i]};
        if (arg == "--timestamp") {
            options.timestamp = value;
        } else if (arg == "--pubkey") {
            options.pubkey = value;
        } else if (arg == "--time") {
            const auto parsed = ParseInteger(value, "--time");
            if (parsed > std::numeric_limits<uint32_t>::max()) throw std::runtime_error("--time is out of range");
            options.time = static_cast<uint32_t>(parsed);
        } else if (arg == "--bits") {
            const auto parsed = ParseInteger(value, "--bits");
            if (parsed > std::numeric_limits<uint32_t>::max()) throw std::runtime_error("--bits is out of range");
            options.bits = static_cast<uint32_t>(parsed);
        } else if (arg == "--version") {
            const auto parsed = ParseInteger(value, "--version");
            if (parsed > std::numeric_limits<int32_t>::max()) throw std::runtime_error("--version is out of range");
            options.version = static_cast<int32_t>(parsed);
        } else if (arg == "--nonce-start") {
            const auto parsed = ParseInteger(value, "--nonce-start");
            if (parsed > std::numeric_limits<uint32_t>::max()) throw std::runtime_error("--nonce-start is out of range");
            options.nonce_start = static_cast<uint32_t>(parsed);
        } else if (arg == "--nonce-end") {
            const auto parsed = ParseInteger(value, "--nonce-end");
            if (parsed > std::numeric_limits<uint32_t>::max()) throw std::runtime_error("--nonce-end is out of range");
            options.nonce_end = static_cast<uint32_t>(parsed);
        } else if (arg == "--threads") {
            const auto parsed = ParseInteger(value, "--threads");
            if (parsed == 0 || parsed > 256) throw std::runtime_error("--threads must be between 1 and 256");
            options.threads = static_cast<unsigned int>(parsed);
        } else {
            throw std::runtime_error("Unknown option: " + arg);
        }
    }
    if (options.nonce_start > options.nonce_end) {
        throw std::runtime_error("--nonce-start must not exceed --nonce-end");
    }
    if (!IsHex(options.pubkey)) throw std::runtime_error("--pubkey must be hexadecimal");
    const auto pubkey = ParseHex(options.pubkey);
    if (pubkey.size() != 65 || pubkey.front() != 0x04) {
        throw std::runtime_error("--pubkey must be a 65-byte uncompressed public key");
    }
    if (options.timestamp.empty()) throw std::runtime_error("--timestamp must not be empty");
    return options;
}

CBlock CreateGenesisBlock(const Options& options)
{
    const auto pubkey = ParseHex(options.pubkey);
    CMutableTransaction tx;
    tx.version = 1;
    tx.vin.resize(1);
    tx.vout.resize(1);
    tx.vin[0].scriptSig = CScript() << 486604799 << CScriptNum{4}
        << std::vector<unsigned char>(options.timestamp.begin(), options.timestamp.end());
    tx.vout[0].nValue = 0;
    tx.vout[0].scriptPubKey = CScript() << pubkey << OP_CHECKSIG;

    CBlock block;
    block.nTime = options.time;
    block.nBits = options.bits;
    block.nVersion = options.version;
    block.hashPrevBlock.SetNull();
    block.vtx.push_back(MakeTransactionRef(std::move(tx)));
    block.hashMerkleRoot = BlockMerkleRoot(block);
    return block;
}
} // namespace

int main(int argc, char** argv)
{
    try {
        const Options options = ParseOptions(argc, argv);
        bool negative{false};
        bool overflow{false};
        arith_uint256 target;
        target.SetCompact(options.bits, &negative, &overflow);
        if (negative || overflow || target == 0) {
            throw std::runtime_error("The compact target is negative, zero, or overflowing");
        }
        const arith_uint256 pow_limit = UintToArith256(
            uint256{"007fffff00000000000000000000000000000000000000000000000000000000"});
        if (target > pow_limit) {
            throw std::runtime_error("The target exceeds Elitecoin mainnet's configured powLimit");
        }

        const CBlock genesis = CreateGenesisBlock(options);
        std::atomic<uint64_t> next_nonce{options.nonce_start};
        std::atomic<bool> found{false};
        std::mutex result_mutex;
        std::mutex error_mutex;
        CBlock result;
        std::exception_ptr worker_error;

        std::cout << "Searching Yespower 1.0 genesis nonce range "
                  << options.nonce_start << ".." << options.nonce_end
                  << " using " << options.threads << " thread(s)\n"
                  << "Merkle root: " << genesis.hashMerkleRoot.ToString() << std::endl;

        auto worker = [&] {
            try {
                while (!found.load(std::memory_order_relaxed)) {
                    const uint64_t nonce = next_nonce.fetch_add(1, std::memory_order_relaxed);
                    if (nonce > options.nonce_end) break;
                    CBlock candidate = genesis;
                    candidate.nNonce = static_cast<uint32_t>(nonce);
                    const uint256 pow_hash = candidate.GetPoWHash();
                    if (UintToArith256(pow_hash) <= target) {
                        bool expected{false};
                        if (found.compare_exchange_strong(expected, true)) {
                            std::lock_guard lock{result_mutex};
                            result = std::move(candidate);
                        }
                        break;
                    }
                }
            } catch (...) {
                std::lock_guard lock{error_mutex};
                if (!worker_error) worker_error = std::current_exception();
                found.store(true);
            }
        };

        std::vector<std::thread> workers;
        workers.reserve(options.threads);
        for (unsigned int i = 0; i < options.threads; ++i) workers.emplace_back(worker);
        for (auto& thread : workers) thread.join();

        if (worker_error) std::rethrow_exception(worker_error);
        if (!found.load()) {
            std::cerr << "No valid nonce found in the requested range.\n";
            return 1;
        }

        std::cout << "\nValid genesis candidate found:\n"
                  << "nTime       = " << result.nTime << "\n"
                  << "nBits       = 0x" << std::hex << result.nBits << std::dec << "\n"
                  << "nNonce      = " << result.nNonce << "\n"
                  << "merkle root = " << result.hashMerkleRoot.ToString() << "\n"
                  << "block hash  = " << result.GetHash().ToString() << "\n"
                  << "Yespower    = " << result.GetPoWHash().ToString() << "\n"
                  << "target      = " << target.GetHex() << "\n\n"
                  << "Update the mainnet genesis parameters and expected block-hash "
                     "assertion in src/kernel/chainparams.cpp, then verify the result "
                     "with a clean node build.\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 2;
    }
}
