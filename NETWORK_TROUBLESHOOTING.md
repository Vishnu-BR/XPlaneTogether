# Network troubleshooting

The tester and plugin use direct ICE candidates only. STUN can reveal public mappings but cannot relay gameplay traffic.

If connection fails:

1. Confirm the local `self-test` passes on each computer.
2. Allow incoming UDP for X-Plane/the tester in the OS firewall.
3. Check whether either connection has usable IPv6; direct IPv6 often avoids CGNAT restrictions.
4. Verify the complete invitation/response code was copied without truncation.
5. Try the same LAN to distinguish an application issue from ISP NAT traversal.
6. Record local/remote candidate addresses and the exact error from the tester.

If both sides are behind incompatible symmetric NAT or ISP CGNAT, a direct connection may be impossible without router changes or a relay. XPlaneTogether reports that condition; it does not silently use TURN or a cloud service.
