# XPlaneTogether

XPlaneTogether is an in-development native X-Plane 12 multiplayer and shared-cockpit plugin for macOS ARM64 and Windows x64. It uses direct encrypted WebRTC data channels through libdatachannel, XPMP2 for remote-aircraft rendering, and native XPLM windows.

Separate Aircraft uses one encrypted WebRTC connection with manual invitation and response codes. X-Plane publishes its aircraft state at up to 30 Hz. XPMP2 draws a nearby peer using an installed CSL match or the bundled generic model.

1. Both players start a flight and open **Plugins → XPlaneTogether → Open XPlaneTogether**.
2. The host selects **Create session**, waits for **Copy invitation**, then sends the full code privately.
3. The guest copies that code, selects **Join from clipboard**, and returns the code from **Copy response**.
4. The host copies the response and selects **Apply clipboard response**. The window reports connection state and the model selected for a nearby peer.

Place optional authorized OBJ8 CSL packages under `Resources/CSL` inside the plugin folder. The session can exchange aircraft state at any distance. The peer model appears within 100 km. **Disconnect** removes the peer aircraft and closes the session.

Build on macOS:

```sh
cmake -S . -B build/release -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES=arm64
cmake --build build/release --parallel
ctest --test-dir build/release --output-on-failure
./build/release/XPlaneTogether-NetworkTester self-test
./build/release/XPlaneTogether-NetworkTester session-self-test
```

See [PROGRESS.md](PROGRESS.md), [TEST_RESULTS.md](TEST_RESULTS.md), and [KNOWN_ISSUES.md](KNOWN_ISSUES.md) before attempting a flight test.
