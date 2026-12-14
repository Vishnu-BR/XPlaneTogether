#include "Test.hpp"
#include "aircraft_profiles/AircraftProfile.hpp"

TEST_CASE("known default aircraft map to ICAO type") {
  REQUIRE(xpt::aircraft::inferIcaoType("Laminar Research/Boeing 737-800/b738.acf") == "B738");
  REQUIRE(xpt::aircraft::inferIcaoType("Laminar Research/Cessna 172 SP/Cessna_172SP.acf") == "C172");
  REQUIRE(xpt::aircraft::inferIcaoType("Unknown/custom.acf") == "ZZZZ");
}
