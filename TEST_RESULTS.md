# Test results

## 2026-12-14 macOS ARM64

- X-Plane: 12.4.4-r2 build 124419, Apple Silicon/Metal, XPLM 4.40 reported in existing log.
- Release configure: passed with Apple Clang 21, CMake 4.3.4, Ninja 1.13.2.
- Release compile: passed, including X-Plane SDK 4.4.0-r2, XPMP2 3.8.0, and libdatachannel 0.24.6.
- `ctest --test-dir build/release --output-on-failure`: 1 test executable passed; 12 cases passed.
- Covered: packet serialization/validation/corruption, aircraft-state validation, duplicate/out-of-order/stale packets, ownership epochs, disconnect reclaim, transition commit/timeout recovery, interpolation/wraparound, bounded extrapolation, bounded queue, baseline type matching.
- `XPlaneTogether-NetworkTester self-test`: passed. Two independent peer objects completed local ICE, DTLS fingerprint verification, SCTP data-channel setup, and binary message delivery in both directions with no TURN server configured.
- `file`: plugin and tester are Mach-O 64-bit ARM64.
- `otool -L`: only macOS system `libc++` and `libSystem` remain; OpenSSL is statically linked.
- Export inspection: `XPluginStart`, `XPluginStop`, `XPluginEnable`, `XPluginDisable`, and `XPluginReceiveMessage` present.
- Development install load test: X-Plane `Log.txt` records `XPlaneTogether: plugin start` followed by a successful `Loaded:` line and the expected signature. A Steam-mediated run remained active without a plugin loader error. Native window interaction was not verified.

Not tested yet: native window interaction, XPMP2 CSL rendering, simulator override behavior, shared-cockpit synchronization, separate internet connections, Windows compilation/runtime, reconnect after real network loss, performance/FPS, any aircraft-specific compatibility.
