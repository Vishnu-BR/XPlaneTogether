# XPlaneTogether

XPlaneTogether is an in-development native X-Plane 12 multiplayer and shared-cockpit plugin for macOS ARM64 and Windows x64. It uses direct encrypted WebRTC data channels through libdatachannel, XPMP2 for remote-aircraft rendering, and native XPLM windows.

Current status: the ARM64 plugin foundation, portable encrypted P2P transport, manual offer/answer codes, packet validation, interpolation, control-ownership logic, transition state machine, baseline aircraft discovery/profile logic, and standalone network tester compile. The ARM64 plugin has not yet been loaded inside X-Plane in this repository run. Shared-cockpit aircraft mappings, interactive invitation entry, reconnect orchestration, complete XPMP2 lifecycle integration, CSL installation, and actual two-computer testing remain.

Build on macOS:

```sh
cmake -S . -B build/release -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES=arm64
cmake --build build/release --parallel
ctest --test-dir build/release --output-on-failure
./build/release/XPlaneTogether-NetworkTester self-test
```

See [PROGRESS.md](PROGRESS.md), [TEST_RESULTS.md](TEST_RESULTS.md), and [KNOWN_ISSUES.md](KNOWN_ISSUES.md) before attempting a flight test.
