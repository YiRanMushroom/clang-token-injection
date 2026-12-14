// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
//
// Spec 3a.2 (-fexperimental-macro-support): a class template's base clause is
// read at each instantiation with its member list: a macro there that needs
// T is decided with the arguments.
// expected-no-diagnostics
#include <meta>
using namespace std::meta;
using seq = token_sequence;

struct Small { static constexpr int kind = 1; };
struct Large { static constexpr int kind = 2; int pad[8]; };
consteval seq small_impl(seq, seq) { return ^^{ Small }; }
consteval seq large_impl(seq, seq) { return ^^{ Large }; }
consteval base!(char) = small_impl;
consteval base!(double) = large_impl;

// Only the base clause uses a macro; the members are plain.
template <class T> struct Holder : base!(T{}) {
  T value;
  static constexpr int which() { return Holder::kind; }
};
static_assert(Holder<char>::which() == 1);
static_assert(Holder<double>::which() == 2);
static_assert(sizeof(Holder<double>) > sizeof(Holder<char>));

// Both use macros; a written base stays.
consteval seq field_impl(seq, seq a) { return ^^{ int \(a) = 3; }; }
consteval field!(...) = field_impl;
struct Tag {};
template <class T> struct Both : Tag, base!(T{}) {
  field!(n)
};
static_assert(std::is_base_of_v<Tag, Both<char>> &&
              std::is_base_of_v<Large, Both<double>> && Both<char>{}.n == 3);
