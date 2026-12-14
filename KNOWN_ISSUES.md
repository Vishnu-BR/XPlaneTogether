# Known issues

- Separate Aircraft sessions use private clipboard codes. The same encrypted path can resume after a temporary heartbeat gap. Terminal path failure uses **Reconnect** and a fresh code exchange.
- Only one plugin can own TCAS targets. If another plugin has control, XPlaneTogether can still render its 3D aircraft.
- The bundled generic model animates gear and flaps. Detailed liveries, other surface animations, lights, and sound depend on the chosen CSL. The new asset awaits a renderer check.
- Parked aircraft matching can load installed stock variants when the guest's engines are off. It starts fresh parked flights and preserves the guest's original model, parked location, and mapped settings on a normal return. Full simulator flight setup and aircraft-specific state remain outside the saved state.
- Airborne switching requires the same supported stock variant, nearby stable flight, and terrain clearance. The Vision Jet passed a local airborne join and formation exit. Independent formation spawn, airport exit, and two-simulator airborne switching still need live checks. On a lost connection the plugin restores independent flight and releases shared flight control.
- The aircraft profiles cover mapped functions. Complete engine indications, fuel quantities, some warnings, and controls without verified mappings remain outside their coverage.
- The Mac shared-cockpit smoke checks used one live simulator and a local fixture for the stock C172 SP, 737-800 and Vision SF50. Extended flight and two-simulator checks remain.
- A Mac fixture checked selected 737-800 overhead controls and both CDUs. Windows and two-simulator checks remain. Fuel-pump switches and flap, gear, and speedbrake mouse inputs require the foreground cockpit view. Local gauges, failure indications, and unmapped controls can differ between seats.
- The 737 guest sees host MCP lights and both host CDU pages in **Shared 737 FMC / MCP**. The window mirrors CDU text and the EXEC light using printable equivalents for special symbols. The native CDU pages run independently. Zibo and other 737 variants have separate bindings and are outside this profile.
- **Shared route and systems** shows the host's active leg, up to 44 flight-plan entries around it, and selected system indications. Native route copying requires both pilots to have loaded the same aircraft before joining, plus SDK support. The host's and guest's native Garmin and 737 display pages, menus, and cursors can still differ. GNS and G1000 menu commands use the host's current page.
- Position gaps include packets that arrive out of order. The diagnostic measures missing sequence numbers in the accepted position stream. Weather sharing samples the host's regional weather near the aircraft and applies an opt-in regional override on the guest. Weather and simulator time need live verification.
- Windows x64 packages passed static binary and archive inspection. Windows execution and simulator testing are pending.
- macOS binaries are ad-hoc/un-signed development artifacts and have not been notarized.
- Direct P2P may fail behind symmetric NAT/CGNAT. There is deliberately no TURN fallback.
