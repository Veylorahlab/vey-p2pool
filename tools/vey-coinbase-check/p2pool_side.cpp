// Copyright (c) 2026 The Veylorah Project
// SPDX-License-Identifier: GPL-3.0-only
// VEY P2Pool check: funding outputs and a full P2Pool coinbase, printed for comparison with the VEY node code.
#include "common.h"
#include "crypto.h"
#include "carrot.h"
#include "wallet.h"
#include "vey.h"
#include "pool_block.h"
#include "side_chain.h"
#include <cstdio>
#include <random>
#include "thread_pool.h"

using namespace p2pool;

static std::string hx(const uint8_t* p, size_t n) { static const char* d = "0123456789abcdef"; std::string s; for (size_t i = 0; i < n; ++i) { s += d[p[i] >> 4]; s += d[p[i] & 15]; } return s; }

static bool random_wallet(Wallet& w, std::mt19937_64& rng)
{
	hash sec[2], pub[2];
	for (int k = 0; k < 2; ++k) {
		uint8_t buf[64];
		for (auto& b : buf) b = static_cast<uint8_t>(rng());
		sc_reduce(buf);
		memcpy(sec[k].h, buf, 32);
		ge_p3 p; ge_scalarmult_base_vartime(&p, sec[k].h); ge_p3_tobytes(pub[k].h, &p);
	}
	return w.assign(pub[0], pub[1], NetworkType::Mainnet);
}

int main(int argc, char** argv)
{
	const uint64_t height = argc > 1 ? strtoull(argv[1], nullptr, 10) : 33000;
	const uint64_t subsidy = argc > 2 ? strtoull(argv[2], nullptr, 10) : 34039962909144ULL;
	const uint64_t fee = argc > 3 ? strtoull(argv[3], nullptr, 10) : 12345678;
	const size_t miners = argc > 4 ? strtoull(argv[4], nullptr, 10) : 0;

	thread_pool_init();
	PoolBlock::s_precalculatedSharesLock = new ReadWriteLock();
	setvbuf(stdout, nullptr, _IONBF, 0);
	init_crypto_cache();
	if (!vey::init_funding(getenv("VEY_TESTNET") ? NetworkType::Testnet : NetworkType::Mainnet)) { printf("init_funding failed\n"); return 1; }

	std::array<uint64_t, 4> funds;
	const uint64_t pool = vey::funding_amounts(subsidy, funds);

	if (miners == 0) {
		for (size_t i = 0; i < 4; ++i) {
			carrot::coinbase_tx_output o;
			if (!vey::build_funding_output(height, i, funds[i], o)) { printf("build failed %zu\n", i); return 1; }
			printf("fund %llu %s %s %s %s\n", (unsigned long long)o.amount, hx(o.onetime_address.h, 32).c_str(), hx(o.vt.data, 3).c_str(), hx(o.anchor_enc.data, 16).c_str(), hx(o.eph_pub_key.h, 32).c_str());
		}
		return 0;
	}

	// A P2Pool coinbase paying `miners` wallets (miner share + fee split evenly) plus the funding outputs
	std::mt19937_64 rng(height * 7919 + miners);
	std::vector<Wallet> ws(miners, Wallet(nullptr));
	std::vector<const Wallet*> wallets;
	std::vector<uint64_t> amounts;
	const uint64_t miner_total = subsidy - pool + fee;
	uint64_t given = 0;
	for (size_t i = 0; i < miners; ++i) {
		if (!random_wallet(ws[i], rng)) { printf("wallet failed\n"); return 1; }
		wallets.push_back(&ws[i]);
		const uint64_t a = (i + 1 == miners) ? (miner_total - given) : (miner_total / miners);
		amounts.push_back(a); given += a;
	}

	PoolBlock b;
	b.m_majorVersion = 19;
	b.m_minorVersion = 20;
	b.m_timestamp = 1798770000;
	b.m_txinGenHeight = height;
	b.m_extraNonceSize = EXTRA_NONCE_SIZE;
	b.m_merkleTreeData = 0;
	b.m_merkleTreeDataSize = 1;
	for (auto& x : b.m_merkleRoot.h) x = static_cast<uint8_t>(rng());
	for (auto& x : b.m_txkeySec.h) x = static_cast<uint8_t>(rng());
	b.m_txkeySec.h[31] &= 0x0f;

	if (!carrot::build_coinbase_outputs(b.m_txkeySec, height, wallets, amounts, b.m_carrotOutputs)) { printf("miner outputs failed\n"); return 1; }
	if (!vey::add_funding_outputs(height, pool, b.m_carrotOutputs)) { printf("funding outputs failed\n"); return 1; }

	// Round trip through the funding check P2Pool peers run
	std::vector<carrot::coinbase_tx_output> rest; uint64_t pool_check = 0;
	const bool take_ok = vey::take_funding_outputs(height, b.m_carrotOutputs, rest, pool_check);

	PoolBlock::MainchainLayout layout;
	const std::vector<uint8_t> data = b.serialize_mainchain_data(&layout);
	printf("take %d pool %llu/%llu rest %zu\n", take_ok, (unsigned long long)pool_check, (unsigned long long)pool, rest.size());
	printf("minertx %s\n", hx(data.data() + layout.header_size, layout.miner_tx_size).c_str());

	if (argc > 5) {
		// Round trip through P2Pool's own block parser
		b.m_minerWallet = ws[0];
		for (auto& x : b.m_txkeySecSeed.h) x = static_cast<uint8_t>(rng());
		b.m_sidechainHeight = 100;
		b.m_difficulty = difficulty_type(1000000, 0);
		b.m_cumulativeDifficulty = difficulty_type(100000000, 0);
		std::vector<uint8_t> blob = data;
		const std::vector<uint8_t> side = b.serialize_sidechain_data();
		blob.insert(blob.end(), side.begin(), side.end());
		SideChain sc(nullptr, NetworkType::Mainnet, nullptr);
		PoolBlock c;
		const int r = c.deserialize(blob.data(), blob.size(), sc, false, false);
		printf("parse %d outputs %zu same %d nonce_size %llu\n", r, c.m_carrotOutputs.size(),
			(int)(c.m_carrotOutputs.size() == b.m_carrotOutputs.size() && std::equal(c.m_carrotOutputs.begin(), c.m_carrotOutputs.end(), b.m_carrotOutputs.begin(), [](const auto& x, const auto& y) { return x.onetime_address == y.onetime_address && x.eph_pub_key == y.eph_pub_key && x.amount == y.amount; })),
			(unsigned long long)c.m_extraNonceSize);
		if (r != 0) {
			// The merkle root of a single-chain block is the sidechain id: put it in and parse again
			memcpy(b.m_merkleRoot.h, c.m_sidechainId.h, HASH_SIZE);
			std::vector<uint8_t> blob2 = b.serialize_mainchain_data();
			blob2.insert(blob2.end(), side.begin(), side.end());
			PoolBlock c2;
			printf("parse with sidechain id as merkle root: %d\n", c2.deserialize(blob2.data(), blob2.size(), sc, false, false));
		}
		const std::vector<uint8_t> again = c.serialize_mainchain_data();
		printf("reserialize identical %d\n", (int)(again == data));
	}
	return 0;
}
void p2pool_usage() {}
