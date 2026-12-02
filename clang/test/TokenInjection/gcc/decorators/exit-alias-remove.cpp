// Converted from gcc/testsuite/g++.dg/decorators/exit-alias-remove.C by dg2lit.py
// REQUIRES: token-injection-run
// RUN: %clangxx -std=c++26 -freflection -ftoken-injection -fmetaclass %s -o %t
// RUN: %t
// @m using T = ...; at namespace scope: the alias's own decorators may
// remove it at its first declaration and declare another alias of the same
// name with define_outside (ported from the prototype model, where the
// decorator re-emitted the alias).

#include <meta>
#include <type_traits>

using namespace std::meta;

// The decorator sees what the alias stands for.
consteval decorator_result widen(info a) {
  if (dealias(a) != ^^int)
    return keep();
  remove(a);
  return define_outside(^^{ using \id(identifier_of(a)) = long; });
}
@widen using Count = int;
@widen using Ratio = double;
static_assert(std::is_same_v<Count, long> and std::is_same_v<Ratio, double>);

namespace ns { @widen using Inner = int; }
static_assert(std::is_same_v<ns::Inner, long>);

int main() { Count c = 1L << 40; if (c >> 40 != 1) __builtin_abort(); }
