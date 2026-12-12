// gtl.vector.cppm - the module gtl.vector: <gtl/vector> as a named module
// (recon/spec/behavior.md 17.6).

module;
#include <compare>
#include <cstddef>
#include <initializer_list>
#include <iterator>
#include <meta>
#include <type_traits>
#include <vector>
#include <gtl/raw>

export module gtl.vector;

export import gtl.raw;

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winclude-angled-in-module-purview"
export extern "C++" {
#include <gtl/vector>
}
#pragma clang diagnostic pop
