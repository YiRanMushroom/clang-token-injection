// An ordinary library of the native project, used by geo.
module;
#include <cmath>
export module mathlib;

export namespace mathlib {
double distance(double x0, double y0, double x1, double y1) {
  return std::hypot(x1 - x0, y1 - y0);
}
} // namespace mathlib
