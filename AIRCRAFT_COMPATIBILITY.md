# Aircraft compatibility

The project discovers `.acf` files at runtime; it does not assume a closed aircraft list. The installed fleet is captured in `resources/aircraft_profiles/baseline-default-aircraft.csv`.

`IMPLEMENTED` in that file means only that a baseline profile and ICAO/model-matching identity exist. No aircraft is currently marked `TESTED`. Aircraft-specific systems, writable datarefs, command behavior, avionics, engine count, and cockpit synchronization must be validated inside X-Plane individually before a higher status is assigned.

| Stock aircraft | Expanded profile | Live evidence |
|---|---|---|
| Cessna 172 SP, steam gauges | GNS, radio and transponder, flaps, fuel, starter, autopilot, and selected electrical and lighting controls | Earlier Mac fixture checked baseline shared flight, GNS radio and transponder, and control recovery. The current expanded build awaits live checks. |
| Laminar 737-800 | Overhead, levers, MCP and EFIS, radios, both CDU keypads and shared CDU readback | Mac fixture checked selected overhead controls, lighting, MCP speed, both CDUs, and flight-control recovery. Windows and two-simulator checks remain. |
| Cirrus Vision Jet SF50 | G1000 pilot PFD and center MFD, radios, engine and electrical, ECS, ice protection, and autopilot modes | Mac fixture checked battery 2, cabin fan, selected G1000 inputs, radio feedback, and flight-control recovery. Windows and two-simulator checks remain. |

The package includes an original generic OBJ8 CSL model with gear and flap animation. Add authorized OBJ8 CSL packs under `Resources/CSL` for more type and livery matches. The window shows XPMP2's selected model and identifies fallback types.
