# Architecture

The authoritative simulator host runs X-Plane flight physics and aircraft systems. The pilot-flying role is independent of simulation host. Only control messages matching the current owner and ownership epoch may affect the host.

The transport has five WebRTC data channels:

| Channel | Delivery | Purpose |
|---|---|---|
| position | unordered, zero retransmits | 30 Hz aircraft pose and animation state |
| controls | unordered, zero retransmits | up to 60 Hz primary controls |
| commands | reliable, ordered | validated cockpit commands |
| snapshots | reliable, ordered | complete authoritative state |
| session | reliable, ordered | negotiation, ownership, transitions, ping |

Manual invitation and response codes contain the complete SDP, ICE candidates, DTLS fingerprint, a protocol marker, and a 128-bit session identifier. There is no room-code service. STUN is used only to discover candidates. TURN is not configured, so CGNAT combinations can fail rather than silently relaying traffic.

Network callbacks feed bounded queues. XPLM/XPMP2 work is performed by the simulator flight loop on the main thread. Frequent state is interpolated 100 ms behind reception and extrapolated for at most 250 ms.

Packets carry magic, protocol version, kind, sequence, ownership epoch, monotonic timestamp, bounded payload length, and CRC-32. The receiver rejects unknown kinds, version mismatches, oversized/truncated packets, checksum failures, duplicate/out-of-order sequences, and stale timestamps.

Mode changes use `Prepare → AwaitAcceptance → LoadAircraft → Synchronize → Verify → Commit`, with `Abort → Recover` on failure. The current mode changes only at commit.
