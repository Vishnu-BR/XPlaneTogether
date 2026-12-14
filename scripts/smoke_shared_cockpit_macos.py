#!/usr/bin/env python3
"""Exercise shared cockpit in a parked stock C172 with a local fixture peer."""

import argparse
import base64
import urllib.error
import urllib.parse
from pathlib import Path

from smoke_xplane_macos import FlightPeer, Simulator, clipboard, copy_code, eventually, put


STEAM_GAUGE_C172 = "Aircraft/Laminar Research/Cessna 172 SP/Cessna_172SP.acf"


class CockpitSimulator(Simulator):
    def dataref(self, name):
        query = urllib.parse.urlencode({"filter[name]": name})
        dataref, = self.api(f"/datarefs?{query}")["data"]
        return self.api(f"/datarefs/{dataref['id']}/value")["data"]

    def airframe(self):
        value = self.dataref("sim/aircraft/view/acf_relative_path")
        return base64.b64decode(value).rstrip(b"\0").decode().replace("\\", "/")


def verify_host(simulator, peer, systems):
    pitot = "sim/cockpit2/ice/ice_pitot_heat_on_pilot"
    original_pitot = simulator.dataref(pitot) if systems else None
    simulator.command("cockpit_invite")
    peer.expect("COCKPIT_FIXTURE_ACTIVE", 14)
    if systems:
        peer.expect("COCKPIT_SYSTEMS_RECEIVED", 10)
        eventually(lambda: simulator.dataref(pitot) != original_pitot, 8, "guest pitot command on the host")
        simulator.activate("sim/ice/pitot_heat0_tog")
        eventually(lambda: simulator.dataref(pitot) == original_pitot, 8, "host pitot switch restored")
        print("PASS X-Plane host: sent extended systems and executed the guest's pitot switch command", flush=True)
    simulator.command("cockpit_controls")
    peer.expect("COCKPIT_FIXTURE_CONTROLS", 10)
    overrides = ("sim/operation/override/override_joystick",
                 "sim/operation/override/override_throttles",
                 "sim/operation/override/override_toe_brakes")
    pitch = "sim/joystick/yoke_pitch_ratio"
    eventually(lambda: all(simulator.dataref(ref) == 1 for ref in overrides) and simulator.dataref(pitch) > 0.08,
               8, "guest pitch to drive the host")
    simulator.command("cockpit_reclaim")
    eventually(lambda: all(simulator.dataref(ref) == 0 for ref in overrides), 8, "host overrides released on reclaim")
    simulator.command("cockpit_controls")
    eventually(lambda: all(simulator.dataref(ref) == 1 for ref in overrides), 8, "second control handoff")
    peer.close()
    eventually(lambda: all(simulator.dataref(ref) == 0 for ref in overrides), 8, "host overrides released on disconnect")
    print("PASS X-Plane host: guest pitch drove host, emergency reclaim and peer loss released controls", flush=True)


def verify_guest(simulator, peer, systems, connection_loss, climb, match_aircraft):
    peer.expect("COCKPIT_FIXTURE_INVITED", 10)
    path = "sim/operation/override/override_planepath"
    latitude = "sim/flightmodel/position/latitude"
    elevation = "sim/flightmodel/position/elevation"
    radio = "sim/cockpit2/radios/actuators/com1_frequency_hz_833"
    starting_latitude = simulator.dataref(latitude)
    starting_elevation = simulator.dataref(elevation)
    starting_radio = simulator.dataref(radio)
    original_airframe = simulator.airframe()
    if match_aircraft and original_airframe == STEAM_GAUGE_C172:
        raise RuntimeError("Start in another stock C172 variant, such as the G1000, for this scenario")
    settings = {
        "sim/cockpit2/radios/actuators/com1_standby_frequency_hz_833": 122800,
        "sim/cockpit2/autopilot/heading_dial_deg_mag_pilot": 88,
        "sim/cockpit2/autopilot/altitude_dial_ft": 4200,
        "sim/cockpit2/gauges/actuators/barometer_setting_in_hg_pilot": 30.14,
        "sim/cockpit2/ice/ice_pitot_heat_on_pilot": 1,
        "sim/cockpit2/radios/actuators/transponder_mode": 3,
    }
    original_settings = {ref: simulator.dataref(ref) for ref in settings} if systems else {}

    def read_settings(values):
        return all(abs(simulator.dataref(ref) - target) < 0.02 for ref, target in values.items())
    if simulator.dataref(path)[0] != 0:
        raise RuntimeError("Simulator already has a player-aircraft position override")
    simulator.command("cockpit_accept")
    peer.expect("COCKPIT_FIXTURE_ACTIVE", 85 if match_aircraft else 14)
    if match_aircraft:
        eventually(lambda: simulator.airframe() == STEAM_GAUGE_C172, 8, "the host's exact C172 variant to load")
    eventually(lambda: simulator.dataref(path)[0] == 1 and simulator.dataref(radio) == 123450
               and abs(simulator.dataref(latitude) - starting_latitude) > 0.00008,
               8, "guest aircraft and COM1 to follow the host")
    if systems:
        eventually(lambda: read_settings(settings), 8, "standby radio, AP targets, barometer, pitot and transponder to mirror")
    if climb:
        eventually(lambda: simulator.dataref(elevation) - starting_elevation > 10
                   and simulator.dataref("sim/flightmodel/position/indicated_airspeed") > 60
                   and simulator.dataref("sim/flightmodel/position/theta") > 5,
                   12, "guest altitude, IAS and pitch to follow the fixture host's climb")
        print("PASS X-Plane guest: altitude, IAS and pitch followed an airborne host after ground entry", flush=True)
    leave_start = simulator.log_path.stat().st_size
    if connection_loss:
        peer.close()
    else:
        simulator.command("cockpit_leave")
        peer.expect("COCKPIT_FIXTURE_LEFT", 10)
    eventually(lambda: (not match_aircraft or simulator.airframe() == original_airframe) and
               simulator.dataref(path)[0] == 0 and
               simulator.dataref(radio) == starting_radio and
               abs(simulator.dataref(elevation) - starting_elevation) < 3.0 and
               abs(simulator.dataref(latitude) - starting_latitude) < 0.00004,
               85 if match_aircraft else 8, "guest aircraft, position, COM1 and override to be restored")
    if match_aircraft:
        print("PASS X-Plane guest: invited C172 variant loaded and original variant restored", flush=True)
    if systems:
        eventually(lambda: read_settings(original_settings), 8, "original guest cockpit settings to be restored")
    if connection_loss:
        print("PASS X-Plane guest: original position, override and cockpit settings restored on peer loss", flush=True)
    else:
        eventually(lambda: "Remote XPMP2 aircraft instanced for C172" in simulator.log_since(leave_start),
                   12, "Separate Aircraft traffic to return without reconnecting")
        print("PASS X-Plane guest: position and COM1 mirrored and restored, separate traffic returned", flush=True)
        if systems:
            print("PASS X-Plane guest: extended cockpit settings mirrored and restored", flush=True)


def smoke(simulator, binary, role, systems, climb, match_aircraft=False):
    start = simulator.log_path.stat().st_size
    original = clipboard()
    codes = set()
    fixture = "host-climb" if climb else "host"
    if role == "host":
        fixture = "guest"
    peer = FlightPeer(binary, fixture, mode="cockpit")
    try:
        simulator.command("create")
        invitation = copy_code(simulator, original)
        codes.add(invitation.encode())
        peer.submit(invitation)
        response = peer.expect("XPT1:")
        codes.add(response.encode())
        put(response.encode())
        simulator.command("apply_response")
        peer.expect("COCKPIT_FIXTURE_READY")
        peer.expect("PARKED_C172_RECEIVED")
        eventually(lambda: "Remote XPMP2 aircraft instanced for C172" in simulator.log_since(start),
                   12, "separate C172 traffic to reach X-Plane")
        if role == "host":
            verify_host(simulator, peer, systems)
        else:
            verify_guest(simulator, peer, systems, role == "guest-loss", climb, match_aircraft)
    finally:
        try:
            peer.close()
            try:
                simulator.command("disconnect")
            except urllib.error.URLError:
                pass
        finally:
            if clipboard() in codes:
                put(original)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path, help="Log.txt from a running X-Plane flight")
    parser.add_argument("tester", type=Path, help="path to XPlaneTogether-NetworkTester")
    parser.add_argument("--port", type=int, default=8086)
    parser.add_argument("--role", choices=("host", "guest", "guest-loss", "both"), default="both")
    parser.add_argument("--systems", action="store_true", help="also exercise the extended cockpit systems")
    parser.add_argument("--climb", action="store_true", help="simulate a host climb after parked guest entry")
    parser.add_argument("--match-aircraft", action="store_true", help="start the simulator in a different stock C172 variant")
    args = parser.parse_args()
    simulator = CockpitSimulator(args.log, args.port)
    roles = ("host", "guest") if args.role == "both" else (args.role,)
    for role in roles:
        smoke(simulator, args.tester.resolve(), role, args.systems, args.climb, args.match_aircraft)


if __name__ == "__main__":
    main()
