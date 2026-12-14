# Elitecoin (ELITE)

Elitecoin is an independent proof-of-work cryptocurrency based on the Bitcoin Core codebase. It has its own mainnet genesis block, network magic, ports, address prefixes, block subsidy schedule, and difficulty adjustment.

> **Experimental software.** ELITE is intended for a small group of friends. It has not been independently audited, and its consensus changes have not yet completed a full build and test cycle. Do not use it to store funds of value.

## Mainnet parameters

| Parameter | Value |
|---|---:|
| Ticker | ELITE |
| Proof of work | Yespower 1.0 (`N=2048`, `r=32`, personalization `ELITE`) |
| Base unit precision | 8 decimal places |
| Block target spacing | 30 seconds |
| Difficulty adjustment | ASERT, recalculated every block |
| ASERT half-life | 3,600 seconds |
| ASERT anchor | First mined block (height 1) |
| Initial emission | Exactly 1,000 ELITE over 1,051,200 blocks |
| Tail emission | 0.0001 ELITE per block, forever |
| P2P port | 19333 |
| RPC port | 19332 |
| Bech32 prefix | `elite` |
| Mainnet DNS seeds | None configured |

Block 1 inherits the genesis proof-of-work target; ASERT anchors to block 1 and adjusts every subsequent block, avoiding a permanent startup-time offset if the first miner joins after genesis. The initial subsidy is distributed using integer arithmetic. The subsidies in blocks 1 through 1,051,200 sum to exactly 1,000 ELITE and are non-increasing. Tail emission begins at block height 1,051,201; the genesis block has no spendable subsidy. Transaction fees are additional to the block subsidy.

## Proof of work and mining

ELITE block headers are validated with Yespower 1.0 using these consensus parameters:

- Version: `YESPOWER_1_0`
- `N=2048`, `r=32` (8 MiB working memory)
- Personalization bytes: ASCII `ELITE`
- Input: the serialized 80-byte block header

The block identifier returned by `getblockhash` remains double-SHA256; the Yespower digest is used specifically for the proof-of-work target check. Mining software must calculate Yespower with the exact parameters above. A miner that assumes Bitcoin's SHA-256d proof of work will not find valid ELITE blocks.

The implementation is vendored from [Openwall/yespower](https://github.com/openwall/yespower). Its upstream source files retain their individual copyright and license notices.

## Building

Follow the platform-specific instructions in [doc/build-unix.md](doc/build-unix.md), [doc/build-windows.md](doc/build-windows.md), or [doc/build-osx.md](doc/build-osx.md). The project retains the upstream Bitcoin Core build system and dependencies.

After building, start the node with:

```sh
./build/bin/bitcoind -daemon
./build/bin/bitcoin-cli getblockchaininfo
```

The executable names are retained from the upstream build system. The default chain is ELITE mainnet. The default mainnet data directory is isolated under the Bitcoin data root at `elitecoin/`. Since no public seed nodes exist yet, connect nodes manually with `-addnode=HOST:19333` or configure peers in `elitecoin.conf`.

Example configuration:

```ini
server=1
daemon=1
rpcuser=choose-a-local-user
rpcpassword=choose-a-long-random-password
listen=1
port=19333
rpcport=19332
```

Do not expose RPC to the public internet.

## Testing

Use the upstream unit-test and functional-test instructions in [src/test/README.md](src/test/README.md) and [test/README.md](test/README.md). In particular, run the `pow_tests` and `validation_tests` suites after building.

The `regtest`, `test`, `testnet4`, and `signet` chain modes are inherited development networks and are not separate ELITE public networks. Mainnet is the ELITE network configuration.

## License

Elitecoin is released under the MIT license. See [COPYING](COPYING).
