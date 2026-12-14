#pragma once

namespace xpt::network { class PeerTransport; }

struct CockpitFixtureOptions {
  bool hostsCockpit{};
  bool climb{};
  bool avionics{};
  bool b738{};
  bool sf50{};
};

int cockpitFixture(xpt::network::PeerTransport& peer, CockpitFixtureOptions options);
