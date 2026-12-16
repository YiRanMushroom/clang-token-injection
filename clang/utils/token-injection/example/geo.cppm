// geo: the program uses its target version; its native version runs inside
// the compiler.
native target module;
#ifndef GEO_IMPORT_GTL
#include <gtl/tokens>
#endif
#include <meta>
export native target module geo;
#ifdef GEO_IMPORT_GTL
// A module of an imported library (gcpp::gtl) in both versions; the native
// version's is compiled for the native machine. gtl.native imports
// gtl.tokens (check-matrix.sh).
import gtl.native;
#endif

#ifdef __GCPP_NATIVE__
import geohelp; // compiled for the native machine
#ifdef GEO_IMPORT_STD
// The standard library's module, compiled for the native machine
// (check-matrix.sh).
import std;
#endif
namespace geo {
int twice_sum(int a, int b); // geo_impl.cpp
@std::meta::native_consteval_implementation export int perimeter(int w, int h) {
#ifdef GEO_IMPORT_STD
  return std::max(twice_sum(w, h), 0) * GEO_UNIT * unit();
#else
  return twice_sum(w, h) * GEO_UNIT * unit();
#endif
}
// Tokens in, tokens out (4.4): a getter for each field, which the caller
// injects.
@std::meta::native_consteval_implementation export std::meta::native::token_sequence
getters(std::meta::native::token_sequence fields) {
  using namespace std::meta::native;
  token_sequence out;
  for (auto f : gtl::split_commas(fields))
    out = out + tokenize("auto get_" + source_text_of(f) + "() const { return ") +
          f + tokenize("; }");
  return out;
}
} // namespace geo
#else
namespace geo {
@std::meta::native_consteval export consteval int perimeter(int w, int h);
@std::meta::native_consteval export consteval std::meta::token_sequence
getters(std::meta::token_sequence fields);
} // namespace geo
#endif
