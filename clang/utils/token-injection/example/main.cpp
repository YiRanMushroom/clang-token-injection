// The program: geo::perimeter runs natively at compile time.
#include <cstdio>
#include <meta>
import geo;
import units;
import rec;
import tally;

constexpr int p = geo::perimeter(2, 4);
static_assert(p == 12);
static_assert(twice_perimeter(2, 4) == 24);

int units_native_version(); // side.cpp

// Getters made by geo's native version (4.4).
struct Size {
  int w, h;
  consteval { std::meta::queue_injection(geo::getters(^^{ w, h })); }
};

int main() {
  // Both versions of units are in the program, each with its own entities.
  if (version() != 1 || units_native_version() != 2)
    return 1;
  if (Size{2, 4}.get_w() != 2 || Size{2, 4}.get_h() != 4)
    return 2;
  if (tally(2, 4) != 6)
    return 3;
  std::printf("%d\n", p);
}
