# Elitecoin Yespower genesis miner

Build the utility with the normal CMake build:

```sh
cmake -S . -B build
cmake --build build --target elitecoin-genesis -j"$(nproc)"
```

Run it with the current Elitecoin mainnet genesis settings:

```sh
./build/bin/elitecoin-genesis --threads 8
```

The defaults match the current mainnet launch timestamp, compact target, version,
coinbase message, and uncompressed genesis output public key. The utility searches
the 32-bit nonce space and uses the exact consensus Yespower 1.0 parameters
(N=2048, r=32, personalization `ELITE`).

Useful overrides:

```sh
./build/bin/elitecoin-genesis --time 1797278400 --bits 0x1f7fffff \
  --timestamp "ELITECOIN - Launching an independent chain" \
  --threads 8 --nonce-start 0 --nonce-end 4294967295
```

The program prints the nonce, block ID, PoW hash, and merkle root. Copy the
resulting nonce and block ID into the mainnet parameters in
`src/kernel/chainparams.cpp`. If you change the timestamp, public key, version,
time, or bits, the merkle root and/or block ID will also change. Do not change
the consensus PoW parameters to make genesis mining easier: the genesis block
must satisfy the same Yespower rules as every other block.

This tool does not create peers, seed nodes, or a network. It only creates a
valid genesis header for the chosen parameters. All nodes must use exactly the
same genesis transaction and header parameters.
