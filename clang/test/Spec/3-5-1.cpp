// recon/spec/behavior.md 3.5, example 1 (P3294 89891be): name! finds macro declarations only, by ordinary lookup: inner scopes, qualified names, using-declarations; no argument-dependent lookup for name!(...) (only for the receiver form and operators); a variable of the same name does not get in the way.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
#include <string>
#include <type_traits>
using seq = std::meta::token_sequence;
using namespace std::meta;

// Added: the function the inserted tokens call.
constexpr int print_int(int v) { return v; }

namespace lib {
  struct Pt { int x; };
  consteval seq show_pt(seq, seq a) { return ^^{ print_int((\(a)).x) }; }
  consteval show!(Pt) = show_pt;

  @std::meta::macro consteval seq len(seq r, seq) { return ^^{ (\(r)).size() }; }
}

void use() {   // added: a function around the statements
lib::Pt p{1};
show!(p);                    // expected-error {{there is no macro 'show!'}}
lib::show!(p);               // OK: qualified name
{
using lib::show;
int show = 0;                // does not get in the way
show!(p);                    // OK
}

std::string s;
auto a = s.len!();           // expected-error {{there is no macro 'len!'}}
auto b = s.lib::len!();      // OK: qualified name
using lib::len;
auto c = s.len!();           // OK now
static_assert(std::is_same_v<decltype(b), std::size_t>);
static_assert(std::is_same_v<decltype(c), std::size_t>);
}

// Added: the same calls with their values, in a function and at namespace scope.
constexpr int check() {
  lib::Pt p{1};
  int r = lib::show!(p);
  using lib::show;
  int show = 0;
  r += 10 * show!(p);
  return r + show;
}
static_assert(check() == 11);
namespace at_namespace_scope {
constexpr lib::Pt p{1};
constexpr int r1 = lib::show!(p);
using lib::show;
int show = 0;
constexpr int r2 = show!(p);
static_assert(r1 == 1 && r2 == 1);
}
