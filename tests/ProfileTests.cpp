#include "Test.hpp"
#include "aircraft_profiles/AircraftProfile.hpp"

#include <fstream>
#include <random>

TEST_CASE("known default aircraft map to ICAO type") {
  REQUIRE(xpt::aircraft::inferIcaoType("Laminar Research/Boeing 737-800/b738.acf") == "B738");
  REQUIRE(xpt::aircraft::inferIcaoType("Laminar Research/Cessna 172 SP/Cessna_172SP.acf") == "C172");
  REQUIRE(xpt::aircraft::inferIcaoType("Unknown/custom.acf") == "ZZZZ");
}

TEST_CASE("parked aircraft matching resolves only installed stock variants") {
  namespace fs = std::filesystem;
  using xpt::aircraft::parkedFlightConfig;
  const auto root = fs::temp_directory_path() / ("xpt-profile-" + std::to_string(std::random_device{}()));
  struct RemoveTree {
    fs::path path;
    ~RemoveTree() { std::error_code error; fs::remove_all(path, error); }
  } cleanup{root};
  fs::create_directories(root / "Aircraft/Laminar Research/C172");
  constexpr auto aircraft = "Aircraft/Laminar Research/C172/stock.acf";
  std::ofstream(root / aircraft).put('\n');
  xpt::protocol::AircraftState parked;
  parked.onGround = true;
  parked.latitudeDeg = 45.58;
  parked.longitudeDeg = -122.58;
  parked.headingDeg = 280;
  const auto config = parkedFlightConfig(root, aircraft, parked);
  REQUIRE(config);
  REQUIRE(config->find("\"lle_ground_start\"") != std::string::npos);
  REQUIRE(config->find("\"running\":false") != std::string::npos);
  REQUIRE(!parkedFlightConfig(root, "Aircraft/Laminar Research/C172/missing.acf", parked));
  REQUIRE(!parkedFlightConfig(root, "Aircraft/Laminar Research/../C172/stock.acf", parked));
  std::ofstream(root / "outside.acf").put('\n');
  std::error_code error;
  fs::create_symlink(root / "outside.acf", root / "Aircraft/Laminar Research/C172/alias.acf", error);
  if (!error) REQUIRE(!parkedFlightConfig(root, "Aircraft/Laminar Research/C172/alias.acf", parked));
  parked.engineBits = 1;
  REQUIRE(!parkedFlightConfig(root, aircraft, parked));
  parked.engineBits = 0;
  parked.onGround = false;
  REQUIRE(!parkedFlightConfig(root, aircraft, parked));
}
