# Experimental Falcon post-quantum signatures (RFC)

**Status: Draft / research only. Not consensus-active.**

This document proposes a versioned post-quantum spend path for ELITE using the Falcon-padded-512 signature profile. It is an implementation plan, not a claim that Falcon is already implemented or that the proposed encodings are FIPS 206 compliant.

## 1. Motivation and standardization status

ELITE currently inherits ECDSA/Schnorr-style secp256k1 spending from its Bitcoin-derived codebase. Those signature schemes are not considered resistant to a sufficiently capable cryptographically relevant quantum computer.

Falcon was selected by NIST for standardization as FN-DSA (planned FIPS 206), but FIPS 206 is still in development. This implementation deliberately uses liboqs 0.17.0's Falcon-padded-512 round-3 profile, not FN-DSA and not FIPS 206. liboqs classifies Falcon as Tier 3 and lists upstream maintenance as TBD; it is an integration dependency, not an assurance of independent cryptographic audit. The final encoding and signing requirements must be treated as subject to change. Therefore this RFC uses an explicitly versioned experimental profile and MUST NOT be activated on mainnet until the profile is reviewed against the final standard and a stable, audited implementation is integrated.

References:
- NIST Post-Quantum Cryptography Standardization: https://csrc.nist.gov/Projects/post-quantum-cryptography/post-quantum-cryptography-standardization
- NIST PQC project: https://csrc.nist.gov/projects/post-quantum-cryptography

## 2. Proposed address type

Introduce a dedicated witness address type rather than overloading legacy Base58 P2PKH/P2SH addresses.

| Property | Proposed value |
|---|---|
| Address encoding | Bech32m |
| Witness version | 2 |
| Witness program | 32-byte SHA-256 commitment to the canonical Falcon public-key encoding |
| Initial parameter set | Falcon-padded-512 (Falcon round-3 submission profile) |
| Network prefix | Existing ELITE Bech32 HRP (network-specific) |

The output script is:

```
OP_2 <32-byte SHA256(FalconPublicKey)>
```

The public key is revealed in the witness when spending. The verifier checks the public-key commitment before checking the signature. This prevents a spender from substituting a different public key for the committed address.

The address is deliberately distinct from P2WPKH, P2WSH and Taproot addresses. Wallets must display the address type and parameter-set version explicitly.

### Canonical public-key commitment

```
key_commitment = SHA256(
    "ELITE/FALCON-PADDED-512/PUBKEY/v1" || canonical_public_key_bytes
)
```

The domain tag is part of the commitment definition. The public-key byte encoding must be fixed by the selected Falcon implementation profile; non-canonical encodings are rejected.

## 3. Proposed script opcodes

Reserve the following opcode values for the ELITE witness-v2 script extension:

| Opcode | Value | Proposed semantics |
|---|---:|---|
| OP_CHECKFALCONSIG | 0xbb | Pop public key and signature; verify the signature against the current ELITE signature hash; push true/false |
| OP_CHECKFALCONSIGVERIFY | 0xbc | Same verification, but fail script execution if verification fails |

These opcodes are reserved proposal values only. They MUST remain invalid or upgrade-discouraged until a consensus deployment explicitly activates the defined semantics. They must not silently change the meaning of legacy scripts.

The opcode must use a dedicated signature version and a domain-separated message digest. It must not reuse ECDSA or Taproot signature hashing implicitly.

### Signature message

The experimental transaction-digest helper now defines one fixed SIGHASH_ALL-like mode. Its digest is:

```
SHA256(TaggedHash("ELITE/FalconSighash") ||
       epoch_u8 ||
       chain_genesis_hash_32 ||
       tx_version_i32_le ||
       lock_time_u32_le ||
       input_index_u32_le ||
       input_count_u32_le ||
       for each input in transaction order:
           prevout_txid_32 || prevout_index_u32_le || sequence_u32_le ||
       spent_output_amount_i64_le ||
       spent_output_script_compactsize || spent_output_script ||
       output_count_u32_le ||
       for each output in transaction order:
           output_amount_i64_le ||
           output_script_compactsize || output_script)
```

The implementation uses the repository's canonical serialization operators for these fields, rather than hand-rolling integer or CompactSize encoding. The domain tag is the tagged-hash construction for `ELITE/FalconSighash`; the epoch is currently zero. The chain identifier is the genesis block hash. ScriptSig and witness data are intentionally excluded. There are no ANYONECANPAY, NONE or SINGLE variants in this initial profile: every input outpoint/sequence and every output is committed.

The helper lives in `src/script/falcon_sighash.{h,cpp}` and exposes digest construction, transaction-signature verification, and a strict witness verifier. The witness verifier requires exactly two elements in this order: a 666-byte signature, then an 897-byte public key. It checks the public-key commitment before performing the signature verification. Tests cover output, sequence, spent amount and chain-genesis changes, signing/verification, malformed witness shapes, commitment mismatch and tampered signatures. **It is not yet called by script execution or block validation**, so this is not yet an on-chain spend path. Any change to this serialization requires a new profile/version and new test vectors.

## 4. Witness and script execution

For the initial key-spend form, the witness contains:

```
<falcon_signature>
<falcon_public_key>
```

Validation order:
1. Enforce the version-2 witness-program and witness-item size limits.
2. Enforce the exact supported Falcon parameter-set identifier and canonical key/signature encodings.
3. Recompute and compare the public-key commitment.
4. Construct the ELITE Falcon signature hash.
5. Verify the Falcon signature.
6. Apply the normal transaction and UTXO validity checks.

For script-path spending, the new opcodes may be used in a versioned witness-v2 script after their semantics are activated. The key-spend and script-path formats must not be conflated.

## 5. Resource limits and denial-of-service protection

Falcon public keys and signatures are much larger than secp256k1 keys/signatures. The implementation must not globally raise the legacy 520-byte script-element limit.

Instead, define explicit limits for the new witness-v2 path, initially no greater than 2,048 bytes per Falcon key/signature item, and enforce:
- a maximum total witness size;
- a per-transaction Falcon verification budget;
- a deterministic validation-cost charge;
- strict canonical decoding before expensive verification;
- bounded allocation and no attacker-controlled unbounded buffers.

The final limits and validation-cost formula must be benchmarked on the minimum supported node hardware before activation. A weight charge based only on byte size is not sufficient if verification cost differs materially.

## 6. Wallet and key-management requirements

A complete implementation must add:
- Falcon key generation using a cryptographically secure RNG;
- encrypted private-key storage in the wallet;
- explicit key type and algorithm-version metadata;
- address creation and decoding for the new witness-v2 address;
- send/receive support and QR encoding;
- backup/restore and import/export behavior;
- clear UI warnings for experimental keys;
- no silent fallback to ECDSA when a Falcon operation fails.

Existing ECDSA/Schnorr keys and addresses must remain usable. This is an additive address type, not a migration that strands existing funds.

## 7. Implementation plan

1. Pin and build liboqs 0.17.0 with the Falcon-padded-512 implementation enabled. The current C++ wrapper links against its exported `OQS::oqs` target; the dependency must be installed before configuring ELITE (`find_package(liboqs 0.17.0 EXACT CONFIG REQUIRED)`). Do not fetch crypto source at build time.
2. Freeze the exact profile, encoding, parameter set, and known-answer test vectors.
3. Add a standalone Falcon crypto wrapper and round-trip / tamper-rejection unit tests. This branch contains that wrapper in `src/crypto/falcon.{h,cpp}` and tests in `src/test/falcon_tests.cpp`. Build them with `-DENABLE_FALCON=ON`; the default build remains independent of liboqs until the feature is fully integrated.
4. Define and test a chain-domain-separated transaction digest. This branch contains an experimental fixed-mode helper in `src/script/falcon_sighash.{h,cpp}`. It is not yet wired into script execution.
5. Add the address/destination type and Bech32m encoding/decoding tests. Existing generic future-witness address support can encode/decode version 2 with a 32-byte program, but a dedicated wallet-facing destination type is still needed.
6. Wire the strict witness verifier into version-2 consensus validation, then add the new script opcodes behind a consensus deployment flag.
7. Add wallet key storage, descriptor, RPC, GUI, PSBT and signing support.
8. Add fuzzing, differential tests, malformed-input tests, benchmarks, and cross-platform CI.
9. Only after independent cryptographic review, define activation parameters and a testnet rollout.

## 8. Activation and compatibility

No mainnet activation height or deployment bit is proposed here. Until implementation, test vectors, review and deployment parameters exist:
- nodes must not accept these spends as valid consensus spends;
- wallets must not generate spendable mainnet addresses for this feature;
- opcode values remain reserved;
- existing address and script behavior is unchanged.

## 9. Open review questions

- Should ELITE freeze the original Falcon-padded-512 submission profile for a short-lived testnet experiment, or wait for the final FN-DSA/FIPS 206 specification?
- Should the first version support only Falcon-padded-512, with Falcon-padded-1024 assigned a separate future address/profile version?
- What minimum CPU baseline and block-weight budget should determine the maximum number of Falcon verifications per block?
- Should the final design include a hybrid ECDSA+Falcon spend path for gradual migration, or keep the first version strictly Falcon-only?

**Implementation status:** A callable Falcon-padded-512 key-generation/sign/verify wrapper, a chain-domain-separated fixed-mode transaction-digest helper, and basic crypto/digest tests now exist. The digest helper is not wired into script execution. The script opcodes, witness-v2 consensus integration, dedicated address/destination type, wallet key storage and transaction signing are still NOT implemented by this branch. A strict two-item witness verifier now exists as an isolated helper, but is not consensus-active. This is not yet a complete payment feature.

**Security note:** This code is experimental and unaudited. Do not use it to secure real funds or activate it on mainnet.
