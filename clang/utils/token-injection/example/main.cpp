// The program: geo::perimeter runs natively at compile time.
#include <cstdio>
import geo;
import units;

constexpr int p = geo::perimeter(2, 4);
static_assert(p == 12);

int units_native_version(); // side.cpp

int main() {
  // Both versions of units are in the program, each with its own entities.
  if (version() != 1 || units_native_version() != 2)
    return 1;
  std::printf("%d\n", p);
}
