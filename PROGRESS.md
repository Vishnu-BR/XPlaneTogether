# Progress

Updated: 2026-12-14 IST

| Milestone | Status | Evidence / remaining work |
|---|---|---|
| M0 environment and project | BUILD VERIFIED | X-Plane 12.4.4-r2 located; 24 installed `.acf` files enumerated; CMake 4.3.4, Ninja 1.13.2, Apple Clang 21 |
| M1 plugin foundation and menu | BUILD VERIFIED | ARM64 `.xpl` exports all entry points and loaded in X-Plane; enable/window interaction still pending |
| M2 encrypted P2P tester | TESTED | Two local libdatachannel peers completed ICE/DTLS/SCTP and delivered a binary message |
| M3 P2P plugin integration | TESTED | X-Plane on macOS completed the clipboard handshake with an independent local process in both session roles |
| M4 separate-aircraft rendering | TESTED | XPMP2 instantiated and removed the bundled CSL model in X-Plane in both session roles. Two-simulator and detailed CSL tests remain |
| M5 smooth formation/animations | IN PROGRESS | Interpolation and bounded extrapolation tested. Runway screenshots show the moving peer aircraft. Full formation flight and detailed animations remain |
| M6 shared-cockpit engine | IN PROGRESS | Protocol, host model, command allow-list foundation, and override guard exist; mappings/snapshots incomplete |
| M7 control transfer/recovery | IMPLEMENTED | Acknowledged ownership epochs and host reclaim tested; simulator input handoff pending |
| M8 default-aircraft profiles | IN PROGRESS | Runtime discovery and baseline mappings exist for installed defaults; aircraft-specific validation pending |
| M9 ground mode switching | IMPLEMENTED | Recoverable transition state machine tested; X-Plane loading/application integration pending |
| M10 airborne switching | NOT STARTED | Requires proven ground transitions and two-computer simulator tests |
| M11 complete UI/diagnostics | IN PROGRESS | Native Separate Aircraft window provides create, copy, join, apply, disconnect and status. Full metrics remain |
| M12 reliability/tests | IN PROGRESS | 15 core tests pass. Live local host and join tests pass. Reconnect and network loss stress testing remain |
| M13 Mac/Windows builds | BUILD VERIFIED | ARM64 Mac build tested in X-Plane. Windows plugin and tester cross-compiled and passed x64 architecture, import and export inspection |
| M14 packaging | BUILD VERIFIED | macOS and Windows x64 plugin and network tester ZIPs passed archive integrity checks |
| M15 two-computer flight | NOT STARTED | Mac-to-Windows internet and simulator tests are pending |

Pinned sources:

- X-Plane SDK `xpsdk_4.4.0-r2` / `ed88aed734106466436ba9efd9a87332fbd9808e`
- XPMP2 `v3.8.0` / `bdad266b0c0a77733378f6ad783a013c7247a87c`
- libdatachannel `v0.24.6` / `6b1e2e620f1e37f0eafeee702eaea0043cb305fd`
- Windows OpenSSL `openssl-3.6.3` / `aae016bfd52fcad2bc9657c2c782cfdf73b1ed5f`
