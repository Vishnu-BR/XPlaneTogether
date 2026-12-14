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

Manual invitation and response codes contain SDP, ICE candidates, a DTLS fingerprint, a protocol marker, and a 128-bit session identifier. Exchange the codes privately with the intended peer. STUN discovers public candidate addresses. At the gathering deadline, the code can use candidates already discovered. Some CGNAT combinations prevent a direct connection.

Network callbacks feed bounded queues. A worker handles signaling, WebRTC and packet validation. The simulator flight loop samples the local aircraft, checks distance to the peer and updates XPMP2 on X-Plane's main thread. Frequent state is interpolated 100 ms behind reception and extrapolated for at most 250 ms. Aircraft with no fresh updates for three seconds are removed.

Packets carry magic, protocol version, kind, sequence, ownership epoch, monotonic timestamp, bounded payload length, and CRC-32. Separate Aircraft rejects unknown kinds, version mismatches, oversized or truncated packets, checksum failures, and duplicate or out-of-order updates. It uses receiver arrival time for freshness because the two monotonic clocks have different origins.

Mode changes use `Prepare → AwaitAcceptance → LoadAircraft → Synchronize → Verify → Commit`, with `Abort → Recover` on failure. The current mode changes only at commit.
