// Copyright (c) 2026 The Veylorah Project
// SPDX-License-Identifier: GPL-3.0-only
// Prints the coinbase that the VEY node builds (construct_miner_tx) and checks it with the node's validator.
#include "cryptonote_core/cryptonote_tx_utils.h"
#include "cryptonote_basic/cryptonote_format_utils.h"
#include "cryptonote_basic/account.h"
#include "string_tools.h"
#include <iostream>
using namespace cryptonote;
static std::string hx(const void* p, size_t n){ return epee::string_tools::buff_to_hex_nodelimer(std::string((const char*)p, n)); }
int main(int argc, char** argv) {
  const network_type net = (argc > 1 && std::string(argv[1]) == "testnet") ? TESTNET : MAINNET;
  const uint64_t height = argc > 2 ? std::stoull(argv[2]) : 33000;
  const uint64_t generated = argc > 3 ? std::stoull(argv[3]) : 600000000000000000ULL;
  const uint64_t fee = argc > 4 ? std::stoull(argv[4]) : 12345678;
  const uint8_t hf = 19;
  account_base miner; miner.generate();
  transaction tx;
  if (!construct_miner_tx(height, 300000, generated, 0, fee, miner.get_keys().m_account_address, tx, blobdata(), 999, hf, net)) { std::cerr << "construct failed\n"; return 1; }
  uint64_t reward = 0; get_block_reward(300000, 0, generated, reward, hf);
  std::cout << "subsidy " << reward << " fee " << fee << "\n";
  std::vector<tx_extra_field> fields; parse_tx_extra(tx.extra, fields);
  tx_extra_additional_pub_keys keys; find_tx_extra_field_by_type(fields, keys);
  for (size_t i = 0; i < tx.vout.size(); ++i) {
    const auto& o = boost::get<txout_to_carrot_v1>(tx.vout[i].target);
    std::cout << "out " << tx.vout[i].amount << " " << hx(&o.key, 32) << " " << hx(&o.view_tag, 3) << " " << hx(&o.encrypted_janus_anchor, 16) << " " << hx(&keys.data[i], 32) << "\n";
  }
  std::cout << "valid " << validate_veylorah_funding(tx, height, reward, fee, hf, net) << "\n";
  std::cout << "extra " << hx(tx.extra.data(), tx.extra.size()) << "\n";
  return 0;
}
