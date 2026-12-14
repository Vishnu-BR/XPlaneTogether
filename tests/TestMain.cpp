#include "Test.hpp"

#include <iostream>

int main() {
  std::size_t failed = 0;
  for (const auto& [name, test] : xpt::test::registry()) {
    try { test(); std::cout << "PASS " << name << '\n'; }
    catch (const std::exception& e) { ++failed; std::cerr << "FAIL " << name << ": " << e.what() << '\n'; }
  }
  std::cout << (xpt::test::registry().size() - failed) << "/" << xpt::test::registry().size() << " tests passed\n";
  return failed == 0 ? 0 : 1;
}
