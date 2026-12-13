// recon/spec/behavior.md 12.4, example 2: a specialization of a variable template is replaced when it is first formed.

// REQUIRES: cxx-stdlib-run
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators %s -o %t
// RUN: %t

// expected-no-diagnostics
#include <meta>
#include <type_traits>
using namespace std::meta;

consteval decorator_result rv(info v) { return replace(^^{ long \(id(identifier_of(template_of(v)))) = 7; }); }
template <class T> @rv T var = T();

decltype(var<int>) a = 0;            // long: rv ran when var<int> was formed
int x = var<int>;                    // 7

static_assert(std::is_same_v<decltype(a), long>);
static_assert(std::is_same_v<decltype(var<int>), long>);

int main() { return x == 7 && var<int> == 7 ? 0 : 1; }
