// gtl.vector.cppm - the module gtl.vector: <gtl/vector> as a named module
// (recon/spec/behavior.md 17.6).

module;
#include <meta>
#include <compare>
#include <cstddef>
#include <initializer_list>
#include <iterator>
#include <stdexcept>
#include <type_traits>
#include <vector>

export module gtl.vector;


#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winclude-angled-in-module-purview"
export extern "C++" {
#include <gtl/vector>
}
#pragma clang diagnostic pop
