// The native code: an ordinary module, compiled for the machine that
// compiles. Its functions run inside the compiler.
module;
#include <meta>
#include <vector>
export module geo;
import mathlib;

consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}

export namespace geo {
// The perimeter of a polygon given as x0, y0, x1, y1, ...
@impl double perimeter(std::vector<double> xy) {
  double s = 0;
  for (size_t i = 0, n = xy.size() / 2; i != n; ++i) {
    size_t j = (i + 1) % n;
    s += mathlib::distance(xy[2 * i], xy[2 * i + 1], xy[2 * j], xy[2 * j + 1]);
  }
  return s;
}
} // namespace geo
