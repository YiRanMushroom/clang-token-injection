// gtl headers name only reserved identifiers of their own: a user's macro
// with an ordinary name does not change them (recon/spec/behavior.md 17).
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Wall -Werror %s

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>
#include <meta>

#define K error
#define V error
#define T error
#define Compare error
#define Hash error
#define init error
#define v error
#define k error
#define it error
#define args error
#define Args error
#define m error
#define M error
#define pos error
#define It error
#define o error
#define a error
#define b error
#define lo error
#define hi error
#define mid error
#define upper error
#define entries_ error
#define slots_ error
#define bound error
#define rehash error
#define slot_of error
#define mask error
#define i error
#define n error
#define e error
#define r error
#define s error
#define h error
#define c error
#define x error
#define seed error
#define detail error
#define hash_bytes error
#define mix error
#define hash_lookup error
#define member error
#define adl error
#define builtin error
#define call error

#include <gtl/map>
#include <gtl/hash_map>

consteval bool use() {
  gtl::map<int, int> m1 = {{2, 20}, {1, 10}};
  gtl::hash_map<int, int> h1 = {{1, 10}};
  gtl::hash_map<std::meta::info, int> h2;
  h2[^^int] = 1;
  return m1.at(1) == 10 && m1.begin()->first == 1 && h1.at(1) == 10 &&
         h2.at(^^int) == 1;
}
static_assert(use());
