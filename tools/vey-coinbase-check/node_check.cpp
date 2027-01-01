// Copyright (c) 2026 The Veylorah Project
// SPDX-License-Identifier: GPL-3.0-only
// Checks a miner transaction (hex) with the VEY node's own coinbase rules for a funded block.
#include "cryptonote_core/cryptonote_tx_utils.h"
#include "cryptonote_basic/cryptonote_format_utils.h"
#include "cryptonote_core/tx_verification_utils.h"
#include "carrot_impl/format_utils.h"
#include "string_tools.h"
#include <iostream>
using namespace cryptonote;
int main(int argc, char** argv) {
  const network_type net = MAINNET;
  const uint64_t height = std::stoull(argv[1]);
  const uint64_t generated = std::stoull(argv[2]);
  const uint64_t fee = std::stoull(argv[3]);
  std::string blob;
  if (!epee::string_tools::parse_hexstr_to_binbuff(std::string(argv[4]), blob)) { std::cout << "bad hex\n"; return 1; }
  transaction tx;
  if (!parse_and_validate_tx_from_blob(blob, tx)) { std::cout << "parse FAILED\n"; return 1; }
  uint64_t reward = 0; get_block_reward(300000, 0, generated, reward, 19);
  std::cout << "parsed: version " << tx.version << " unlock " << tx.unlock_time << " outputs " << tx.vout.size() << " extra " << tx.extra.size() << " bytes\n";
  std::cout << "output types ok: " << check_output_types(tx, 19) << "\n";
  std::cout << "outputs sorted (K_o) ok: " << check_transaction_output_pubkeys_order(tx, 19) << "\n";
  std::cout << "extra size ok: " << (tx.extra.size() < 1060 + tx.vout.size() * 32) << "\n";
  std::vector<carrot::CarrotCoinbaseEnoteV1> enotes;
  std::cout << "carrot coinbase load ok: " << carrot::try_load_carrot_from_coinbase_transaction_v1(tx, enotes) << " (" << enotes.size() << " enotes)\n";
  uint64_t sum = 0; for (auto& o : tx.vout) sum += o.amount;
  std::cout << "amount sum == subsidy + fee: " << (sum == reward + fee) << "\n";
  std::cout << "funding rules (node, current consensus): " << validate_veylorah_funding(tx, height, reward, fee, 19, net) << "\n";
  std::vector<tx_extra_field> fields; std::cout << "extra parses: " << parse_tx_extra(tx.extra, fields) << " fields " << fields.size() << "\n";
  for (auto& f : fields) std::cout << "  field " << f.type().name() << "\n";
  return 0;
}
