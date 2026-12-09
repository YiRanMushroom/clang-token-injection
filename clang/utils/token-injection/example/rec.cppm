// rec: native code of app that uses the native version of geo, a module of
// the library geo that app links (geo's twin gives it to app's twin).
native target module;
#include <meta>
export native target module rec;

#ifdef __GCPP_NATIVE__
native import geo;
@std::meta::native_consteval_implementation export int twice_perimeter(int w, int h) {
  return 2 * geo::perimeter(w, h);
}
#else
@std::meta::native_consteval export consteval int twice_perimeter(int w, int h);
#endif
