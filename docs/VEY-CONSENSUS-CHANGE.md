# The VEY fork that P2Pool needs: several miner outputs in a funded coinbase

**Decision needed from the VEY protocol maintainers before VEY P2Pool can mine on mainnet.**
Nothing in this repository changes VEY consensus; this document describes the change and
what VEY P2Pool already does to follow it.

## Today's rule

From block 16 until the end of the 6-year funding window (the last funded block is
1,576,815), every VEY coinbase from fork v17 must be exactly this
(`veylorah/src/cryptonote_core/cryptonote_tx_utils.cpp`, `validate_veylorah_funding_carrot`):

1. exactly **5** Carrot outputs;
2. `tx_extra`: exactly one additional-pubkeys field with 5 keys, no main tx pubkey, otherwise
   only nonce and padding;
3. the four funding enotes (deterministic public anchors), each exactly once;
4. the **single** remaining output carries `miner share + fees`.

`veylorah_miner_output_index` (used by `get_block_template`'s `miner_output_index`) also
assumes exactly one miner output.

## Why P2Pool can't work under it

P2Pool pays every miner in its PPLNS window directly in the coinbase: one output per miner.
With rule 1 and rule 4, any P2Pool block with more than one miner in the window is invalid.
This was checked, not assumed: `tools/vey-coinbase-check` builds P2Pool coinbases and runs
them through the VEY node's own validator. With one miner output the block passes every check;
with 3 or 40 miner outputs it passes parsing, output types, Carrot loading, output order, extra
size and the amount sum, and fails only `validate_veylorah_funding`.

A "lottery" variant (pay the whole miner share to one miner picked in proportion to their
shares) would be valid today, but it gives every miner exactly the same payout frequency and
variance as solo mining, which defeats the purpose of a pool. It is not implemented.

## Proposed rule (fork v20, "pool coinbase")

For a funded block at fork version **v20 or later**, replace rules 1, 2 and 4 with:

1. **4 + M** Carrot outputs, with **1 ≤ M ≤ FCMP_PLUS_PLUS_MAX_MINER_OUTPUTS − 4**;
2. `tx_extra`: exactly one additional-pubkeys field with **4 + M** keys, no main tx pubkey,
   otherwise only nonce and padding (unchanged apart from the count);
3. unchanged: each of the four funding enotes appears exactly once, built exactly as today;
4. the **M** remaining outputs together carry exactly `miner share + fees`
   (`split(subsidy).miner + fee`); each has a non-zero amount.

Everything else stays as it is: Carrot output types, strictly ascending `K_o`, no repeated
`D_e` or anchor, the extra-size limit (`MAX_TX_EXTRA_SIZE + 32 × outputs`, which already scales
with the output count), the 60-block unlock, the total reward. Blocks with M = 1 stay valid, so
ordinary miners and pools are not affected. The funding outputs, their amounts and their
recipients do not change at all.

### Node code to change (for review by the protocol maintainer)

- `validate_veylorah_funding_carrot`: take `hf_version`; at v20+ accept `tx.vout.size() >= 5`,
  additional-pubkeys count `== tx.vout.size()`, and check that the outputs that are not funding
  enotes sum to `amounts.miner + fee` (instead of "exactly one remaining output").
- `veylorah_miner_output_index`: at v20+ there can be several miner outputs; keep returning the
  first one for `get_block_template` (whose own template still has one), or return a list.
- `hardforks.cpp`, `veylorah_upgrade_heights.h`: a v20 entry with the agreed height, and
  `MAX_HF_VERSION`, `HF_VERSION_*` constant, the PQ static_asserts that expect v19 to be the
  newest version.
- Wallet (`wallet/coinbase_decoy_allowance.h`): review the "outputs per coinbase" assumption
  used for legacy decoy selection.
- Tests: funded coinbases with M = 1, 2, 100 and the maximum; a block whose miner outputs sum to
  one atomic unit more or less than allowed; a missing, repeated or altered funding enote.

This is a hard fork: every node, pool and exchange must upgrade before the activation height.

## What VEY P2Pool already does

- Builds the four funding outputs exactly as the node does (`src/vey.cpp`), from the funding
  addresses and manifest hash in the VEY source tree it is built against (it does not keep its
  own copy). Checked byte for byte against the node's `construct_miner_tx` on mainnet and
  testnet (`tools/vey-coinbase-check`).
- Splits `total reward − subsidy / 5` among the miners with P2Pool's usual PPLNS rules.
- Never lets a funded template go into the block-weight penalty zone, so the subsidy (and the
  funding total) is always the full base reward.
- Checks the funding outputs of every share it receives before it checks the miner outputs.
- Puts the merge mining tag inside the extra nonce, so `tx_extra` holds only what rule 2 allows.
- Refuses to build templates on a funded chain below v20 (it logs why once a minute).

When the fork is agreed, set `vey::HARDFORK_VERSION_POOL_COINBASE` (`src/vey.h`) to its version
number if it is not 20, add its height to `external/src/hardforks/hardforks.cpp`, and test on
the VEY testnet first.
