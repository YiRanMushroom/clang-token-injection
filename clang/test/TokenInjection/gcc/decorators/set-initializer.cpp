// Converted from gcc/testsuite/g++.dg/decorators/set-initializer.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections %s -o %t
// RUN: %t
// std::meta::set_initializer: a variable's decorators run before its
// initializer is parsed and may replace it (`= e', `{ }', `( )'), remove it
// or add one; constexpr and auto variables (the type of an auto variable is
// not deduced while its decorators run); block scope; a variable template
// decorated before its template-head; default member initializers
// (replaced, added, removed, also a literal one GCC parses early);
// initializer_tokens_of gives what set_initializer takes.

#include <meta>
#include <type_traits>

using info = std::meta::info;
using namespace std::meta;

consteval bool same(token_sequence a, token_sequence b) { return a == b; }

consteval decorator_result doubled(info v) {
  if (!is_open(v)) throw "closed";
  auto old = initializer_tokens_of(v);
  if (old.size() < 2 || old[0] != ^^{ = }[0]) throw "not = e";
  token_sequence e;
  for (std::size_t i = 1; i < old.size(); ++i)
    e += token_sequence{old[i]};
  set_initializer(v, ^^{ = 2 * (\tokens(e)) });
  return keep();
}

consteval decorator_result braced(info v) {
  set_initializer(v, ^^{ { 41 + 1 } });
  return keep();
}

consteval decorator_result parens(info v) {
  set_initializer(v, ^^{ (3, 4) });
  return keep();
}

consteval decorator_result none(info v) {
  set_initializer(v, ^^{ });
  return keep();
}

consteval decorator_result as_long(info v) {
  bool threw = false;
  try { (void) type_of(v); } catch (std::meta::exception &) { threw = true; }
  if (!threw) throw "auto deduced too early";
  if (!same(initializer_tokens_of(v), ^^{ = 1 })) throw "tokens";
  set_initializer(v, ^^{ = 5L });
  return keep();
}

struct P { int a, b; constexpr P(int x, int y) : a(x), b(y) { } };

@doubled int n = 10 + 1;
@braced int m = 0;
@parens P p{0, 0};
@none int z = 9;
@braced int added;
@doubled constexpr int c = 21;
static_assert(c == 42);
@as_long auto deduced = 1;
static_assert(std::is_same_v<decltype(deduced), long>);

@braced template <class T>
T var_t = T();

static_assert(same(initializer_tokens_of(^^m), ^^{ { 41 + 1 } }));
static_assert(same(initializer_tokens_of(^^z), ^^{ }));
static_assert(!is_open(^^n));

consteval decorator_result nsdmi(info f) {
  set_initializer(f, ^^{ = 100 });
  return keep();
}

// Each member's own decorator (a class decorator may only add).
consteval decorator_result fix_member(info m) {
  if (!is_open(m)) throw "member closed";
  if (identifier_of(m) == "gone")
    set_initializer(m, ^^{ });
  else if (identifier_of(m) == "fresh")
    set_initializer(m, ^^{ { 8 } });
  return keep();
}

struct S {
  @nsdmi int lit = 1;
  @nsdmi int expr = n + 1;
  @fix_member int gone = 5;
  @fix_member int fresh;
  consteval {
    if (!same(initializer_tokens_of(^^lit), ^^{ = 100 })) throw "lit";
    if (!same(default_initializer_of(^^lit), ^^{ 100 })) throw "lit2";
  }
};

int main() {
  if (n != 22 || m != 42 || p.a != 3 || p.b != 4 || z != 0 || added != 42)
    __builtin_abort();
  if (deduced != 5) __builtin_abort();
  if (var_t<int> != 42) __builtin_abort();
  {
    @doubled int local = 4;
    if (local != 8) __builtin_abort();
  }
  S s;
  if (s.lit != 100 || s.expr != 100 || s.gone == 5 || s.fresh != 8)
    __builtin_abort();
}
