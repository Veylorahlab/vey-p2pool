# VEY coinbase check

Checks that VEY P2Pool builds a VEY coinbase exactly as the VEY node expects, using the node's
own code as the reference.

| Program | Built against | Does |
|---|---|---|
| `p2pool_side` (`p2pool_side.cpp`) | this repository's objects | `p2pool_side H SUBSIDY FEE 0`: prints P2Pool's four funding outputs. `p2pool_side H SUBSIDY FEE N [rt]`: builds a full P2Pool coinbase paying N miners plus the funding outputs, prints the miner transaction as hex; with `rt`, also round-trips the whole block through P2Pool's parser. `VEY_TESTNET=1` for testnet. |
| `node_build` (`node_build.cpp`) | a VEY node build tree | `node_build mainnet|testnet H GENERATED FEE`: prints the coinbase that the node's `construct_miner_tx` makes and checks it with `validate_veylorah_funding` |
| `node_check` (`node_check.cpp`) | a VEY node build tree | `node_check H GENERATED FEE HEX`: runs a miner transaction through the node's parser, output type and order checks, Carrot loading, amount sum, extra size and `validate_veylorah_funding` |

## Results (1 January 2027, VEY v0.20.0.0 source, height 33000, subsidy 34,039,962,909,144)

- The four funding outputs from `p2pool_side` equal the node's byte for byte (amount, `K_o`,
  view tag, encrypted anchor, `D_e`), on mainnet and on testnet.
- P2Pool coinbase with 1 miner output: passes every node check, including
  `validate_veylorah_funding`.
- P2Pool coinbase with 3 and with 40 miner outputs: passes every node check except
  `validate_veylorah_funding` (rule "exactly 5 outputs"). See ../../docs/VEY-CONSENSUS-CHANGE.md.
- A funded P2Pool block (3 miners) parses back with P2Pool's own parser (result 0) and
  re-serialises to identical bytes.

## Building

`p2pool_side`: build VEY P2Pool first (`build/`), then compile `p2pool_side.cpp` with the same
flags as `src/vey.cpp` and link it with every object of the `p2pool` target except `main.cpp.o`
(plus the same libraries).

`node_build`, `node_check`: in a configured and built veylorah tree (Ninja), compile with the
flags of any `src/blockchain_utilities` tool and link with that tool's `LINK_LIBRARIES`
(`libcryptonote_core.a`, `libcarrot_impl.a`, `libcncrypto.a`, ... from `build.ninja`). If that
tree was built with `-march=native` on a different CPU, rebuild `src/crypto/crypto-ops.c` on this
one and replace it in a copy of `libcncrypto.a` (`ar r`).
