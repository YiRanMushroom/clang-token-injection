// recon/spec/behavior.md 13.2, example 3: on a template a token decorator runs once; before the head it gets the head too, after it not.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval bool has(seq s, seq tok) {
  for (std::size_t i = 0; i < s.size(); ++i)
    if (s.subseq(i, 1) == tok)
      return true;
  return false;
}
// before: checks the tokens it gets for X and for Y, and declares  before_ran_X / before_ran_Y  after the
// entity. Running a second time (for a specialization) would declare that twice.
consteval decorator_result before(seq decl) {
  if (has(decl, ^^{ X })) {
    if (decl != ^^{ template <class T> struct X { }; })
      throw 1;
    return define_outside(^^{ constexpr bool before_ran_X = true; });
  }
  if (decl != ^^{ struct Y { }; })
    throw 2;
  return define_outside(^^{ constexpr bool before_ran_Y = true; });
}

@before template <class T> struct X { };     // decl = `template <class T> struct X { };`
template <class T> @before struct Y { };     // decl = `struct Y { };`

// once, when the template declaration is read: there are no specializations yet
static_assert(before_ran_X && before_ran_Y);
X<int> xi; X<char> xc;
Y<int> yi; Y<char> yc;
