# Elitecoin first-run guide

This guide describes the current first-run experience and the steps needed to use an ELITE wallet safely.

> **Network availability caveat:** the current mainnet has no configured DNS seeds. Automatic peer discovery is not available on a clean installation. Obtain a trusted peer address from the project maintainer before expecting synchronization to start.

## 1. Install the wallet

Download Elitecoin Qt from the official [GitHub releases page](https://github.com/SomeMinecraftModder/elitecoin/releases). Prefer signed releases and published checksums. Do not install wallet binaries supplied privately by strangers.

## 2. Choose blockchain storage

On first launch, choose a data directory with enough free disk space. The default location is suitable for most users. A custom directory is useful when the system disk is small or a dedicated data drive is available.

Pruning limits retained historical block data, but the node still downloads and validates the initial chain. Some advanced features require unpruned data. The exact disk requirement depends on chain growth and should be checked against current release information.

## 3. Connect to a trusted peer

There are currently no mainnet DNS seeds. Ask the project maintainer for a trusted peer host, then add this line to `elitecoin.conf` in the data directory:

```ini
addnode=YOUR_TRUSTED_PEER_HOST:19333
```

Replace the placeholder; do not copy it literally. Restart the wallet. The peer must run the same ELITE mainnet. Never trust a peer address sent by an unknown person.

When connected, the wallet's overview displays peer count and synchronization status. A peer connection alone does not mean synchronization is complete. Wait until the wallet reports that it is synchronized before treating displayed balances as current.

## 4. Create and protect a wallet

Choose a descriptive wallet name. For a wallet that controls funds, enable encryption and choose a strong, unique passphrase. Do not forget the passphrase: the project cannot recover it for you.

After creation:

1. Open the wallet backup function from the wallet menu.
2. Save the backup to separate, secure storage (not only the same disk).
3. Keep the encryption passphrase separately from the backup.
4. Never share the wallet file, backup, passphrase, or private keys with support staff or other users.

Backups should be refreshed after significant wallet changes. Before relying on a backup, learn the restore procedure and test it only with a separate copy and a safe environment.

## 5. Receive, send and mine

Use **Receive** to generate an ELITE address and share it with the sender. Use **Send** to create a payment and carefully verify the destination address and amount before confirming.

The built-in miner performs local Yespower proof-of-work. Mining does not remove the need for peer connectivity: a miner needs to work on the current network chain. Use the mining page's reward address controls and select an address belonging to your wallet.

## Troubleshooting

- **Zero peers:** check that you have a current trusted peer in `elitecoin.conf`, that the host is reachable, and that TCP port 19333 is not blocked.
- **Not synchronized:** confirm peer connectivity and allow time for block download and validation.
- **Insufficient disk space:** choose a larger data directory or enable pruning, understanding that pruning still requires the initial download.
- **Wallet passphrase lost:** there is no password reset service. A backup of an encrypted wallet still requires its passphrase.
- **Suspicious support request:** never provide wallet files, backups, passphrases, private keys, or remote access to your computer.

## Maintainer release checklist

Before describing onboarding as fully automatic, the project should:

- Operate at least two independently hosted, stable mainnet seed endpoints.
- Configure and test DNS seed discovery against real mainnet nodes.
- Publish a trusted bootstrap peer fallback and a documented recovery path.
- Verify first-run synchronization on a clean install for Linux, Windows and macOS.
- Test wallet backup and restore, including encrypted wallets.
- Publish realistic disk-space estimates based on measured chain data.
