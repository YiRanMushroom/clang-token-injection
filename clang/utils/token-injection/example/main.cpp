// The program: geo::perimeter is a consteval function whose body runs the
// native function of the same name.
#include <meta>
#include <cstdio>
#include <vector>

consteval std::meta::decorator_result native(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}

namespace geo {
@native consteval double perimeter(std::vector<double> xy);
} // namespace geo

constexpr double square = geo::perimeter({0, 0, 3, 0, 3, 3, 0, 3});
static_assert(square == 12);

int main() { std::printf("%g\n", square); }
