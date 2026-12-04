// <gtl/native_eval> is installed with the compiler: found with no -I, on the
// compile-time side and on the native side (TOKEN_INJECTION_RUNTIME), with
// its detail headers (gtl/detail/native_consteval, gtl/detail/wire_access).
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Xclang -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections -Wall -Werror %s
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Xclang -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections -Wall -Werror -DTOKEN_INJECTION_RUNTIME %s

#include <gtl/native_eval>

namespace geo {
@wire struct point { double x, y; };
#ifdef TOKEN_INJECTION_RUNTIME
@native_consteval_implementation double norm2(const point &p) {
  return p.x * p.x + p.y * p.y;
}
#else
@native_consteval consteval double norm2(const point &);
#endif
} // namespace geo

static_assert(gtl::native::wire::access<geo::point>::check() ==
              gtl::native::wire::check<std::tuple<double, double>>("geo::point"));
