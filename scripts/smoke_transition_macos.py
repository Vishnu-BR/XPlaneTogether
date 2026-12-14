#!/usr/bin/env python3
"""Verify native G1000 routing or airborne cockpit switching in a stock Vision Jet."""

import argparse
import base64
import math
import re
import urllib.error
from pathlib import Path

from smoke_shared_cockpit_macos import CockpitSimulator
from smoke_xplane_macos import FlightPeer, clipboard, copy_code, eventually, put


VISION_JET = "Aircraft/Laminar Research/Cirrus Vision SF50/CirrusSF50.acf"
PLANEPATH = "sim/operation/override/override_planepath"
ON_GROUND = "sim/flightmodel/failures/onground_any"
GPS_DESTINATION = "sim/cockpit2/radios/indicators/gps_nav_id"
LATITUDE = "sim/flightmodel/position/latitude"
LONGITUDE = "sim/flightmodel/position/longitude"
ELEVATION = "sim/flightmodel/position/elevation"


def active_waypoint(simulator):
    return base64.b64decode(simulator.dataref(GPS_DESTINATION)).split(b"\0", 1)[0].decode().strip()


def verify_plan(simulator, peer, probe):
    def read_plan():
        if not probe:
            return None, None, active_waypoint(simulator)
        start = simulator.log_path.stat().st_size
        simulator.activate("xpt_native_probe/read")
        line = eventually(lambda: re.search(r"unit=0 count=(\d+) active=(-?\d+) ident=(\S*)\s+legacy_count=",
                                             simulator.log_since(start)), 3, "SDK flight plan readback")
        count = int(line[1])
        return (count, int(line[2]), line[3]) if count else (0, None, "")

    original = read_plan()
    if original[2] in {"KTTD", "KHIO"}:
        raise RuntimeError(f"The guest already has test destination {original[2]}. Start with another route.")
    peer.expect("ROUTE_FIXTURE_INVITED", 15)
    simulator.command("cockpit_accept")
    peer.expect("TRANSITION_FIXTURE_ACTIVE", 10)
    for expected in ("KTTD", "KHIO"):
        try:
            eventually(lambda: read_plan()[2] == expected, 12, f"native GPS to select {expected}")
        except RuntimeError as error:
            raise RuntimeError(f"{error}. Current plan count, active index and destination: {read_plan()!r}") from error
        print(f"PASS native Vision Jet GPS selected fixture waypoint {expected}", flush=True)
    simulator.command("cockpit_leave")
    peer.expect("TRANSITION_FIXTURE_LEFT", 10)
    eventually(lambda: simulator.dataref(PLANEPATH)[0] == 0 and read_plan() == original,
               10, "the original native GPS destination and physics to be restored")
    print(f"PASS native Vision Jet GPS restored its starting destination {original[2] or '(empty)'}", flush=True)


def verify_airborne(simulator, peer):
    peer.expect("AIRBORNE_FIXTURE_INVITED", 100)
    if simulator.dataref(ON_GROUND):
        raise RuntimeError("The Vision Jet must already be airborne for the invitation")
    altitude_agl = simulator.dataref("sim/flightmodel/position/y_agl")
    simulator.command("cockpit_accept")
    peer.expect("TRANSITION_FIXTURE_ACTIVE", 10)
    eventually(lambda: simulator.dataref(PLANEPATH)[0] == 1 and not simulator.dataref(ON_GROUND),
               6, "guest position override in flight")
    print(f"PASS entered the Vision Jet shared cockpit while airborne at {altitude_agl / 0.3048:.0f} ft AGL", flush=True)

    simulator.command("leave_formation")
    departed = peer.expect("TRANSITION_FIXTURE_LEFT ", 10).split()
    latitude, longitude, altitude, heading = map(float, departed[1:])
    eventually(lambda: simulator.dataref(PLANEPATH)[0] == 0 and not simulator.dataref(ON_GROUND),
               6, "separate-aircraft physics to resume in flight")
    simulator.activate("sim/operation/pause_on")
    east = (simulator.dataref(LONGITUDE) - longitude) * 111_320 * math.cos(math.radians(latitude))
    north = (simulator.dataref(LATITUDE) - latitude) * 111_320
    angle = math.radians(heading)
    right = east * math.cos(angle) - north * math.sin(angle)
    aft = -(north * math.cos(angle) + east * math.sin(angle))
    above = simulator.dataref(ELEVATION) - altitude
    if not (170 <= right <= 310 and 70 <= aft <= 250 and 5 <= above <= 50):
        raise RuntimeError(f"Unexpected formation offset: {right:.0f} m right, {aft:.0f} m aft, {above:.0f} m up")
    print(f"PASS left into formation with physics released at {right:.0f} m right, {aft:.0f} m aft, {above:.0f} m above", flush=True)


def smoke(simulator, binary, scenario, probe=False):
    start = simulator.log_path.stat().st_size
    original = clipboard()
    codes = set()
    peer = FlightPeer(binary, scenario, mode="transition")
    try:
        simulator.command("create")
        invitation = copy_code(simulator, original)
        codes.add(invitation.encode())
        peer.submit(invitation)
        response = peer.expect("XPT1:")
        codes.add(response.encode())
        put(response.encode())
        simulator.command("apply_response")
        peer.expect("TRANSITION_FIXTURE_READY")
        if scenario == "plan":
            verify_plan(simulator, peer, probe)
        else:
            verify_airborne(simulator, peer)
        eventually(lambda: simulator.log_since(start).count("Remote XPMP2 aircraft instanced for SF50") >= 2,
                   8, "peer rendering to resume on the same connection")
        if simulator.log_since(start).count("Separate Aircraft connected") != 1:
            raise RuntimeError("The simulator did not stay on one connection across the transition")
        print("PASS Separate Aircraft traffic returned over the original connection", flush=True)
    finally:
        try:
            peer.close()
            simulator.command("disconnect")
        except urllib.error.URLError:
            pass
        finally:
            if clipboard() in codes:
                put(original)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("tester", type=Path)
    parser.add_argument("scenario", choices=("plan", "airborne"))
    parser.add_argument("--port", type=int, default=8086)
    parser.add_argument("--probe", action="store_true", help="verify the native plan through an installed local SDK probe")
    args = parser.parse_args()
    simulator = CockpitSimulator(args.log, args.port)
    if simulator.airframe() != VISION_JET:
        parser.error("Load the stock Cirrus Vision Jet first")
    smoke(simulator, args.tester.resolve(), args.scenario, args.probe)


if __name__ == "__main__":
    main()
