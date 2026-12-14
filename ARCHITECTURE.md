# Architecture

The authoritative simulator host runs X-Plane flight physics and aircraft systems. The pilot-flying role is independent of simulation host. Only control messages matching the current owner and ownership epoch may affect the host.

The transport has six WebRTC data channels.

| Channel | Delivery | Purpose |
|---|---|---|
| position | unordered, zero retransmits | up to 30 Hz aircraft pose and separate animation payloads |
| controls | unordered, zero retransmits | up to 60 Hz primary controls |
| commands | reliable, ordered | validated cockpit commands |
| snapshots | reliable, ordered | authoritative cockpit and opt-in environment state |
| session | reliable, ordered | negotiation, identity, ownership, transitions, heartbeats and recovery notices |
| navigation | reliable, ordered | bounded native flight plan and active leg |

Manual invitation and response codes contain SDP, ICE candidates, a DTLS fingerprint, a protocol marker, and a 128-bit session identifier. Exchange the codes privately with the intended peer. STUN discovers public candidate addresses. At the gathering deadline, the code can use candidates already discovered. Some CGNAT combinations prevent a direct connection.

Network callbacks feed bounded queues. A worker handles signaling, WebRTC and packet validation. The simulator flight loop samples the local aircraft, checks distance to the peer and updates XPMP2 on X-Plane's main thread. The interpolation delay can follow measured RTT and jitter or use a fixed setting. Extrapolation is limited to 250 ms. Aircraft with no fresh updates for three seconds are removed.

Packets carry magic, protocol version, kind, sequence, ownership epoch, monotonic timestamp, bounded payload length, and CRC-32. Separate Aircraft rejects unknown kinds, version mismatches, oversized or truncated packets, checksum failures, and duplicate or out-of-order updates. It uses receiver arrival time for freshness because the two monotonic clocks have different origins.

Mode changes use `Prepare → AwaitAcceptance → LoadAircraft → Synchronize → Verify → Commit`, with `Abort → Recover` on failure. The current mode changes only at commit.

Airborne entry requires explicit consent, nearby stable aircraft, and terrain clearance. The guest verifies its applied position and heading before it sends readiness. Temporary direct path loss advances the session generation, drops queued messages from the interrupted flight, and releases simulator overrides. A fresh heartbeat can restore Separate Aircraft on the same encrypted path.

Native flight plan messages contain bounded, validated v1100 FMS text and a consistent active waypoint. When the SDK can copy the route, the guest takes a restorable local copy before loading the host's plan. Optional weather and time sharing uses a separate typed snapshot, mutual opt-in, and restoration on release.
