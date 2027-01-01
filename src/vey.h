/*
 * This file is part of VEY P2Pool, a fork of P2Pool <https://github.com/SChernykh/p2pool>
 * Copyright (c) 2021-2026 SChernykh <https://github.com/SChernykh>
 * Copyright (c) 2026 The Veylorah Project
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, version 3.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#pragma once

// Veylorah (VEY) coinbase rules that P2Pool must follow.
//
// From block 16 to the end of the 6-year funding window, every VEY coinbase carries four
// funding outputs next to the miner's reward. Their amounts are fixed shares of one fifth
// of the block subsidy, and from fork v17 each one is a Carrot coinbase enote built with a
// PUBLIC, deterministic Janus anchor, so anyone can rebuild it exactly (see
// veylorah/src/cryptonote_core/cryptonote_tx_utils.cpp, "Option A").
//
// This file mirrors those rules. It does not decide them: the VEY node does.

#include <array>

namespace p2pool {

class Wallet;

namespace vey {

// Fork versions (veylorah/src/cryptonote_config.h, src/pq/pq_config.h)
constexpr uint8_t HARDFORK_VERSION_PQ_PAYMENT = 19;

// Proposed fork version that lets a funded coinbase carry more than one miner output
// (docs/VEY-CONSENSUS-CHANGE.md). Until the VEY node enforces it, the node accepts exactly one
// miner output per funded block, and a P2Pool block with several miner outputs is invalid.
// P2Pool therefore refuses to build templates on a funded chain below this version.
constexpr uint8_t HARDFORK_VERSION_POOL_COINBASE = 20;

// Funding window (veylorah/src/cryptonote_core/veylorah_reward_policy.h)
constexpr uint64_t FUNDING_START = 16;
constexpr uint64_t FUNDING_BLOCKS = 6ULL * 365 * 24 * 60 / 2;
constexpr uint64_t FUNDING_END = FUNDING_START + FUNDING_BLOCKS; // exclusive
constexpr std::array<uint64_t, 4> FUNDING_WEIGHTS{ { 572, 165, 119, 144 } };
constexpr size_t NUM_FUNDING_OUTPUTS = 4;

// Funding applies on mainnet and testnet only (stagenet has none)
bool funding_active(uint64_t height);

// Funding amounts for a given subsidy: the pool is subsidy / 5, split by FUNDING_WEIGHTS,
// integer rounding goes to the last (community) fund. Returns the pool amount.
uint64_t funding_amounts(uint64_t subsidy, std::array<uint64_t, NUM_FUNDING_OUTPUTS>& funds);

// The same split, starting from the pool amount (sum of the four funding outputs).
void funding_split_pool(uint64_t pool, std::array<uint64_t, NUM_FUNDING_OUTPUTS>& funds);

// Public Janus anchor of funding output `index` at `height`
carrot::janus_anchor funding_anchor(uint64_t height, size_t index);

// The four funding wallets of the current network (nullptr if the network has no funding)
const Wallet* funding_wallet(size_t index);

// Loads the funding wallets for the network type. Must be called once at startup.
bool init_funding(NetworkType type);

// The complete Carrot coinbase enote for funding output `index` (D_e included).
[[nodiscard]] bool build_funding_output(uint64_t height, size_t index, uint64_t amount, carrot::coinbase_tx_output& out);

// D_e of funding output `index`: it doesn't depend on the amount, so it finds the funding outputs in a block.
[[nodiscard]] bool funding_eph_pub_key(uint64_t height, size_t index, hash& eph_pub_key);

// Appends the four funding outputs for `height` to `outputs`, keeps the Carrot order (ascending K_o),
// and checks that no D_e, anchor or K_o repeats. `pool` is subsidy / 5.
[[nodiscard]] bool add_funding_outputs(uint64_t height, uint64_t pool, std::vector<carrot::coinbase_tx_output>& outputs);

// Splits a block's outputs into funding and miner outputs and checks the funding ones exactly.
// On success `miner_outputs` holds the rest in their original order and `pool` the funding total.
[[nodiscard]] bool take_funding_outputs(uint64_t height, const std::vector<carrot::coinbase_tx_output>& outputs, std::vector<carrot::coinbase_tx_output>& miner_outputs, uint64_t& pool);

// True if a block at this height and fork version must use the VEY funded coinbase layout
FORCEINLINE bool funded_carrot(uint64_t height, uint8_t major_version)
{
	return (major_version >= HARDFORK_VERSION_CARROT) && funding_active(height);
}

} // namespace vey

} // namespace p2pool
