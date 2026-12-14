#!/usr/bin/env python3
"""Exercise a parked stock C172, 737-800 or Vision Jet with a local fixture peer."""

import argparse
import base64
import json
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

from smoke_xplane_macos import FlightPeer, Simulator, clipboard, copy_code, eventually, put


STEAM_GAUGE_C172 = "Aircraft/Laminar Research/Cessna 172 SP/Cessna_172SP.acf"
COM1_STANDBY = "sim/cockpit2/radios/actuators/com1_standby_frequency_hz_833"
NAV2_STANDBY = "sim/cockpit2/radios/actuators/nav2_standby_frequency_hz"
TRANSPONDER_CODE = "sim/cockpit2/radios/actuators/transponder_code"
TRANSPONDER_MODE = "sim/cockpit2/radios/actuators/transponder_mode"
B738_POSITION_LIGHTS = "laminar/B738/toggle_switch/position_light_pos"
B738_TAXI_LIGHTS = "laminar/B738/toggle_switch/taxi_light_brightness_pos"
MCP_AIRSPEED = "sim/cockpit2/autopilot/airspeed_dial_kts_mach"
B738_GUARDS = "laminar/B738/button_switch/guard_cover_pos"
B738_BUS_GUARD = "laminar/B738/guard_cover04"
SF50_FAN = "sim/cockpit2/pressurization/actuators/fan_setting"
BATTERIES = "sim/cockpit2/electrical/battery_on"


class CockpitSimulator(Simulator):
    def dataref_id(self, name):
        query = urllib.parse.urlencode({"filter[name]": name})
        dataref, = self.api(f"/datarefs?{query}")["data"]
        return dataref["id"]

    def dataref(self, name):
        return self.api(f"/datarefs/{self.dataref_id(name)}/value")["data"]

    def set_dataref(self, name, value):
        request = urllib.request.Request(f"{self.root}/datarefs/{self.dataref_id(name)}/value",
                                         data=json.dumps({"data": value}).encode(),
                                         headers={"Content-Type": "application/json"}, method="PATCH")
        with urllib.request.urlopen(request, timeout=8):
            pass

    def airframe(self):
        value = self.dataref("sim/aircraft/view/acf_relative_path")
        return base64.b64decode(value).rstrip(b"\0").decode().replace("\\", "/")


def restore_detent(simulator, ref, target, increase, decrease):
    for _ in range(4):
        current = simulator.dataref(ref)
        if abs(current - target) < 0.05:
            return
        simulator.activate(increase if current < target else decrease)
        eventually(lambda: simulator.dataref(ref) != current, 4, f"{ref} to move toward its original setting")
    eventually(lambda: abs(simulator.dataref(ref) - target) < 0.05, 4, f"{ref} to return to its original setting")


def verify_host(simulator, peer, systems, avionics, b738=False, sf50=False, b738_overhead=False):
    pitot = "sim/cockpit2/ice/ice_pitot_heat_on_pilot"
    original_pitot = simulator.dataref(pitot) if systems and not b738 and not sf50 else None
    if b738:
        b738_before = {ref: simulator.dataref(ref) for ref in (B738_POSITION_LIGHTS, B738_TAXI_LIGHTS, MCP_AIRSPEED)}
    if avionics:
        original = {ref: simulator.dataref(ref) for ref in (COM1_STANDBY, NAV2_STANDBY, TRANSPONDER_CODE, TRANSPONDER_MODE)}
    if sf50:
        battery_before, fan_before = simulator.dataref(BATTERIES)[1], simulator.dataref(SF50_FAN)
    simulator.command("cockpit_invite")
    peer.expect("COCKPIT_FIXTURE_ACTIVE", 14)
    if systems:
        peer.expect("COCKPIT_SYSTEMS_RECEIVED", 10)
    if systems and not b738 and not sf50:
        eventually(lambda: simulator.dataref(pitot) != original_pitot, 8, "guest pitot command on the host")
        simulator.activate("sim/ice/pitot_heat0_tog")
        eventually(lambda: simulator.dataref(pitot) == original_pitot, 8, "host pitot switch restored")
        print("PASS X-Plane host: sent extended systems and executed the guest's pitot switch command", flush=True)
    if b738:
        peer.expect("B738_PANEL_COMMANDS_SENT", 12)
        eventually(lambda: all(simulator.dataref(ref) != value for ref, value in b738_before.items()),
                   10, "guest position lights, taxi lights and MCP speed adjustments")
        print("PASS X-Plane 737 host: guest operated lights and the MCP speed knob", flush=True)
        for ref, increase, decrease in (
            (B738_POSITION_LIGHTS, "laminar/B738/toggle_switch/position_light_up", "laminar/B738/toggle_switch/position_light_down"),
            (B738_TAXI_LIGHTS, "laminar/B738/toggle_switch/taxi_light_brightness_pos_dn", "laminar/B738/toggle_switch/taxi_light_brightness_pos_up"),
            (MCP_AIRSPEED, "sim/autopilot/airspeed_up", "sim/autopilot/airspeed_down"),
        ):
            restore_detent(simulator, ref, b738_before[ref], increase, decrease)
    if b738_overhead:
        peer.expect("B738_OVERHEAD_AND_CDU_OK", 12)
        print("PASS X-Plane 737 host: guest changed and restored bus transfer, a fuel pump, an electrical hydraulic pump, APU bleed and window heat. Both CDU screens reached the fixture", flush=True)
    if sf50:
        peer.expect("SF50_PANEL_COMMANDS_SENT", 12)
        try:
            eventually(lambda: simulator.dataref(BATTERIES)[1] != battery_before and simulator.dataref(SF50_FAN) != fan_before,
                       8, "guest battery 2 and cabin fan commands")
            if simulator.dataref("sim/operation/override/override_joystick") != 0:
                raise RuntimeError("Vision Jet cockpit controls changed flight-control ownership")
            print("PASS X-Plane Vision Jet host: monitoring guest operated battery 2 and the cabin fan", flush=True)
        finally:
            if simulator.dataref(BATTERIES)[1] != battery_before:
                simulator.activate("sim/electrical/battery_2_toggle")
            restore_detent(simulator, SF50_FAN, fan_before, "sim/pressurization/fan_up", "sim/pressurization/fan_down")
    if avionics:
        try:
            eventually(lambda: simulator.dataref(COM1_STANDBY) != original[COM1_STANDBY]
                       and simulator.dataref(NAV2_STANDBY) != original[NAV2_STANDBY]
                       and simulator.dataref(TRANSPONDER_CODE) == 4625 and simulator.dataref(TRANSPONDER_MODE) == 1,
                       8, "guest standby tuning and full transponder keypad entry to reach the host")
            if simulator.dataref("sim/operation/override/override_joystick") != 0:
                raise RuntimeError("Guest avionics changed flight-control ownership")
            print("PASS X-Plane host: monitoring guest tuned COM1 and NAV2 and set transponder code 4625 in standby",
                  flush=True)
        finally:
            for ref, value in original.items():
                simulator.set_dataref(ref, value)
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


def verify_guest(simulator, peer, systems, connection_loss, climb, match_aircraft, avionics,
                 b738=False, sf50=False, b738_overhead=False):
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
        COM1_STANDBY: 122800,
        "sim/cockpit2/autopilot/heading_dial_deg_mag_pilot": 88,
        "sim/cockpit2/autopilot/altitude_dial_ft": 4200,
        "sim/cockpit2/gauges/actuators/barometer_setting_in_hg_pilot": 30.14,
        "sim/cockpit2/ice/ice_pitot_heat_on_pilot": 1,
        TRANSPONDER_MODE: 3,
    }
    if avionics:
        settings.update({NAV2_STANDBY: 11520, TRANSPONDER_CODE: 1200})
    if b738:
        settings = {
            B738_POSITION_LIGHTS: 1,
            B738_TAXI_LIGHTS: 1,
            MCP_AIRSPEED: 210,
            "laminar/B738/knob/transponder_pos": 4,
            "laminar/B738/flt_ctrls/speedbrake_lever": 0.0889,
            "sim/cockpit2/controls/park_brake_valve": 1,
        }
    if sf50:
        settings = {COM1_STANDBY: 122800, SF50_FAN: 2}
        battery_before = simulator.dataref(BATTERIES)[1]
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
        eventually(lambda: read_settings(settings), 8, "the host's mapped cockpit settings to appear in the guest")
    if b738_overhead:
        simulator.activate("sim/FMS/index")
        simulator.activate("sim/FMS2/index")
        peer.expect("B738_CDU_KEYS_RECEIVED", 10)
        print("PASS X-Plane 737 guest: INDEX key on both CDUs reached the host fixture", flush=True)
    if sf50:
        eventually(lambda: simulator.dataref(BATTERIES)[1] == 1, 8, "host battery 2 state to appear in the guest")
        simulator.activate("sim/GPS/g1000n1_com_inner_up")
        simulator.activate("sim/GPS/g1000n3_fpl")
        peer.expect("SF50_AVIONICS_RECEIVED", 10)
        eventually(lambda: simulator.dataref(COM1_STANDBY) == 122805, 8, "host COM1 standby tuning to appear in the guest")
        print("PASS X-Plane Vision Jet guest: G1000 PFD radio and center MFD flight-plan keys reached the host fixture", flush=True)
    if avionics:
        focus = "sim/cockpit/g430/g430_nav_com_sel"
        original_focus = simulator.dataref(focus)
        try:
            if original_focus[0] != 0:
                simulator.activate("sim/GPS/g430n1_nav_com_tog")
            if original_focus[1] != 1:
                simulator.activate("sim/GPS/g430n2_nav_com_tog")
            eventually(lambda: simulator.dataref(focus) == [0, 1], 8, "local GNS tuning selections")
            simulator.activate("sim/GPS/g430n1_fine_up")
            simulator.activate("sim/GPS/g430n2_fine_up")
            for command in ("standby", "CLR", "digit_4", "digit_6", "digit_2", "digit_5"):
                simulator.activate(f"sim/transponder/transponder_{command}")
            peer.expect("COPILOT_AVIONICS_RECEIVED", 10)
            returned = {COM1_STANDBY: 122805, NAV2_STANDBY: 11525, TRANSPONDER_CODE: 4625, TRANSPONDER_MODE: 1}
            eventually(lambda: read_settings(returned), 8, "the authoritative radios and transponder to mirror back")
            print("PASS X-Plane guest: GNS knobs targeted the selected bands and the host returned the tuned values",
                  flush=True)
        finally:
            for unit, value in enumerate(simulator.dataref(focus)):
                if value != original_focus[unit]:
                    simulator.activate(f"sim/GPS/g430n{unit + 1}_nav_com_tog")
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
    if sf50:
        eventually(lambda: simulator.dataref(BATTERIES)[1] == battery_before, 8, "guest battery 2 state to be restored")
    if connection_loss:
        print("PASS X-Plane guest: original position, override and cockpit settings restored on peer loss", flush=True)
    else:
        aircraft = "B738" if b738 else "SF50" if sf50 else "C172"
        eventually(lambda: f"Remote XPMP2 aircraft instanced for {aircraft}" in simulator.log_since(leave_start),
                   12, "Separate Aircraft traffic to return without reconnecting")
        print("PASS X-Plane guest: position and COM1 mirrored and restored, separate traffic returned", flush=True)
        if systems:
            print("PASS X-Plane guest: extended cockpit settings mirrored and restored", flush=True)


def smoke(simulator, binary, role, systems, climb, match_aircraft=False, avionics=False,
          b738=False, sf50=False, b738_overhead=False):
    start = simulator.log_path.stat().st_size
    original = clipboard()
    codes = set()
    fixture = "host-climb" if climb else "host"
    if role == "host":
        fixture = "guest"
    if avionics:
        fixture += "-avionics"
    if b738:
        fixture += "-b738"
    if sf50:
        fixture += "-sf50"
    peer = FlightPeer(binary, fixture, mode="cockpit")
    bus_guard_opened = False
    try:
        if b738_overhead and role == "host" and simulator.dataref(B738_GUARDS)[4] < 0.5:
            simulator.activate(B738_BUS_GUARD)
            bus_guard_opened = True
            eventually(lambda: simulator.dataref(B738_GUARDS)[4] >= 0.5, 5, "Bus Transfer switch guard to open")
        simulator.command("create")
        invitation = copy_code(simulator, original)
        codes.add(invitation.encode())
        peer.submit(invitation)
        response = peer.expect("XPT1:")
        codes.add(response.encode())
        put(response.encode())
        simulator.command("apply_response")
        peer.expect("COCKPIT_FIXTURE_READY")
        aircraft = "B738" if b738 else "SF50" if sf50 else "C172"
        peer.expect(f"PARKED_{aircraft}_RECEIVED")
        eventually(lambda: f"Remote XPMP2 aircraft instanced for {aircraft}" in simulator.log_since(start),
                   12, "separate aircraft traffic to reach X-Plane")
        if role == "host":
            verify_host(simulator, peer, systems, avionics, b738, sf50, b738_overhead)
        else:
            verify_guest(simulator, peer, systems, role == "guest-loss", climb, match_aircraft, avionics,
                         b738, sf50, b738_overhead)
    finally:
        try:
            peer.close()
            try:
                simulator.command("disconnect")
            except urllib.error.URLError:
                pass
        finally:
            try:
                if bus_guard_opened and simulator.dataref(B738_GUARDS)[4] >= 0.5:
                    simulator.activate(B738_BUS_GUARD)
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
    parser.add_argument("--avionics", action="store_true", help="exercise the radio tuning knobs and transponder keypad")
    aircraft = parser.add_mutually_exclusive_group()
    aircraft.add_argument("--b738", action="store_true", help="exercise the stock Laminar 737-800 cockpit profile")
    aircraft.add_argument("--b738-overhead", action="store_true", help="also exercise the 737 overhead and both CDUs")
    aircraft.add_argument("--sf50", action="store_true", help="exercise the stock Cirrus Vision Jet cockpit profile")
    args = parser.parse_args()
    b738 = args.b738 or args.b738_overhead
    if (b738 or args.sf50) and (args.avionics or args.climb or args.match_aircraft):
        parser.error("737-800 and Vision Jet checks require the parked-flight fixture")
    simulator = CockpitSimulator(args.log, args.port)
    roles = ("host", "guest") if args.role == "both" else (args.role,)
    for role in roles:
        smoke(simulator, args.tester.resolve(), role, args.systems or args.avionics or b738 or args.sf50,
              args.climb, args.match_aircraft, args.avionics, b738, args.sf50, args.b738_overhead)


if __name__ == "__main__":
    main()
