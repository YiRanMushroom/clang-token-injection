// gtl.string.cppm - the module gtl.string: <gtl/string> as a named module
// (recon/spec/behavior.md 17.6).
module;
#include <compare>
#include <concepts>
#include <cstddef>
#include <initializer_list>
#include <meta>
#include <string>
#include <string_view>
#include <type_traits>
#include <gtl/raw>
#include <gtl/text>

export module gtl.string;

export import gtl.raw;
export import gtl.text;

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winclude-angled-in-module-purview"
export extern "C++" {
#include <gtl/string>
}
#pragma clang diagnostic pop
