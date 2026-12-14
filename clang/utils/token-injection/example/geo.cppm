// geo: the program uses its target version; its native version runs inside
// the compiler.
native target module;
#ifndef GEO_IMPORT_GTL
#include <gtl/tokens>
#endif
#include <meta>
export native target module geo;

#ifdef __GCPP_NATIVE__
import geohelp; // compiled for the native machine
#ifdef GEO_IMPORT_GTL
// A module of an imported library (gcpp::gtl), compiled for the native
// machine (check-matrix.sh).
import gtl.tokens;
#endif
namespace geo {
int twice_sum(int a, int b); // geo_impl.cpp
@std::meta::native_consteval_implementation export int perimeter(int w, int h) {
  return twice_sum(w, h) * GEO_UNIT * unit();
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
