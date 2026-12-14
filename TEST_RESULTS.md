# Test results

## 2026-12-14 Vision Jet airborne transition on one Mac

- With the packaged Mac plugin in X-Plane 12.4.4-r2, started the stock Vision SF50 above KPDX through the simulator’s local aircraft-position API. A separate localhost fixture offered an airborne shared cockpit. The simulator accepted while airborne at 4,729 ft AGL and acquired the guest position override.
- **Leave into formation** returned the simulator to normal flight physics. Observed offset was 240 m right, 161 m aft, and 25 m above the fixture. The XPMP2 aircraft reappeared on the original encrypted session. No fresh connection event was recorded during the switch.
- The first parked native-route test reached an active shared cockpit, but the `gps_nav_id` display dataref remained empty. Native SDK plan readback is needed to distinguish an unloaded route from a display that reports no active GPS waypoint.

## 2026-12-14 Stock Vision Jet single-Mac flight test

- Used the packaged Mac plugin in X-Plane 12.4.4-r2 with the stock Cirrus Vision SF50 parked at KPDX and a new Vision Jet fixture built from the checkout. The plugin binary matched the Mac ZIP.
- As host, the simulator applied battery 2 and cabin fan inputs from the monitoring guest while the joystick override stayed clear. Handing over flight controls let the guest drive pitch. Emergency reclaim and peer loss released the host’s joystick, throttle, and toe-brake overrides.
- As guest, the stock G1000 pilot PFD’s COM inner knob and the center MFD’s FPL key reached the host fixture. The guest received the returned COM1 standby frequency and mirrored the fixture’s position, battery 2 and fan settings. Leaving returned the guest’s prior settings, released the position override, and reinstated Separate Aircraft traffic on the same connection.
- The new local fixture also cross-compiled for Windows. Windows runtime, native flight-plan load and restore, airborne transitions, and the two-simulator flight remain pending.

## 2026-12-14 Stock 737-800 single-Mac flight test

- Used the Mac plugin from `dist/three-aircraft-flight-test` in X-Plane 12.4.4-r2 with the stock Laminar 737-800 parked at KPDX. The baseline ran with the packaged tester. The overhead and CDU checks ran with an extended local fixture.
- As host, the simulator applied the guest’s position lights, taxi lights, and MCP speed knob inputs. With the Bus Transfer guard open, the guest changed the bus transfer switch, left fuel pump, left electric hydraulic pump, APU bleed and first window heater. The fixture verified changed values and their restoration in the host’s returned snapshots. Both host CDU screens sent readable text to the fixture.
- As guest, the simulator sent both stock CDU INDEX keys to the host fixture, followed position and COM1, and mirrored selected lights, MCP speed, speedbrake, transponder and parking brake. Leaving restored the original settings and Separate Aircraft traffic. While hosting, reclaim and peer loss released the flight control overrides.
- This run covered parked operations with an independent local fixture. In-flight MCP and FMC procedures, mouse-operated levers, Windows execution, and the two-simulator flight still need checks.

## 2026-12-14 Single-Mac flight test of the three-aircraft package

- Installed the Mac plugin from `dist/three-aircraft-flight-test/XPlaneTogether-macOS.zip` and verified that the installed plugin and bundled OBJ8 matched the archive. X-Plane 12.4.4-r2 loaded the plugin through Steam. The fixture ran from the network tester ZIP from the same build.
- In the stock steam-gauge C172 SP at KPDX, the Mac simulator created and joined direct Separate Aircraft sessions with an independent local fixture process. Both roles created and removed an XPMP2 instance on disconnect. Runway screenshots at 16:59:41 and 16:59:43 IST show the peer mesh and label moving. PlanePals owned the simulator’s TCAS slot, so the traffic test covered 3-D rendering.
- As shared-cockpit host, the Mac applied the monitoring guest’s pitot heat, COM1 and NAV2 tuning, and transponder entry. The guest took flight controls and drove live pitch. Host emergency reclaim and peer process loss released the joystick, throttle, and toe-brake overrides.
- As guest, the Mac mirrored position, COM1, and extended cockpit values, sent GNS tuning for the selected bands, and restored the original cockpit and Separate Aircraft traffic on leave. In a separate test, entering while parked and following the fixture’s climb changed altitude, indicated airspeed, and pitch. Killing the fixture restored the parked position, previous cockpit settings, and normal flight physics.
- This C172 run used one live simulator and a localhost fixture. Native flight-plan loading, airborne entry and formation exit, and the Mac-to-Windows flight remain pending.

## 2026-12-14 Three-aircraft flight-test build

- Built the macOS ARM64 plugin and tester and cross-compiled the Windows x64 plugin and tester. The compiled tests also target both platforms. Windows binaries await execution on Windows.
- Ran `ctest --test-dir build/release --output-on-failure` and `build/release/xpt_tests` on the Mac. All 40 core cases passed, including airborne consent and formation geometry, heartbeat recovery, position delivery metrics, settings, animation messages, and validation of native flight plans.
- On the Mac, `self-test`, `session-self-test`, and `recovery-self-test` passed with a pair of local peers and an empty STUN list. The sustained self-test received 149 updates at each end. Each session worker received 119 aircraft updates. The guest received animations on all 119. Identity, environment data, and a full native flight plan crossed the encrypted connection. Invalid response codes were rejected and both peers detected disconnect. The recovery case ignored an expired heartbeat reply, checked recovery notification in both directions, and resumed position delivery over the same encrypted connection.
- Ran `host --lan` and `join --lan` as two separate processes on the Mac. The direct IPv6 path delivered 599 and 600 updates in 10 seconds, about 60 Hz per role. Each accepted sequence stream reported zero internal gaps. The tester reported 7 ms and 13 ms RTT and 0.12 ms and 0.16 ms jitter. These measurements cover one machine's local path.
- Verified the bundled OBJ8 vertex count, index ranges, and animation group balance. Simulator rendering, native flight-plan load and restore, environment changes, airborne switching, and the two-computer connection remain pending.

## 2026-12-14 Expanded controls for the stock C172 SP, 737-800 and Vision SF50

- The macOS ARM64 and Windows x64 plugin, network tester, and protocol test executable compiled. Static checks compared the new mappings with the installed cockpit objects, aircraft scripts, and simulator catalogs. Automated test execution and live simulator checks were deferred.
- In the stock C172 SP, test the guest's GNS navigation keys and both flight-plan views against the host, with the host operating its native menus as needed. Verify mouse flaps, fuel selector, boost pump, autopilot, and a magneto start and release. Disconnect during a held starter command and check that the simulator releases it.
- In the stock 737-800, compare both EFIS panels, the pressurization selectors, radio tuning, autopilot readback, and autobrake after inputs from both seats. In a test flight, verify starter and fuel condition controls, guarded oxygen and exit lights, and the engine/APU fire arm and discharge controls using the stock interlocks.
- In the stock Vision Jet, check G1000 softkeys, pan, range, display reversion, and illumination. In a separate test flight, exercise guest engine ignition/start, the fire-suppression guard and switch, and CAPS. Compare the native change on the host with **Shared route and systems** on the guest.
- Repeat the control checks with each platform hosting and with the other seat flying. On leave and peer loss, check restoration of mapped guest settings and release of held commands and simulator overrides.

## 2026-12-14 Stock Cirrus Vision SF50 shared cockpit preview

- The macOS ARM64 and Windows x64 plugin, network tester, and protocol test executable compiled. The command and dataref mappings were checked against the installed stock aircraft object, aircraft scripts, and SDK catalogs. Test execution and simulator loading were deferred.
- Join a parked shared cockpit in the stock Vision SF50. With the host still flying, exercise the guest's batteries, generators, fuel selector, lights, parking brake, flaps, cabin fan, bleed/fresh air, cabin dump, oxygen, and ice protection. Compare the cockpit positions on both computers. Check the mouse-operated gear lever in flight and confirm a guest UP request leaves the gear down on the ground.
- Use the guest's G1000 PFD and MFD to tune COM/NAV, and use FPL, Direct-To and PROC with the host's menus visible. Verify the host's route and compare the active leg and mode indications in **Vision Jet Route**, including an empty route and a longer route that spans pages. Exercise AP, FD, HDG, NAV, APR, ALT, VNV, VS, FLC, level and yaw damper under the appropriate conditions.
- Swap the flight-control owner, leave and rejoin, then drop the connection during flight. Check that the guest's original cockpit settings and simulator overrides are restored, and repeat with the other platform hosting.

## 2026-12-14 Stock 737-800 overhead, MCP and FMC preview

- The macOS ARM64 and Windows x64 plugin, tester, and protocol test executable compiled. The fixed bindings were checked against the installed stock 737 cockpit object, aircraft scripts, and X-Plane SDK catalogs. Simulator runs and test execution were deferred.
- In two stock Laminar 737-800s, start shared cockpit parked. With the host flying, use the guest's standby battery, generators, ground power, APU selector, fuel pumps and crossfeed. Verify the host's stock interlocks and the returned switch state. Release the APU start selector, then repeat while disconnecting during a hold to check spring return and cleanup.
- Repeat for the four hydraulic pumps, engine and APU bleed, left and right pack detents, isolation, recirculation, and wing, engine, window and probe heat. Check actions from both roles and under both flight-control owners. Toggle a guest fuel pump twice before the next host update to check that the final selection wins.
- Verify guest MCP mode presses against the host's MCP with the relevant flight prerequisites in place. Open **Shared 737 FMC / MCP** on the guest and compare both CDU views and EXEC with the host. Enter a route modification using the guest window and the stock 3-D keypad, then execute it and verify the host's route. On leave, confirm original supported overhead settings and separate traffic return.

## 2026-12-14 Stock 737-800 mouse lever development build

- Built the macOS ARM64 and Windows x64 plugin and network tester. Compiled the new protocol and lever synchronization cases. Simulator and test execution were deferred.
- For the live check, use two stock Laminar 737-800s and start shared cockpit on the ground. With the host still flying, use the guest's mouse to select flap detents and move the speedbrake. Verify the host applies each change and the guest sees the returned position.
- Check the gear's DOWN, OFF, and UP positions where the simulator's interlocks permit them. Confirm an UP request from the guest leaves the gear down while the host is on the ground. Repeat the lever checks after handing flight controls to the guest. On leave, verify the original guest aircraft and lever positions are restored.

## 2026-12-14 Stock Laminar 737-800 development build

- macOS ARM64 and Windows x64 plugin and network tester builds completed. Test execution and simulator installation were deferred for this build.
- The first later simulator check uses a parked stock Laminar 737-800 with a local fixture. Run `scripts/smoke_shared_cockpit_macos.py <Log.txt> <tester> --b738` to exercise both roles. Check position and taxi lights and the MCP speed knob from the monitoring seat. Check the guest's landing lights, parking-brake valve, speedbrake position, transponder selector, and original cockpit restoration.
- For the two-computer check, confirm parked joining and flight-control handoff in the 737. This earlier build uses the Flaps Up/Down and landing gear commands. The full overhead and FMC are follow-up work.

## 2026-12-14 C172 copilot radio and transponder controls

- The macOS ARM64 and Windows x64 builds completed and the macOS core suite passed 24/24 cases.
- In the live stock steam-gauge C172 on macOS with a local fixture peer, the monitoring guest tuned COM1 and NAV2, entered transponder code 4625 in one burst, and selected standby. The host aircraft applied the commands with its joystick override still clear.
- In the other simulator role, the guest's stock GNS knob commands selected COM1 and NAV2 based on the guest's local tuning focus. The host fixture received the commands in order, and corrected radio and transponder values appeared in the guest's simulator. Leaving restored the guest's previous settings and Separate Aircraft traffic.
- With the matching plugin and tester from the new Mac release, guest recovery passed again during a fixture climb. A fresh Separate Aircraft host session then passed immediately after reloading the flight, and the simulator join role also passed. Both roles rendered and removed XPMP2 traffic.
- Windows execution, two-simulator cockpit operation, the GPS navigation pages, and aircraft-specific avionics remain pending.

## 2026-12-14 Stock aircraft matching preview

- Built for macOS ARM64 and Windows x64. The macOS core suite passed 23/23 cases. Matching tests cover stock path resolution, missing files, unsafe paths, the cold and parked requirement, and the bounded load deadline.
- The installed macOS plugin matched the plugin in the ZIP by SHA-256. It passed live X-Plane 12.4.4-r2 tests at KPDX using the tester extracted from the matching preview ZIP. The host published systems with the stock radio state, accepted a fixture guest's pitot command and pitch input, and released the input overrides on reclaim and peer loss.
- Starting in the parked C172 G1000, the guest loaded the fixture host's steam-gauge C172 on acceptance. Both a normal leave and abruptly closing the host fixture during a simulated climb reloaded the G1000, restored the parked position and cockpit settings, and cleared the physics override. XPMP2 separate traffic returned on the same connection after normal leave.
- Both Separate Aircraft roles passed with the same package after the matching tests. XPMP2 instantiated and removed the moving fixture C172 in both roles.
- A rapid reconnect immediately after a simulator flight reload initially connected without aircraft updates. Repeating the test from an idle session worked. The subsequent source fix binds the temporary disconnect guard to the generation being closed. That fix builds on both platforms and is outside the tested matching ZIP.

## 2026-12-14 Expanded cockpit systems preview

- macOS ARM64 and Windows x64 release builds completed. The core suite passed 21/21 cases on macOS, including extended system snapshot validation.
- The macOS network tester extracted from this ZIP passed both local test modes. The separate session test exchanged 119 aircraft updates in each direction and detected disconnect at both ends.
- On X-Plane 12.4.4-r2 on macOS, the exact expanded plugin ZIP mirrored and restored COM1 standby, heading bug, altitude target, pilot barometer, pilot pitot heat, and transponder mode with the local fixture. After ground entry, the guest followed the fixture's climb in altitude, pitch, and indicated airspeed. Killing the fixture restored the parked position, cockpit settings, and player physics.
- The fixture rejected extended state from the packaged simulator host when the C172 reported an unset NAV1 standby value of `1`. With NAV1 temporarily tuned to a valid frequency and the fixture reporting events in order, the host sent extended settings, executed the guest's pitot switch command, and restored pilot input on reclaim and peer loss. The temporary NAV1 setting was restored. The matching preview now omits unset radio values when encoding snapshots.

## 2026-12-14 Shared Cockpit preview

- Reopened X-Plane with the exact plugin binary from the macOS ZIP, verified by SHA-256, and ran the tester extracted from the companion ZIP. Both packaged shared-cockpit and Separate Aircraft roles passed. The tests verified guest pitch, all three host input overrides on reclaim and disconnect, guest position and COM1 restoration, XPMP2 removal, and the return of Separate Aircraft traffic over the same connection.
- macOS ARM64 and Windows x64 release builds completed. The macOS core suite passed 20/20 cases, including cockpit consent, handoff, decline, stale ownership, timeout and wire validation.
- On X-Plane 12.4.4-r2 on macOS, `scripts/smoke_shared_cockpit_macos.py` exercised both roles with a local independent WebRTC fixture and a parked stock C172 SP at KPDX. With X-Plane as host, the guest acquired authority and drove the live pitch dataref. Emergency reclaim and peer process termination both cleared the host's joystick override. With X-Plane as guest, the aircraft moved to the host's position and COM1 matched the host's snapshot. Leaving cleared the player-plane position override and restored the original parked latitude.
- Shared cockpit in Windows, two running simulators, flight over separate internet connections, airborne transitions, and the full stock fleet remain pending.

## 2026-12-14 Windows x64 Separate Aircraft build

- Cross-compiled the plugin and standalone tester on macOS with MinGW-w64 14.0.0 and GCC 16.2.0. Both are Windows PE32+ x86-64 binaries.
- The plugin exports all five XPLM entry points and imports the simulator's `XPLM_64.dll`. Both binaries use Windows system libraries and statically link OpenSSL 3.6.3 and the MinGW C++ runtime.
- Both ZIPs passed archive integrity checks. The plugin ZIP contains the `XPlaneTogether/win_x64/XPlaneTogether.xpl` layout, the CSL fallback, and installation and license files.
- Windows runtime, X-Plane loading on Windows and flight between the two computers are pending.

## 2026-12-14 Separate Aircraft on macOS ARM64

- Release build passed and `xpt_tests` passed 15/15 cases. The plugin and tester are both ARM64. The plugin links macOS system libraries and frameworks, with OpenSSL statically linked.
- `XPlaneTogether-NetworkTester session-self-test` rejected a bad clipboard response, then exchanged 119 aircraft updates in each direction and detected disconnect on both peers.
- `python3 scripts/smoke_xplane_macos.py <X-Plane Log.txt> build/release/XPlaneTogether-NetworkTester` passed for both X-Plane roles on X-Plane 12.4.4-r2. The smoke test activates the same handlers as the session window through X-Plane's local command API and uses the macOS clipboard for the complete codes. A separate process received the sim's C172 state and returned a moving C172 stream. XPMP2 selected the bundled generic fallback, created its OBJ instance and removed it on local disconnect and after remote traffic stopped.
- The in-simulator log reported `CSL model: XPT_Generic Generic (fallback)`, `Remote XPMP2 aircraft instanced for C172` and `Remote XPMP2 aircraft removed` for both runs.
- On KPDX runway 28R, captures at 10:41:19 and 10:41:20 IST show the peer's rendered mesh and label moving against the fixed runway view. The native session panel was also visually confirmed. The final smoke test checked that the aircraft did not reappear after disconnect.
- PlanePals owned the simulator's single TCAS slot, so the smoke test verified 3-D rendering independently of TCAS. TCAS display, mouse interaction with the panel, full aircraft compatibility, Windows, two live simulators and separate internet connections remain unverified.

## 2026-12-14 Foundation checkpoint on macOS ARM64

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

At this checkpoint, testing covered plugin load, simulator-independent code and local WebRTC transport.

## Two-computer acceptance checks

1. On Windows run the extracted tester's `self-test`, `session-self-test`, and `recovery-self-test`. Run `host` on one computer and `join` on the other. Exchange both codes privately and record direct path family and RTT. Run the direct test on the actual network the players will use.
2. Install the matching Mac and Windows plugin ZIPs. Start in Separate Aircraft near the same airport with different stock types. Confirm traffic appears and is removed on disconnect in both roles. Observe gear and flaps, labels, map and TCAS if available, and the displayed distance and relative altitude.
3. For each of the three stock aircraft, join a parked shared cockpit with both computers running the same variant. Check invitation, refusal, handoff and decline, return, emergency reclaim, and disconnect during guest flight control. Repeat with the Windows computer hosting. While either player is flying, have the monitoring pilot operate the supported switches and radios. Use the aircraft-specific checks in the earlier sections for additional controls.
4. Test a short route and active-leg change in each aircraft. Check **Shared route and systems**, the 737's **Shared 737 FMC / MCP** window, and the guest's native navigation display. For same-aircraft entry, leave and verify the guest's original route and settings return. Test a parked variant match and the reload of the guest's original aircraft separately.
5. Fly the same aircraft type nearby at similar speed and heading above 1,000 feet AGL. Check **Spawn near peer**, ask to join the peer's cockpit, accept, and **Leave into formation**. Repeat with **Leave at airport**. Confirm traffic returns and the original connection continues. Try one airborne entry below the terrain clearance threshold and confirm the plugin refuses it.
6. Briefly interrupt the direct path while the guest has flight control. Verify the host can fly and the guest exits shared cockpit. If the direct path recovers, confirm position updates resume in Separate Aircraft. After a sustained outage, check the fresh-code flow. Separately opt in to time and weather, verify changes on the guest, and verify restoration after disconnect.
7. Record aircraft, simulator build, host platform, network path, and observations in this file. Compare simulator FPS and **Network details** on the same scene before and during a session. Repeat at sustained latency or loss if available.
