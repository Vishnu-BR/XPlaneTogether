# XPlaneTogether

XPlaneTogether is an in-development native X-Plane 12 multiplayer and shared-cockpit plugin for macOS ARM64 and Windows x64. It uses direct encrypted WebRTC data channels through libdatachannel, XPMP2 for remote-aircraft rendering, and native XPLM windows.

Separate Aircraft uses one encrypted WebRTC connection with manual invitation and response codes. X-Plane publishes its aircraft state at up to 30 Hz. XPMP2 draws a nearby peer using an installed CSL match or the bundled generic model.

1. Both players start a flight and open **Plugins → XPlaneTogether → Open XPlaneTogether**.
2. The host selects **Create session**, waits for **Copy invitation**, then sends the full code privately.
3. The guest copies that code, selects **Join from clipboard**, and returns the code from **Copy response**.
4. The host copies the response and selects **Apply clipboard response**. The window reports connection state and the model selected for a nearby peer.

Place optional authorized OBJ8 CSL packages under `Resources/CSL` inside the plugin folder. The session can exchange aircraft state at any distance. The peer model appears within 100 km. The bundled fallback animates gear and flaps. Detailed surfaces, lights, engines, and sound depend on the selected CSL. The session window shows range, relative altitude, heading, and ground speed. **Disconnect** removes the peer aircraft and closes the session.

## Shared Cockpit preview

Install the matching builds on both computers. Start a Separate Aircraft session with both players stopped on the ground within 1 km of each other. The stock Cessna 172 SP with steam gauges, stock Laminar 737-800, and stock Cirrus Vision SF50 have expanded shared-cockpit controls.

1. The player who will run the authoritative simulation selects **Invite to my cockpit**. The other player selects **Accept cockpit invite**. With different stock variants, the matching preview offers **Load variant and join** while the guest's engines are off. This starts a fresh parked flight in the requested variant.
2. Once the panel shows who is hosting and flying, each player can use their own cockpit view. The host continues running the flight physics. The guest receives the aircraft position, attitude and baseline cockpit state.
3. The guest can select **Request controls** and the host can select **Offer controls**. The guest can then **Accept controls** or **Decline controls**. While flying, the guest can **Return controls**. The host can use **Host emergency reclaim** at any time during a shared flight. These actions can also be bound in X-Plane's keyboard settings.
4. Either player can select **Decline / Leave cockpit** to restore the guest's prior flight where supported and return to Separate Aircraft over the existing connection. If matching loaded another variant, the plugin reloads the original variant at the saved parked location.

Select **Ask to join peer** to request the other player's cockpit. They select **Invite requester**, then you accept the invitation. For airborne entry, both pilots must use the exact same supported stock aircraft and fly nearby at similar heading and speed, in steady flight above 1,000 feet AGL. The guest can **Leave into formation** with engines running or **Leave at airport** to let X-Plane start a separate flight at the nearest airport. In Separate Aircraft, **Spawn near peer** uses the same formation offset when both aircraft are already nearby and flying steadily.

The expanded systems preview also mirrors standby COM/NAV frequencies, selected autopilot targets, pilot barometer, speedbrake handle, generator 1, pilot pitot heat, fuel selector, and transponder mode. In the C172, the guest can tune COM/NAV with the panel's GNS radio knobs and enter a transponder code or mode while the host flies. The GNS COM/NAV tuning selection stays local to each seat. The host applies the tuning and returns the resulting settings over the session.

The stock Laminar 737-800 preview shares lights, parking brake, MCP targets, transponder knobs, and mouse-operated flap, gear, and speedbrake levers. The guest can also use the standby battery, bus transfer, generator and ground-power controls, APU start selector, cabin and passenger power, the three fuel-pump groups, crossfeed, four hydraulic pumps, engine and APU bleed valves, packs, isolation valve, recirculation fans, and wing, engine, probe, and window heat. The host applies cockpit inputs and sends back the supported switch positions. These inputs are independent of which player has manual flight control.

The 737 supports guest MCP mode commands, including LNAV, VNAV, VOR/LOC, APP, CMD A/B, CWS A/B, and TO/GA. In the guest's session window or **Plugins → XPlaneTogether**, open **Shared 737 FMC / MCP**. The window shows the host's MCP lights and both CDU pages with clickable keys and the EXEC indication. The guest can also press the stock CDU keypad in the 3‑D cockpit. The host FMC computes and executes the route. The guest's native CDU pages run locally.

The stock Laminar Cirrus Vision SF50 preview shares batteries and generators, the fuel selector, exterior lights, parking brake, gear and flaps, bleed and fresh air, cabin fan and dump, oxygen, and probe, inlet, wing, and windshield heat. Either player can operate the mapped buttons while the other flies. The host applies the AP, FD, HDG, NAV, APR, ALT, VNV, VS, FLC, level, yaw damper, and pitch-step commands.

The guest can tune radios and use mapped G1000 pilot PFD and center MFD controls, including FPL, Direct-To, PROC, ENT, CLR, cursor, FMS knobs, softkeys, map pan and range, and display reversion. Engine ignition and start/stop, the guarded fire system, CAPS, and brightness controls also feed the host.

The stock C172 SP preview adds the GNS 430 navigation buttons and knobs, mouse flaps, magnetos and starter, fuel selector and boost pump, autopilot buttons, and selected radio and lighting controls. The stock 737-800 preview adds both EFIS control panels, autobrake, passenger oxygen and exit lights, landing and flight altitude, cabin temperature, power selectors, radio tuning panels, wipers, starters, fuel condition levers, and the engine and APU fire panels.

Open **Shared route and systems** for host waypoints, the active leg, and selected system indications on all three aircraft. For exact aircraft matches loaded before joining, the plugin can also copy the active route and leg into the guest's native GPS or FMS using X-Plane's flight-plan API. The C172 and 737 can share a second flight plan when available. Native menus, cursors, and display pages run independently. Navigation inputs use the host's current menu. The expanded profiles and native plan mirroring await live validation on both computers.

**Network details** shows the direct address family, RTT, jitter, position-stream gaps, bandwidth, cadence, and recovery status. If the existing connection recovers, both pilots resume Separate Aircraft. Use **Reconnect** to exchange new private codes when the direct path cannot resume. In **Settings**, set the callsign and name, remember a peer label, toggle name tags and debug logging, or adjust the update rate and interpolation. Matching settings on both sides enable optional time and regional weather sharing.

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
./build/release/XPlaneTogether-NetworkTester recovery-self-test
```

See [PROGRESS.md](PROGRESS.md), [TEST_RESULTS.md](TEST_RESULTS.md), and [KNOWN_ISSUES.md](KNOWN_ISSUES.md) before attempting a flight test.
