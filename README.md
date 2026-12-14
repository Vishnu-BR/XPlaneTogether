# XPlaneTogether

XPlaneTogether is an in-development native X-Plane 12 multiplayer and shared-cockpit plugin for macOS ARM64 and Windows x64. It uses direct encrypted WebRTC data channels through libdatachannel, XPMP2 for remote-aircraft rendering, and native XPLM windows.

Separate Aircraft uses one encrypted WebRTC connection with manual invitation and response codes. X-Plane publishes its aircraft state at up to 30 Hz. XPMP2 draws a nearby peer using an installed CSL match or the bundled generic model.

1. Both players start a flight and open **Plugins → XPlaneTogether → Open XPlaneTogether**.
2. The host selects **Create session**, waits for **Copy invitation**, then sends the full code privately.
3. The guest copies that code, selects **Join from clipboard**, and returns the code from **Copy response**.
4. The host copies the response and selects **Apply clipboard response**. The window reports connection state and the model selected for a nearby peer.

Place optional authorized OBJ8 CSL packages under `Resources/CSL` inside the plugin folder. The session can exchange aircraft state at any distance. The peer model appears within 100 km. **Disconnect** removes the peer aircraft and closes the session.

## Shared Cockpit preview

Install the matching preview builds on both computers. Start a Separate Aircraft session with both players stopped on the ground within 1 km of each other. The local simulator smoke test uses the stock Cessna 172 SP with steam gauges.

1. The player who will run the authoritative simulation selects **Invite to my cockpit**. The other player selects **Accept cockpit invite**. With different stock variants, the matching preview offers **Load variant and join** while the guest's engines are off. This starts a fresh parked flight in the requested variant.
2. Once the panel shows who is hosting and flying, each player can use their own cockpit view. The host continues running the flight physics. The guest receives the aircraft position, attitude and baseline cockpit state.
3. The guest can select **Request controls** and the host can select **Offer controls**. The guest can then **Accept controls** or **Decline controls**. While flying, the guest can **Return controls**. The host can use **Host emergency reclaim** at any time during a shared flight. These actions can also be bound in X-Plane's keyboard settings.
4. Either player can select **Decline / Leave cockpit** to restore the guest's parked flight and return to Separate Aircraft over the existing connection. If matching loaded another variant, the plugin reloads the original variant at the saved parked location.

The expanded systems preview also mirrors standby COM/NAV frequencies, selected autopilot targets, pilot barometer, speedbrake handle, generator 1, pilot pitot heat, fuel selector, and transponder mode. In the C172, the guest can tune COM/NAV with the panel's GNS radio knobs and enter a transponder code or mode while the host flies. The GNS COM/NAV tuning selection stays local to each seat. The host applies the tuning and returns the resulting settings over the session.

The stock Laminar 737-800 development build adds its own position, taxi and landing light controls, parking brake, speedbrake step commands, selected MCP speed and vertical speed, and transponder knobs. The guest can also request changes by dragging the flap, gear, and speedbrake levers in the cockpit. The host applies those requests through the stock aircraft controls and sends the resulting positions back. This build is ready for its first simulator check.

See [TEST_RESULTS.md](TEST_RESULTS.md) for results and [KNOWN_ISSUES.md](KNOWN_ISSUES.md) for preview limits.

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
