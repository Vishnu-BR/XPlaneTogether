# Aircraft compatibility

The project discovers `.acf` files at runtime; it does not assume a closed aircraft list. The installed fleet is captured in `resources/aircraft_profiles/baseline-default-aircraft.csv`.

`IMPLEMENTED` in that file means only that a baseline profile and ICAO/model-matching identity exist. No aircraft is currently marked `TESTED`. Aircraft-specific systems, writable datarefs, command behavior, avionics, engine count, and cockpit synchronization must be validated inside X-Plane individually before a higher status is assigned.

XPMP2 requires separately licensed/authorized OBJ8 CSL models. XPlaneTogether does not redistribute Laminar Research aircraft objects. If an exact CSL is absent, XPMP2 may select an authorized fallback and the UI must report that model match.
