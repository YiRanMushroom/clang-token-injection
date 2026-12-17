// rec: native code of app that uses geo, a module of the library geo that app
// links, and units, a module of app. Native code imports their target
// versions, compiled for the native machine (spec 4.5). geo::perimeter is
// @native_consteval there too: it is called in constant evaluation, and the
// compiler runs geo's native library while rec's native version compiles.
native target module;
#include <meta>
export native target module rec;

#ifdef __GCPP_NATIVE__
import geo;
import units;
constexpr int perimeter_2_4 = geo::perimeter(2, 4);
@std::meta::native_consteval_implementation export int twice_perimeter_2_4() {
  return 2 * perimeter_2_4;
}
// units is a module of app, like rec: its native version runs here.
constexpr int units_four_here = units_four();
@std::meta::native_consteval_implementation export int rec_units_four() {
  return units_four_here;
}
@std::meta::native_consteval_implementation export int units_version() {
  return version();
}
#else
@std::meta::native_consteval export consteval int twice_perimeter_2_4();
@std::meta::native_consteval export consteval int units_version();
@std::meta::native_consteval export consteval int rec_units_four();
#endif
