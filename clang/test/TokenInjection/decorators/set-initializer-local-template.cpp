// Spec 10.5 (DECO-2): set_initializer on a local variable of a function
// template, run for each specialization: the variable is emitted with the
// function (code generation asserted "Cannot emit local var decl as global").
// Both modes.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -c -o /dev/null -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-macro-support -c -o /dev/null -Xclang -verify %s
// expected-no-diagnostics
#include <meta>
using namespace std::meta;
consteval decorator_result si(info v) { set_initializer(v, ^^{ = 42 }); return keep(); }
template <class T> int f() { @si int i = 0; return i; }
template <class T> constexpr T g() { @si T j = 0; return j; }
static_assert(g<long>() == 42);
template <class T> int s() { @si static int k = 0; return k; }
int main() { return f<int>() + s<char>() == 84 ? 0 : 1; }
