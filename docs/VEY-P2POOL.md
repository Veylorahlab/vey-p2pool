# Running VEY P2Pool

> VEY P2Pool can only mine on mainnet after the "pool coinbase" fork
> ([VEY-CONSENSUS-CHANGE.md](VEY-CONSENSUS-CHANGE.md)). Until then it starts, syncs with its
> peers and serves XMRig, but it makes no block templates on mainnet and says so in its log.

## How it fits together

```
XMRig  --stratum-->  p2pool  --RPC 58081 + ZMQ 58083-->  veylorahd (your own VEY node)
                       |
                       +--P2P 37950--> other VEY P2Pool nodes (the shared side chain)
```

Every miner (or every household / mining farm) runs one VEY node and one P2Pool node. XMRig
connects to the local P2Pool. Your address goes into P2Pool, not XMRig.

## 1. The VEY node

Use VEY node **v0.20.0.0 or newer** (post-quantum payments, fork v19), fully synced. Start it
with the ZMQ pub feed that P2Pool listens to:

```
./veylorahd --zmq-pub tcp://127.0.0.1:58083 --out-peers 32 --in-peers 64 --non-interactive
```

- RPC stays on its default `127.0.0.1:58081`. P2Pool uses `get_miner_data`, `submit_block` and
  `calc_pow`, which are not available on a restricted RPC port, so do **not** point P2Pool at a
  node started with `--restricted-rpc`, and do not expose 58081 to the internet.
- ZMQ RPC (`--zmq-rpc-bind-port`, default 58082) is not needed by P2Pool; the pub feed on 58083
  is. Do not start the node with `--no-zmq`.
- If the node has an RPC login, give it to P2Pool with `--rpc-login user:password`.

## 2. Build P2Pool

Linux (Ubuntu 24.04 or newer), about 1 GB of free disk for the build:

```
sudo apt install git build-essential cmake libuv1-dev libzmq3-dev libcurl4-openssl-dev
git clone --depth 1 https://github.com/Veylorahlab/veylorah
git clone -b vey-main https://github.com/Veylorahlab/vey-p2pool
cd vey-p2pool
git submodule update --init --depth 1 external/src/RandomX external/src/rapidjson external/src/robin-hood-hashing external/src/cppzmq external/src/miniupnp external/src/grpc
git -C external/src/grpc submodule update --init --depth 1 third_party/boringssl-with-bazel
mkdir build && cd build
cmake .. -DVEYLORAH_SOURCE_DIR=$HOME/veylorah -DWITH_GRPC=OFF
make -j$(nproc)
```

(The `grpc` submodule is only needed for the TLS library inside it; the rest of it is not built.)

`VEYLORAH_SOURCE_DIR` must point at a veylorah checkout that matches the running VEY nodes: the
build reads the mainnet funding configuration from its `src/veylorah_mainnet_config.h`. Without
it the build works for testnet and stagenet only. `-DWITH_GRPC=OFF` leaves out merge mining with
other chains, which VEY does not use, and saves a very large download.

## 3. Run P2Pool

```
./p2pool --host 127.0.0.1 --rpc-port 58081 --zmq-port 58083 --wallet YOUR_VEY_ADDRESS --stratum 0.0.0.0:3350 --p2p 0.0.0.0:37950
```

- `YOUR_VEY_ADDRESS` is your VEY **main** address (starts with `M`). Subaddresses and integrated
  addresses can't receive coinbase outputs.
- Small miners should use `--mini` (side chain `vey-mini`, P2P port 37951), very small ones
  `--nano` (`vey-nano`, 37952). All nodes on one side chain must use the same one.
- Open TCP 37950 (or 37951 / 37952) in the firewall so other P2Pool nodes can reach you.
  Stratum 3350 only needs to be open to your own mining computers.
- `--data-api /var/lib/vey-p2pool/api --local-api` writes JSON statistics
  (`pool/stats`, `network/stats`, `local/stratum`) that a web page or the website's hashrate
  monitor can read.
- `--light-mode` saves 2 GB of RAM if this computer doesn't mine itself.
- Type `status` in the P2Pool console to see your shares, hashrate and payouts.

A systemd example is in [SYSTEMD.MD](SYSTEMD.MD) (change the binary path and arguments to the ones above).

### Seed nodes

New P2Pool nodes find each other through `seeds.p2pool.veylorah.co.uk`,
`seeds-mini.p2pool.veylorah.co.uk` and `seeds-nano.p2pool.veylorah.co.uk`. Point each name (DNS A
records) at one or more public VEY P2Pool nodes running that side chain. Until those exist,
connect nodes to each other with `--addpeers IP:37950,IP:37950`.

## 4. Point XMRig at it

Use XMRig 6.26.0 or newer, RandomX v2 (`rx/2`), **fast mode** (XMRig 6.26.0's light mode gives
wrong `rx/2` results). `config.json` pool entry:

```json
"pools": [
    {
        "algo": "rx/2",
        "url": "127.0.0.1:3350",
        "user": "my-computer",
        "pass": "x",
        "tls": false,
        "keepalive": true
    }
]
```

or on the command line: `./xmrig -o 127.0.0.1:3350 -a rx/2 -u my-computer`. For other
computers on your network use the P2Pool computer's LAN address instead of 127.0.0.1. Ready-made
configs for Windows, macOS and Linux are on https://veylorah.co.uk/mining-guide.html.

## Differences that matter to operators

- From fork v19 the P2Pool mempool is filled only from the node's miner data (sent with every new
  block), so transactions that arrive between blocks wait for the next block template. This
  keeps post-quantum payments and deposits, whose fees P2Pool cannot account for, out of P2Pool
  blocks.
- Funded blocks are always relayed between P2Pool nodes with their outputs (no "pruned" blobs).
- On a funded chain the template never goes into the block-weight penalty zone.

## Not verified yet

- End to end on a running VEY network: needs the fork in VEY-CONSENSUS-CHANGE.md, then a VEY
  testnet run with two or more P2Pool nodes and XMRig, including a found block.
- The upstream `v5` branch this fork is based on is itself marked "work in progress" upstream.
- The upstream unit tests (`tests/`) use the original network's data and fail on this fork.
