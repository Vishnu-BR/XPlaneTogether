# Aircraft compatibility

The project discovers `.acf` files at runtime; it does not assume a closed aircraft list. The installed fleet is captured in `resources/aircraft_profiles/baseline-default-aircraft.csv`.

`IMPLEMENTED` in that file means only that a baseline profile and ICAO/model-matching identity exist. No aircraft is currently marked `TESTED`. Aircraft-specific systems, writable datarefs, command behavior, avionics, engine count, and cockpit synchronization must be validated inside X-Plane individually before a higher status is assigned.

The package includes an original generic OBJ8 CSL model. Add authorized OBJ8 CSL packs under `Resources/CSL` for more type and livery matches. The window shows XPMP2's selected model and identifies fallback types.
