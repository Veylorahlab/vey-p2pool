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

#include "common.h"
#include "vey.h"
#include "carrot.h"
#include "wallet.h"
#include "keccak.h"
#include "crypto.h"

#include <string>

// The funding addresses and the manifest hash are consensus constants of the VEY node. They are
// not copied into this repository: the build reads them from the VEY source tree
// (-DVEYLORAH_SOURCE_DIR=..., file src/veylorah_mainnet_config.h), so P2Pool always uses exactly
// what the node uses.
#ifdef VEY_MAINNET_CONFIG_H
#include VEY_MAINNET_CONFIG_H
#define VEY_HAVE_MAINNET_CONFIG 1
#else
#define VEY_HAVE_MAINNET_CONFIG 0
#endif

LOG_CATEGORY(VEY)

namespace p2pool {

namespace vey {

static NetworkType s_network = NetworkType::Invalid;
static Wallet* s_fundingWallets[NUM_FUNDING_OUTPUTS] = {};
static std::string s_anchorDomainPrefix;

bool funding_active(uint64_t height)
{
	if ((s_network != NetworkType::Mainnet) && (s_network != NetworkType::Testnet)) {
		return false;
	}
	return (height >= FUNDING_START) && (height < FUNDING_END);
}

void funding_split_pool(uint64_t pool, std::array<uint64_t, NUM_FUNDING_OUTPUTS>& funds)
{
	uint64_t assigned = 0;
	for (size_t i = 0; i < NUM_FUNDING_OUTPUTS - 1; ++i) {
		// Quotient/remainder form, exactly as the node computes it
		funds[i] = (pool / 1000) * FUNDING_WEIGHTS[i] + ((pool % 1000) * FUNDING_WEIGHTS[i]) / 1000;
		assigned += funds[i];
	}
	funds[NUM_FUNDING_OUTPUTS - 1] = pool - assigned;
}

uint64_t funding_amounts(uint64_t subsidy, std::array<uint64_t, NUM_FUNDING_OUTPUTS>& funds)
{
	const uint64_t pool = subsidy / 5;
	funding_split_pool(pool, funds);
	return pool;
}

carrot::janus_anchor funding_anchor(uint64_t height, size_t index)
{
	// anchor = first 16 bytes of cn_fast_hash(domain); an all-zero anchor is re-derived with "/nonzero/<n>"
	const std::string domain = s_anchorDomainPrefix + std::to_string(height) + '/' + std::to_string(index);

	carrot::janus_anchor anchor;
	for (uint32_t retry = 0;; ++retry) {
		const std::string d = retry ? (domain + "/nonzero/" + std::to_string(retry)) : domain;

		uint8_t md[HASH_SIZE];
		keccak(reinterpret_cast<const uint8_t*>(d.data()), static_cast<int>(d.size()), md);
		memcpy(anchor.data, md, CARROT_JANUS_ANCHOR_BYTES);

		if (!(anchor == carrot::janus_anchor{})) {
			return anchor;
		}
	}
}

const Wallet* funding_wallet(size_t index)
{
	return (index < NUM_FUNDING_OUTPUTS) ? s_fundingWallets[index] : nullptr;
}

bool init_funding(NetworkType type)
{
	s_network = type;

	for (Wallet*& w : s_fundingWallets) {
		delete w;
		w = nullptr;
	}

	if (type == NetworkType::Mainnet) {
#if VEY_HAVE_MAINNET_CONFIG
		if (!veylorah_mainnet::configured) {
			LOGERR(0, "the VEY source tree used for this build has no mainnet funding configuration");
			return false;
		}

		for (size_t i = 0; i < NUM_FUNDING_OUTPUTS; ++i) {
			Wallet* w = new Wallet(nullptr);
			if (!w->decode(veylorah_mainnet::funding_addresses[i]) || (w->get_type() != NetworkType::Mainnet)) {
				LOGERR(0, "funding address " << i << " from the VEY source tree is not a valid VEY mainnet main address");
				delete w;
				return false;
			}
			s_fundingWallets[i] = w;
		}

		s_anchorDomainPrefix = std::string("Veylorah/mainnet/funding-v2/") + veylorah_mainnet::manifest_sha256 + '/';
		return true;
#else
		LOGERR(0, "this build has no VEY mainnet funding configuration. Rebuild with -DVEYLORAH_SOURCE_DIR=<path to the veylorah source>");
		return false;
#endif
	}

	if (type == NetworkType::Testnet) {
		// Public disposable test keys of the VEY test networks: spend key byte 0 = 101 + 2i, view key byte 0 = 102 + 2i
		for (size_t i = 0; i < NUM_FUNDING_OUTPUTS; ++i) {
			hash spend_sec, view_sec, spend_pub, view_pub;
			spend_sec.h[0] = static_cast<uint8_t>(101 + i * 2);
			view_sec.h[0] = static_cast<uint8_t>(102 + i * 2);

			ge_p3 point;
			ge_scalarmult_base_vartime(&point, spend_sec.h);
			ge_p3_tobytes(spend_pub.h, &point);
			ge_scalarmult_base_vartime(&point, view_sec.h);
			ge_p3_tobytes(view_pub.h, &point);

			Wallet* w = new Wallet(nullptr);
			if (!w->assign(spend_pub, view_pub, NetworkType::Testnet)) {
				LOGERR(0, "couldn't build VEY testnet funding key " << i);
				delete w;
				return false;
			}
			s_fundingWallets[i] = w;
		}

		s_anchorDomainPrefix = "Veylorah/devnet/funding-v2/";
		return true;
	}

	// Stagenet: no funding
	return true;
}

namespace {

struct FundingSecrets
{
	carrot::janus_anchor anchor;
	hash eph_priv_key;
	hash eph_pub_key;
	hash sender_receiver_secret;
	hash contextualized_sender_receiver_secret;
};

bool funding_secrets(uint64_t height, size_t index, FundingSecrets& s)
{
	const Wallet* w = funding_wallet(index);
	if (!w) {
		return false;
	}

	s.anchor = funding_anchor(height, index);

	return carrot::gen_eph_privkey(s.anchor, height, *w, s.eph_priv_key) &&
		carrot::gen_eph_pubkey(s.eph_priv_key, s.eph_pub_key) &&
		carrot::gen_sender_receiver_secret(s.eph_priv_key, w->view_public_key(), s.sender_receiver_secret) &&
		((s.contextualized_sender_receiver_secret = carrot::gen_contextualized_sender_receiver_secret(s.sender_receiver_secret, s.eph_pub_key, height)), true);
}

} // namespace

bool funding_eph_pub_key(uint64_t height, size_t index, hash& eph_pub_key)
{
	FundingSecrets s;
	if (!funding_secrets(height, index, s)) {
		return false;
	}
	eph_pub_key = s.eph_pub_key;
	return true;
}

bool build_funding_output(uint64_t height, size_t index, uint64_t amount, carrot::coinbase_tx_output& out)
{
	FundingSecrets s;
	if (!funding_secrets(height, index, s)) {
		return false;
	}

	std::vector<carrot::coinbase_output_input> in(1);
	in[0].spend_public_key = funding_wallet(index)->spend_public_key();
	in[0].sender_receiver_secret = s.sender_receiver_secret;
	in[0].contextualized_sender_receiver_secret = s.contextualized_sender_receiver_secret;
	in[0].anchor = s.anchor;
	in[0].amount = amount;

	std::vector<carrot::coinbase_tx_output> res;
	if (!carrot::batch_coinbase_outputs(height, in, res) || (res.size() != 1) || !res[0].valid) {
		return false;
	}

	out = res[0];
	out.eph_pub_key = s.eph_pub_key;
	out.amount = amount;
	out.valid = true;
	return true;
}

static bool check_unique(const std::vector<carrot::coinbase_tx_output>& outputs)
{
	// Carrot: strictly ascending K_o, no repeated D_e. Sorting already happened, so neighbours are enough for K_o.
	for (size_t i = 1; i < outputs.size(); ++i) {
		if (!(outputs[i - 1] < outputs[i])) {
			return false;
		}
	}

	std::vector<hash> keys;
	keys.reserve(outputs.size());
	for (const auto& o : outputs) {
		keys.emplace_back(o.eph_pub_key);
	}
	std::sort(keys.begin(), keys.end());
	return std::adjacent_find(keys.begin(), keys.end()) == keys.end();
}

bool add_funding_outputs(uint64_t height, uint64_t pool, std::vector<carrot::coinbase_tx_output>& outputs)
{
	std::array<uint64_t, NUM_FUNDING_OUTPUTS> funds;
	funding_split_pool(pool, funds);

	for (size_t i = 0; i < NUM_FUNDING_OUTPUTS; ++i) {
		carrot::coinbase_tx_output o;
		if (!build_funding_output(height, i, funds[i], o)) {
			LOGERR(1, "couldn't build VEY funding output " << i << " at height " << height);
			return false;
		}
		outputs.emplace_back(o);
	}

	std::sort(outputs.begin(), outputs.end());

	if (!check_unique(outputs)) {
		LOGERR(1, "VEY coinbase at height " << height << " has a repeated K_o or D_e");
		return false;
	}

	return true;
}

bool take_funding_outputs(uint64_t height, const std::vector<carrot::coinbase_tx_output>& outputs, std::vector<carrot::coinbase_tx_output>& miner_outputs, uint64_t& pool)
{
	miner_outputs.clear();
	pool = 0;

	if (outputs.size() < NUM_FUNDING_OUTPUTS + 1) {
		return false;
	}

	std::array<size_t, NUM_FUNDING_OUTPUTS> found;
	std::vector<bool> is_fund(outputs.size(), false);

	for (size_t i = 0; i < NUM_FUNDING_OUTPUTS; ++i) {
		hash d_e;
		if (!funding_eph_pub_key(height, i, d_e)) {
			return false;
		}

		size_t n = 0;
		for (size_t j = 0; j < outputs.size(); ++j) {
			if (outputs[j].eph_pub_key == d_e) {
				found[i] = j;
				++n;
			}
		}

		if ((n != 1) || is_fund[found[i]]) {
			return false;
		}

		is_fund[found[i]] = true;

		if (pool + outputs[found[i]].amount < pool) {
			return false;
		}
		pool += outputs[found[i]].amount;
	}

	// Amounts must be the exact split of their total, and every field of every funding output must match
	std::array<uint64_t, NUM_FUNDING_OUTPUTS> funds;
	funding_split_pool(pool, funds);

	for (size_t i = 0; i < NUM_FUNDING_OUTPUTS; ++i) {
		carrot::coinbase_tx_output expected;
		if (!build_funding_output(height, i, funds[i], expected)) {
			return false;
		}

		const carrot::coinbase_tx_output& o = outputs[found[i]];
		if ((o.amount != expected.amount) ||
			!(o.onetime_address == expected.onetime_address) ||
			!(o.anchor_enc == expected.anchor_enc) ||
			memcmp(o.vt.data, expected.vt.data, CARROT_VIEW_TAG_BYTES) ||
			!(o.eph_pub_key == expected.eph_pub_key)) {
			return false;
		}
	}

	for (size_t j = 0; j < outputs.size(); ++j) {
		if (!is_fund[j]) {
			miner_outputs.emplace_back(outputs[j]);
		}
	}

	return true;
}

} // namespace vey

} // namespace p2pool
