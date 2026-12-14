# Known issues

- Separate Aircraft sessions use manual clipboard codes. A new exchange is needed after a lost connection.
- Only one plugin can own TCAS targets. If another plugin has control, XPlaneTogether can still render its 3D aircraft.
- The bundled generic model has static geometry. Detailed liveries and control-surface animations depend on the chosen CSL model and available state.
- Shared cockpit preview requires both aircraft to start parked nearby. The matching preview can load installed stock variants when the guest's engines are off. Aircraft matching starts fresh parked flights and preserves the guest's original model, parked location, and mapped settings on a normal return. Full simulator flight setup and aircraft-specific state remain outside the saved state.
- Shared snapshots cover position, attitude, basic flight indications, parking brake, flaps, gear handle, selected switches and exterior lights, radios, and transponder. The expanded profiles send selected navigation and engine controls to the host. Native navigation menus, fuel quantities, complete engine indications, and airborne mode switching remain incomplete.
- The shared-cockpit smoke check uses a stock C172 SP and a local fixture peer. Other aircraft, extended flight and two real simulators remain unverified.
- The stock 737-800 adapter awaits a live check on both platforms. Fuel-pump switches and flap, gear, and speedbrake mouse inputs require the foreground cockpit view. The preview shares mapped overhead switches. Local gauges, failure indications, and unmapped controls can differ between seats.
- The 737 guest sees host MCP lights and the two host CDU pages in **Shared 737 FMC / MCP**. The window mirrors the CDU text and EXEC light using printable equivalents for special symbols. The guest's native CDU pages and navigation display are local. Zibo and other 737 variants have separate bindings and are outside this profile.
- **Shared route and systems** shows the host's active leg, up to 44 flight-plan entries around it, and selected system indications on all three profiles. The guest's native Garmin and 737 display pages can differ from the host's. GNS and G1000 cursor, menu, and softkey actions use the host's current page. The expanded controls, including simulated engine-start and emergency actions, await live verification on both platforms.
- Automatic reconnect and network quality metrics beyond libdatachannel RTT/byte counters are incomplete.
- Windows x64 packages passed static binary and archive inspection. Windows execution and simulator testing are pending.
- macOS binaries are ad-hoc/un-signed development artifacts and have not been notarized.
- Direct P2P may fail behind symmetric NAT/CGNAT. There is deliberately no TURN fallback.
