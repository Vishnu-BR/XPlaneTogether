# Known issues

- The in-game window is status-only; invitation/response text entry and buttons are not connected.
- The plugin links the transport but does not yet create or manage a session.
- XPMP2 runtime initialization, CSL loading, TCAS acquisition, remote aircraft lifetime, and map integration are not yet called by the plugin entry point.
- Shared cockpit has safe ownership/transition primitives but no complete snapshot, aircraft load, system adapter, or guest physics implementation.
- Baseline aircraft profiles are not evidence of cockpit compatibility.
- Automatic reconnect and network quality metrics beyond libdatachannel RTT/byte counters are incomplete.
- Windows workflow is unverified and may require dependency/build fixes.
- macOS binaries are ad-hoc/un-signed development artifacts and have not been notarized.
- Direct P2P may fail behind symmetric NAT/CGNAT. There is deliberately no TURN fallback.
- No authorized CSL aircraft package is bundled.
