// geo: the program uses its target version; its native version runs inside
// the compiler.
native target module;
#include <meta>
export native target module geo;

#ifdef __GCPP_NATIVE__
namespace geo {
int twice_sum(int a, int b); // geo_impl.cpp
@std::meta::native_consteval_implementation export int perimeter(int w, int h) {
  return twice_sum(w, h) * GEO_UNIT;
}
} // namespace geo
#else
namespace geo {
@std::meta::native_consteval export consteval int perimeter(int w, int h);
} // namespace geo
#endif
