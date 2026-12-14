#include "Test.hpp"
#include "core/BoundedQueue.hpp"

TEST_CASE("bounded queue never grows beyond capacity") {
  xpt::BoundedQueue<int> q(2); REQUIRE(q.tryPush(1)); REQUIRE(q.tryPush(2)); REQUIRE(!q.tryPush(3)); REQUIRE(q.size() == 2);
  REQUIRE(q.pushLatest(3)); REQUIRE(q.size() == 2); REQUIRE(q.tryPop() == 2); REQUIRE(q.tryPop() == 3);
}
