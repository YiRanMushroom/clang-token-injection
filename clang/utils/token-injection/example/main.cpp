// The program: geo::perimeter runs natively at compile time.
#include <cstdio>
#include <meta>
#ifdef APP_IMPORT_STD
import std; // CMake's import std (check-matrix.sh)
#endif
#ifdef APP_IMPORT_STD_ALL
import std.all; // gcpp::std_all, compiled in the program's macro mode
#endif
#ifdef APP_IMPORT_GTL
// A module of an imported library (gcpp::gtl), whose BMI CMake compiles for
// the program (check-matrix.sh).
import gtl.tokens;
#endif
import geo;
import units;
import rec;
import tally;

constexpr int p = geo::perimeter(2, 4);
static_assert(p == 12);
#ifdef APP_IMPORT_STD
static_assert(std::string_view("geo").size() == 3);
#endif
#ifdef APP_IMPORT_STD_ALL
static_assert(std::string_view("std.all").size() == 7);
#endif
static_assert(twice_perimeter_2_4() == 24);
// units' target version, compiled for the native machine, called from native
// code (rec).
static_assert(units_version() == 1);
// units' native version, run while rec's native version compiled (same
// target).
static_assert(rec_units_four() == 4);


// Getters made by geo's native version (4.4).
struct Size {
  int w, h;
  consteval { std::meta::queue_injection(geo::getters(^^{ w, h })); }
};

int main() {
  // The program has units' target version.
  if (version() != 1)
    return 1;
  if (Size{2, 4}.get_w() != 2 || Size{2, 4}.get_h() != 4)
    return 2;
  if (tally(2, 4) != 6)
    return 3;
  std::printf("%d\n", p);
}
