# VEY P2Pool

A decentralised mining pool for **Veylorah (VEY)**. There is no pool operator and no pool
fee: every miner runs a small P2Pool node next to their own VEY node, the P2Pool nodes keep a
shared side chain of shares, and every VEY block they find pays all recent miners directly in
the block's coinbase. Miners get pool-style payouts, and the network stays decentralised.

VEY P2Pool is a fork of [P2Pool](https://github.com/SChernykh/p2pool) by SChernykh (its `v5`
branch, with FCMP++, Carrot and RandomX v2 support), adapted to the VEY network. It is free
software under the GNU General Public License v3, like the original; see `LICENSE`. The
original README is kept as [docs/UPSTREAM-README.md](docs/UPSTREAM-README.md).

> **Status: not yet usable on VEY mainnet.** During VEY's 6-year funding window (blocks 16 to
> 1,576,815) the VEY node accepts exactly **one** miner output in a block's coinbase,
> next to the four funding outputs. A P2Pool block pays one output per miner, so the network
> needs a consensus change first. VEY P2Pool is ready for it and refuses to mine until the
> network reaches that fork. See [docs/VEY-CONSENSUS-CHANGE.md](docs/VEY-CONSENSUS-CHANGE.md).

## What is different from the original

| | VEY P2Pool |
|---|---|
| Network | VEY mainnet, testnet and stagenet; address prefixes 124 / 121 / 24 (mainnet addresses start with `M`) |
| Fork schedule | VEY: v1–v16 at heights 1–16, v17 (FCMP++, Carrot, RandomX v2) at 24,000, v18 at 24,720, v19 (post-quantum payments) at 32,410 |
| Coinbase | the four VEY funding outputs (deterministic Carrot enotes, subsidy / 5) are added next to the miner outputs and checked exactly; the merge mining tag is carried inside the extra nonce, because a funded VEY coinbase allows only additional pubkeys, nonce and padding in `tx_extra` |
| Transactions | from v19 only the node's `get_miner_data` backlog is used (it leaves out post-quantum payments and deposits, whose fee is not what a miner may claim) |
| Side chains | `vey`, `vey-mini`, `vey-nano`: own names, so their consensus IDs never match an upstream side chain |
| Ports | node RPC 58081, node ZMQ pub 58083, stratum 3350, P2P 37950 / 37951 (mini) / 37952 (nano) |
| Seeds | `seeds.p2pool.veylorah.co.uk` (and `seeds-mini.`, `seeds-nano.`) |

## Documentation

- [docs/VEY-P2POOL.md](docs/VEY-P2POOL.md): build, run a node, point XMRig at it
- [docs/VEY-CONSENSUS-CHANGE.md](docs/VEY-CONSENSUS-CHANGE.md): the fork VEY needs first
- [tools/vey-coinbase-check](tools/vey-coinbase-check): checks P2Pool's VEY coinbase against the VEY node's own code
- Original P2Pool documentation: `docs/` (command line, console commands, Tor, I2P, systemd)

## Licence and credits

P2Pool: Copyright (c) 2021-2026 SChernykh and contributors, GPL-3.0.
VEY changes: Copyright (c) 2026 The Veylorah Project, GPL-3.0.
