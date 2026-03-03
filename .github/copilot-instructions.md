# LSEB Codebase AI Assistant Guide

## Project Overview
**LSEB** (Large Scale Event Building) is a high-performance DAQ system for LHCb physics experiment event building, designed to scale to hundreds of distributed nodes using pluggable transport layers (TCP via libfabric or InfiniBand verbs).

## Architecture Overview

### Three-Tier Component Model
LSEB runs as **one process per node** with two worker threads (C++11):

1. **Controller** (`ru/controller.h`) - Simulates detector data acquisition, generates events via `Generator`
2. **ReadoutUnit** (RU, `ru/readout_unit.h`) - Buffers local event fragments via `Accumulator`, sends to other nodes
3. **BuilderUnit** (BU, `bu/builder_unit.h`) - Receives fragments from all nodes, assembles complete events

### Data Flow
```
Generator → Controller → Accumulator (metadata + data buffers)
                              ↓
                         ReadoutUnit sends fragments (multicast to all nodes)
                              ↓
                         BuilderUnit receives + verifies + releases
```

### Key Data Structures
- **EventMetaData** (`common/dataformat.h`): `{id, length, offset}` - describes event in buffer
- **EventHeader**: `{id, length, flags}` - prepended to payload in network transmission
- **Range<T>** (`common/utility.h`): Circular buffer abstraction managing `{begin, end, next_read, next_write}`
  - Memory allocation: `metadata = EventMetaData[bulk_size × (credits×2 + 1)]`
  - Two buffer rings: metadata and raw data (8KB-9KB typical fragments)

## Critical Developer Workflows

### Build & Configuration
```bash
cd build
cmake -DTRANSPORT=<FI_TCP|FI_VERBS|VERBS> ..
cmake -DTRANSPORT=<FI_TCP|FI_VERBS|VERBS> -DENABLE_HYDRA=ON -DWITH_HYDRA=<PATH> ..
make
```

### Local Testing
1. **Single-node test** (TCP, 8 nodes on localhost):
   - `./lseb -c configureation.json` 
   - Configuration defines ENDPOINTS as `{"n0": {HOST, PORT}, ...}` and Generator parameters

2. **Multi-node deployment**: Edit `configureation.json`:
   ```json
   "ENDPOINTS": {"n0": {"HOST": "host1", "PORT": 5000}, ...},
   "GENERAL": {"MAX_FRAGMENT_SIZE": 9000, "BULKED_EVENTS": 1, "CREDITS": 64},
   "GENERATOR": {"MEAN": 8000, "STD_DEV": 0, "FREQUENCY": 50000}
   ```

3. **MPI/Hydra launcher** (with `-DENABLE_HYDRA=ON`):
   ```bash
   mpiexec --hostfile ./hosts -np 16 -ppn 1 ./lseb -c configuration.json
   ```
   Hydra provides IP exchange (`launcher.set("ip",ip)`) and rank-based node ID assignment

### Memory Model & Allocation
- Fixed pre-allocation on startup: metadata + data rings for max events (`credits*2+1` depth)
- **No per-event allocation**: circular buffer reuse with wrap-around logic
- `Accumulator::checkDataWrap()` handles ring discontinuities when payload spans boundary

## Project-Specific Conventions

### Transport Abstraction Layer
- **Single unified interface**: `Socket`, `Connector`, `Acceptor` classes identical across implementations
- **Pluggable at compile-time** via `-DTRANSPORT` flag (see [transport/transport.h](transport/transport.h#L1))
  - `VERBS`: InfiniBand verbs (proprietary memory regions)
  - `FI_VERBS|FI_TCP`: libfabric fabric interfaces
- **Vector I/O pattern**: Uses `iovec` arrays for zero-copy fragment transmission

### Configuration System
- **Boost.PropertyTree JSON** wrapper (typedef in [common/configuration.h](common/configuration.h#L14))
- Required JSON sections: `ENDPOINTS` (node addresses), `GENERAL` (buffer tuning), `GENERATOR` (workload)
- **Node identification**: Either CLI `--nodename` or Hydra MPI rank lookup

### Logging Architecture
- **Boost.Log async logger** ([log/log.hpp](log/log.hpp)) with dynamic enable (`-DBOOST_LOG_DYN_LINK`)
- Rotates at 1GB per file; auto-selects console vs. file based on `--logdir` parameter
- Severity: debug/info/warning/error via config `LOG_LEVEL`

### Multithreading Model
- **Main thread**: Initialization, MPI barrier waits (if Hydra)
- **RU thread**: `ReadoutUnit::run()` - pulls from Accumulator, sends fragments
- **BU thread**: `BuilderUnit::run()` - accepts network connections, validates payloads
- **No condition variables between threads** - polling-based async I/O via transport socket APIs

## Integration Points & Dependencies

### External Libraries
- **Boost** (≥1.53): system, program_options, thread, log
- **libfabric** or **InfiniBand OFED** (one at build-time)
- **MPICH hydra_launcher** (optional, for distributed runs)

### Critical Files for Extension
- [transport/transport.h](transport/transport.h) - Swap implementation here
- [ru/accumulator.h](ru/accumulator.h) - Buffer ring logic; modify for different memory strategies
- [bu/builder_unit.h](bu/builder_unit.h) - Fragment validation; extend for checksum/error handling
- [main.cpp](main.cpp#L100-L200) - Orchestration and thread spawning

### Testing
- Unit tests in [test/](test/) (t_client/server for transport, t_configuration for parsing)
- Integration test: Run single `./lseb -c test.json` with localhost endpoints

## Known Constraints & Gotchas

1. **Fragment size alignment**: `MAX_FRAGMENT_SIZE` must be multiple of `sizeof(EventHeader)` (validation in main)
2. **Circular buffer wrap-around**: Non-contiguous data spans require special handling in Accumulator
3. **Credits-based flow control**: RU blocks if BU queue depth exceeds configured credits
4. **Timestamp tracking**: Generator clock tied to config FREQUENCY; no wall-clock sync across nodes
