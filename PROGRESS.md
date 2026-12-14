# Progress

Updated: 2026-12-14 IST

| Milestone | Status | Evidence / remaining work |
|---|---|---|
| M0 environment and project | BUILD VERIFIED | X-Plane 12.4.4-r2 located; 24 installed `.acf` files enumerated; CMake 4.3.4, Ninja 1.13.2, Apple Clang 21 |
| M1 plugin foundation and menu | BUILD VERIFIED | ARM64 `.xpl` exports all entry points and loaded in X-Plane; enable/window interaction still pending |
| M2 encrypted P2P tester | TESTED | Two local libdatachannel peers completed ICE/DTLS/SCTP and delivered a binary message |
| M3 P2P plugin integration | TESTED | X-Plane on macOS completed the clipboard handshake with an independent local process in both session roles |
| M4 separate-aircraft rendering | TESTED | XPMP2 instantiated and removed the bundled CSL model in X-Plane in both session roles. Two-simulator and detailed CSL tests remain |
| M5 smooth formation/animations | BUILD VERIFIED | Adaptive interpolation, bounded extrapolation, XPMP2 animation data and generic gear/flaps, and formation spawn are in both builds. Previous runway render was checked in the Mac simulator. New visual and flight checks remain. |
| M6 shared-cockpit engine | LOCAL TESTED | The packaged Mac build passed C172 GNS, radio, transponder, and selected systems checks with a local fixture. Native plans and the other expanded profiles still need live checks. |
| M7 control transfer/recovery | LOCAL TESTED | In the live sim, a fixture guest applied pitch and host reclaim or peer loss restored pilot overrides |
| M8 default-aircraft profiles | IN PROGRESS | All three expanded stock profiles passed selected single-Mac cockpit tests. Windows, two-simulator, and full per-aircraft acceptance checks remain. The rest of the fleet has baseline identification/profiles. |
| M9 ground mode switching | LOCAL TESTED | The packaged Mac build matched parked C172 variants and restored the original on leave or host loss |
| M10 airborne switching | BUILD VERIFIED | Airborne invite/request, terrain and approach guards, pose verification, and formation/airport exit compile. Core transition geometry and consent tests pass. Live transitions remain. |
| M11 complete UI/diagnostics | BUILD VERIFIED | Native diagnostics, recovery controls, persistent settings, and optional time/weather are in both builds. Live UI and environment checks remain. |
| M12 reliability/tests | LOCAL TESTED | 40 Mac core tests pass. Encrypted loopback covered recovery, animated aircraft packets and native flight plan delivery. Physical network interruption and FPS/stress measurements remain. |
| M13 Mac/Windows builds | BUILD VERIFIED | ARM64 Mac build tested in X-Plane. Windows plugin and tester cross-compiled and passed x64 architecture, import and export inspection |
| M14 packaging | BUILD VERIFIED | macOS and Windows x64 plugin and network tester ZIPs passed archive integrity checks |
| M15 two-computer flight | NOT STARTED | After 6 p.m. IST, test the C172 SP, 737-800 and Vision SF50 in two real simulators. Windows execution and direct Internet validation are pending. |

Pinned sources:

- X-Plane SDK `xpsdk_4.4.0-r2` / `ed88aed734106466436ba9efd9a87332fbd9808e`
- XPMP2 `v3.8.0` / `bdad266b0c0a77733378f6ad783a013c7247a87c`
- libdatachannel `v0.24.6` / `6b1e2e620f1e37f0eafeee702eaea0043cb305fd`
- Windows OpenSSL `openssl-3.6.3` / `aae016bfd52fcad2bc9657c2c782cfdf73b1ed5f`
