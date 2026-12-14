# Known issues

- Separate Aircraft sessions use manual clipboard codes. A new exchange is needed after a lost connection.
- Only one plugin can own TCAS targets. If another plugin has control, XPlaneTogether can still render its 3D aircraft.
- The bundled generic model has static geometry. Detailed liveries and control-surface animations depend on the chosen CSL model and available state.
- Shared cockpit preview requires both aircraft to start parked nearby. The matching preview can load installed stock variants when the guest's engines are off. Aircraft matching starts fresh parked flights and preserves the guest's original model, parked location, and mapped settings on a normal return. Full simulator flight setup and aircraft-specific state remain outside the saved state.
- Shared snapshots cover position, attitude, basic flight indications, parking brake, flaps, gear handle, selected switches and exterior lights, radios, and transponder. C172 GNS radio tuning and transponder code and mode are shared. GPS navigation pages and flight plans, G1000-specific controls, engine operations, fuel quantities, and airborne mode switching remain incomplete.
- The shared-cockpit smoke check uses a stock C172 SP and a local fixture peer. Other aircraft, extended flight and two real simulators remain unverified.
- The stock 737-800 adapter is build-verified only. Flap, gear, and speedbrake mouse dragging is implemented for the foreground cockpit view on macOS and Windows and awaits a live check. Additional overhead systems and FMC inputs remain pending.
- Automatic reconnect and network quality metrics beyond libdatachannel RTT/byte counters are incomplete.
- Windows x64 packages passed static binary and archive inspection. Windows execution and simulator testing are pending.
- macOS binaries are ad-hoc/un-signed development artifacts and have not been notarized.
- Direct P2P may fail behind symmetric NAT/CGNAT. There is deliberately no TURN fallback.
