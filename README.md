# Virtual Space Meshnet

A peer-to-peer spatial overlay mesh library in C++14 built on ZeroMQ (`radio`/`dish` UDP sockets), FlatBuffers, and N-dimensional QuickHull. Nodes discover neighbors from spatial coordinates, maintain a bounded local mesh using sphere inversion and convex hulls, synchronize logical clocks, and propagate spatially filtered entity updates.

## Overview & Architecture

Each node runs a `MeshNode` that ties together:

- **Overlay topology (`PeerTracker` + `QuickHull`)** — Tracks known peers, filters candidates by `group_mask`, keeps explicitly latched bootstrap/pinned peers, and selects interior-hull neighbors by inverting candidate coordinates around the node's own position and computing the convex hull (constrained to include the origin).
- **Spatial entity state (`EgoSphere`)** — Stores expiring entities (`expiry != 0`), forwards zero-expiry entities as message-only updates without storing them, deduplicates updates using a bounded `(name, timestamp)` set, enforces `range`, `hop_limit`, `group_mask`, and `Filter::NEAREST` rules, and notifies an optional `EntityUpdateHandler`.
- **Clock sync (`TimeSync`)** — Maintains a smoothed offset estimate relative to an injected local clock, updated from direct 1-hop peer messages (`hops == 1 && timestamp > 0`).
- **Transport (`Transport` / `ZmqTransport` / `ZmqTimers`)** — Abstracts message I/O and periodic timers. The bundled `ZmqTransport` uses ZeroMQ draft `radio`/`dish` UDP sockets and `zmq_timers_*`.
- **Observability (`Logger` + `Graphviz`)** — Emits structured level-filtered trace/event callbacks carrying raw FlatBuffers payloads that `Graphviz` can consume to export DOT topology graphs.

```mermaid
flowchart TB
    subgraph App["Application / Integrator"]
        User["Node Loop & Entity Updates"]
        GV["Graphviz (DOT Export)"]
    end

    subgraph Core["vsm Core Library"]
        MN["MeshNode (Orchestrator & Message Routing)"]
        PT["PeerTracker (Neighbor Selection & Group Mask)"]
        ES["EgoSphere (Entity Cache, Filtering & Expiry)"]
        TS["TimeSync (Offset Estimate)"]
        QH["QuickHull (Sphere Inversion & Convex Hull)"]
        LG["Logger (Event & Trace Callbacks)"]
        TR["Transport (Abstract Interface)"]
    end

    subgraph Net["ZeroMQ Transport"]
        ZT["ZmqTransport (UDP Radio/Dish)"]
        ZM["ZmqTimers (Periodic Callbacks)"]
    end

    Wire["FlatBuffers Messages (msg_types.fbs)"]

    User -->|"updateEntities / getEntities"| MN
    MN --> PT
    MN --> ES
    MN --> TS
    MN --> TR
    MN -.->|"TRACE events"| LG
    PT -->|"interior hull neighbors"| QH
    PT -.->|"events"| LG
    ES -->|"nearestPeer / group_mask"| PT
    ES -.->|"events"| LG
    ZT -->|"implements"| TR
    ZT --> ZM
    ZT <--> Wire
    LG -.->|"SOURCE_UPDATE_RECEIVED"| GV
```

## Key Components

All public headers live under `include/vsm/` in namespace `vsm`.

| Header | Primary Symbol(s) | Role |
| --- | --- | --- |
| `mesh_node.hpp` | `MeshNode`, `MessageBuffer`, `Locked<T>` | Non-copyable orchestrator owning `EgoSphere`, `PeerTracker`, and `TimeSync`; registers transport receive/timer callbacks, verifies incoming FlatBuffers messages, syncs time on 1-hop updates, batches outgoing entity updates (`entity_updates_size`, default `7000` bytes), supports `spectator` mode, and exposes mutex-guarded `getEntities()`. |
| `peer_tracker.hpp` | `PeerTracker`, `Peer`, `distanceSqr`, `add32` | Tracks discovered peers and sequence numbers, supports `latchPeer()` pinning and tracking expiry, filters peers by `group_mask`, selects interior-hull neighbors via `QuickHull`, and resolves `nearestPeer()` by squared Euclidean distance. |
| `ego_sphere.hpp` | `EgoSphere`, `EntityUpdate`, `EntityTimestamp`, `EntityLookup` | Handles `receiveEntityUpdates()`, `deleteEntity()`, and `expireEntities()`; enforces deduplication (`timestamp_lookup_size`, default `1024`, trimming the oldest half when full), `group_mask`, `range`, `hop_limit`, and `Filter::NEAREST`; invokes optional `EntityUpdateHandler`. |
| `time_sync.hpp` | `TimeSync` | Tracks an offset relative to a supplied `local_clock` (default: `steady_clock` nanoseconds) with weighted smoothing via `syncTime(time, weight)` and conversions `fromLocalTime()` / `toLocalTime()`. |
| `transport.hpp` | `Transport` | Pure virtual interface for `getAddress()`, `connect()`, `disconnect()`, `transmit()`, `addReceiver()`, `addTimer()`, and `poll()`. `connect`, `disconnect`, and `transmit` are expected to be thread-safe. |
| `zmq_transport.hpp` | `ZmqTransport` | `Transport` implementation using ZeroMQ `radio`/`dish` sockets (default bind address `"udp://*:11511"`) and group subscriptions via `zmq_join`. |
| `zmq_timers.hpp` | `ZmqTimers` | RAII wrapper over the ZeroMQ draft `zmq_timers_*` C API (`add`, `cancel`, `set_interval`, `reset`, `timeout`, `execute`). |
| `quick_hull.hpp` | `QuickHull`, `PointHash`, `PointSet` | N-dimensional wrapper around `tomilov/quickhull` providing `convexHull()` (with infinite-coordinate handling and degenerate lower-dimensional fallback) and `sphereInversion()`. |
| `graphviz.hpp` | `Graphviz`, `Graphviz::Node` | Header-only helper that tracks latest peer lists by sequence via `receivePeerUpdates()` and writes a directed DOT file with fixed 2D `pos="x,y!"` positions via `saveGraph()`. |
| `logger.hpp` | `Logger`, `Error`, `getNow<Duration>()` | Level-filtered callback registry (`TRACE`, `DEBUG`, `INFO`, `WARN`, `ERROR`, `FATAL`) with configurable clock and `Error{msg, type, code}` plus optional raw buffer pointers. |
| `msg_types_generated.h` | `Message`, `NodeInfo`, `Entity`, `Filter` (+ `*T` object API) | FlatBuffers C++ bindings generated from `msg_types.fbs` via `genmsgs.sh`. |

### Message Schema (`msg_types.fbs`)

| Type | Fields & Defaults |
| --- | --- |
| `Message` | `timestamp:int64`, `hops:uint32 = 1`, `source:NodeInfo`, `peers:[NodeInfo]`, `entities:[Entity]` |
| `NodeInfo` | `name:string`, `address:string (key)`, `coordinates:[float]`, `group_mask:uint32 = 0xFFFFFFFF`, `sequence:uint32` |
| `Entity` | `name:string (key)`, `coordinates:[float]`, `filter:Filter`, `hop_limit:uint32`, `range:float`, `expiry:int64`, `data:[uint8]` |
| `Filter` (`uint8` enum) | `ALL`, `NEAREST` |

## Requirements

- **Compiler**: C++14 compiler (`CMAKE_CXX_STANDARD 14`, built with `-Wall -Wextra -Wpedantic -Wshadow`; `-Wno-pedantic` is applied to the `quickhull` target)
- **Build system**: CMake `>= 3.0.2`
- **Git submodules** (declared in `.gitmodules`):
  - [`submodules/libzmq`](https://github.com/zeromq/libzmq.git) — built with draft API enabled (`ENABLE_DRAFTS ON`) for `radio`/`dish` UDP sockets and `zmq_timers_*`
  - [`submodules/cppzmq`](https://github.com/zeromq/cppzmq.git) — compiled with `ZMQ_BUILD_DRAFT_API=1`
  - [`submodules/flatbuffers`](https://github.com/google/flatbuffers.git) — built as a subproject (`EXCLUDE_FROM_ALL`)
  - [`submodules/quickhull`](https://github.com/tomilov/quickhull.git) — header-only dependency used by `src/quick_hull.cpp`
  - [`submodules/Catch2`](https://github.com/catchorg/Catch2.git) — used only when `VSM_BUILD_TESTS=ON`
- **Optional developer tools**:
  - `flatc` — required only to regenerate `include/vsm/msg_types_generated.h` via `./genmsgs.sh`
  - Graphviz (`neato`) — required only to render `.gv` files via `./gvconvert.sh`
  - `clang-format` — required only to run `./autoformat.sh`

## Build & Run

Clone with submodules (or initialize them in an existing checkout):

```sh
git clone --recursive https://github.com/wzli/VirtualSpaceMeshnet.git
cd VirtualSpaceMeshnet
# Or, if already cloned:
git submodule update --init --recursive
```

Configure and build the library targets (`vsm` and `quickhull`):

```sh
cmake -B build
cmake --build build
```

This repository builds as a library (plus an optional Catch2 `tests` executable) and does not define a standalone daemon binary. Downstream CMake projects can embed it with `add_subdirectory(VirtualSpaceMeshnet)` and link against `vsm` (which links `cppzmq-static`, `flatbuffers`, and `quickhull` publicly), or install the exported `vsm-targets` with `cmake --build build --target install`.

### CMake Options

| Option | Default | Effect |
| --- | --- | --- |
| `VSM_BUILD_TESTS` | `OFF` | Adds `submodules/Catch2`, builds `catch2_main`, and builds the `tests` executable. |
| `ENABLE_DRAFTS` | `ON` | Enables ZeroMQ draft APIs required by `radio`/`dish` sockets and `ZmqTimers`. |
| `ZMQ_BUILD_TESTS` | `OFF` | Disables `libzmq` unit tests. |
| `WITH_DOCS` | `OFF` | Disables `libzmq` documentation build. |
| `WITH_LIBSODIUM` | `OFF` | Disables `libsodium` in `libzmq`. |
| `ENABLE_WS` | `OFF` | Disables WebSocket transport in `libzmq`. |
| `BUILD_TESTING` | `OFF` | Disables CTest targets in `cppzmq`. |
| `CPPZMQ_BUILD_TESTS` | `OFF` | Disables `cppzmq` tests. |
| `FLATBUFFERS_BUILD_TESTS` | `OFF` | Disables FlatBuffers tests. |
| `CATCH_BUILD_TESTING` | `OFF` | Disables Catch2 self-tests when `VSM_BUILD_TESTS=ON`. |

### Regenerating FlatBuffers Messages

`include/vsm/msg_types_generated.h` is already committed. After editing `msg_types.fbs`, regenerate it with:

```sh
./genmsgs.sh
```

This runs:

```sh
flatc --cpp --gen-mutable --gen-object-api --scoped-enums --gen-name-strings -o include/vsm msg_types.fbs
```

### Utility Scripts

- `./gvconvert.sh [format]` — Converts all `*.gv` files in the tree using `neato -T<format> -O` (default format: `svg`).
- `./autoformat.sh` — Runs `clang-format -style=file -i -fallback-style=none` over repository C/C++ sources (excluding `build/`, `submodules/`, and `*_generated.h`).

## Usage

Minimal example based on the public API in `include/vsm/` and `test/`:

```cpp
#include <vsm/mesh_node.hpp>
#include <vsm/zmq_transport.hpp>

#include <cstdint>
#include <iostream>
#include <memory>
#include <vector>

int main() {
    auto logger = std::make_shared<vsm::Logger>();
    logger->addLogHandler(vsm::Logger::INFO,
            [](int64_t time, vsm::Logger::Level level, vsm::Error error, const void*, size_t) {
                std::cout << time << " lv=" << level << " type=" << error.type
                          << " code=" << error.code << " msg=" << error.msg << '\n';
            });

    vsm::MeshNode::Config config;
    config.peer_update_interval_ms = 1000;
    config.entity_expiry_interval_ms = 1000;
    config.entity_updates_size = 7000;
    config.spectator = false;
    config.peer_tracker.name = "node1";
    config.peer_tracker.address = "udp://127.0.0.1:11511";
    config.peer_tracker.coordinates = {0.0f, 0.0f};
    config.transport = std::make_shared<vsm::ZmqTransport>("udp://*:11511");
    config.logger = logger;

    vsm::MeshNode node(std::move(config));

    // Bootstrap against a known peer address.
    node.getPeerTracker().latchPeer("udp://127.0.0.1:11512");

    // Publish an entity with a 10-second relative expiry (default clock is nanoseconds).
    // Leave expiry == 0 for message-only entities that are forwarded without being stored.
    std::vector<vsm::EntityT> entities(1);
    entities[0].name = "beacon";
    entities[0].coordinates = {1.0f, 0.0f};
    entities[0].filter = vsm::Filter::ALL;
    entities[0].range = 10.0f;
    entities[0].expiry = 10LL * 1000 * 1000 * 1000;
    entities[0].data = {1, 2, 3};

    node.offsetRelativeExpiry(entities);
    node.updateEntities(entities);

    // Drive timers and incoming message handling.
    for (int i = 0; i < 10; ++i) {
        node.getTransport().poll(100);
    }

    // Thread-safe read access to stored entities.
    auto locked = node.getEntities();
    std::cout << "Stored entities: " << locked.first.size() << '\n';
    return 0;
}
```

To export a topology snapshot from a monitoring/spectator node, attach a `Logger::TRACE` handler that forwards `MeshNode::SOURCE_UPDATE_RECEIVED` payloads to `Graphviz::receivePeerUpdates(vsm::fb::GetRoot<vsm::Message>(data))` and call `graphviz.saveGraph("mesh.gv", self_address)`.

## Project Structure

| Path | Description |
| --- | --- |
| `CMakeLists.txt` | CMake build defining `quickhull`, `vsm`, optional `catch2_main`/`tests`, and `vsm-targets` install export. |
| `.gitmodules` | Submodule definitions (`libzmq`, `cppzmq`, `flatbuffers`, `Catch2`, `quickhull`). |
| `msg_types.fbs` | FlatBuffers schema for `Message`, `NodeInfo`, `Entity`, and `Filter`. |
| `genmsgs.sh` | Runs `flatc` to regenerate `include/vsm/msg_types_generated.h`. |
| `gvconvert.sh` | Renders `*.gv` files via Graphviz `neato`. |
| `autoformat.sh` | Formats C/C++ files using `.clang-format`. |
| `.clang-format` | Repository code formatting configuration. |
| `include/vsm/` | Public headers for the `vsm` library and generated FlatBuffers bindings. |
| `src/` | Implementations: `ego_sphere.cpp`, `mesh_node.cpp`, `peer_tracker.cpp`, `quick_hull.cpp`, `zmq_transport.cpp`. |
| `test/` | Catch2 test suite (`test_main.cpp`, `test_logger.cpp`, `test_mesh_node.cpp`, `test_ego_sphere.cpp`, `test_peer_tracker.cpp`, `test_quick_hull.cpp`, `test_zmq_transport.cpp`). |
| `submodules/` | Third-party dependencies managed as Git submodules. |

## Testing

`CMakeLists.txt` does not call `enable_testing()` or `add_test()`, so tests are executed directly through the built Catch2 `tests` binary rather than `ctest`:

```sh
cmake -B build -DVSM_BUILD_TESTS=ON
cmake --build build --target tests
./build/tests
```

You can filter by Catch2 tag or test case name:

```sh
./build/tests "[quick_hull]"
./build/tests "[mesh_node]"
./build/tests "Logger"
```

| Test File | Catch2 Tags / Name | Coverage |
| --- | --- | --- |
| `test/test_main.cpp` | — | Defines `CATCH_CONFIG_MAIN` in a separate `catch2_main` library. |
| `test/test_logger.cpp` | `"Logger"` | Log level filtering and payload forwarding. |
| `test/test_quick_hull.cpp` | `[quick_hull]` | Degenerate input, random 2D–5D hulls, sphere inversion, and zero-distance/infinite inputs. |
| `test/test_peer_tracker.cpp` | `[peer_tracker]`, `[flatbuffers]` | `NodeInfo` serialization/verification, peer latching and selection, and `nearestPeer()`. |
| `test/test_ego_sphere.cpp` | `[ego_sphere]` | Expiry, range, missing coordinates, timestamp deduplication/trimming, zero-expiry forwarding, `Filter::NEAREST`, delete propagation, and `hop_limit`. |
| `test/test_mesh_node.cpp` | `[mesh_node]` | Periodic update tick, 2-node UDP loopback, and 7x7 grid bootstrap (centralized and daisy-chain) with a spectator node. |
| `test/test_zmq_transport.cpp` | `[zmq]`, `[transport]` | ZeroMQ TCP `req`/`rep`, UDP `radio`/`dish`, and `ZmqTransport` group loopback. |

## Related Repositories

- [wzli/gazebo_vsm](https://github.com/wzli/gazebo_vsm) — Catkin/Gazebo integration package (`gazebo_vsm` and `gazebo_vsm_demo`).
- [wzli/PrimordialParticlesDemo](https://github.com/wzli/PrimordialParticlesDemo) — Particle simulation demo embedding `VirtualSpaceMeshnet` via `add_subdirectory` and linking against `vsm`.
