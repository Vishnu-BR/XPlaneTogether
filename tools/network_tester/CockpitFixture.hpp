#pragma once

namespace xpt::network { class PeerTransport; }

int cockpitFixture(xpt::network::PeerTransport& peer, bool hostsCockpit, bool climb, bool avionics);
