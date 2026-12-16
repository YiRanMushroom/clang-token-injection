// Spec 2.6, 3a.2 (MACRO-1): a (consteval { }) block in the body of a generic
// lambda that captures by copy, read when the call operator is instantiated
// (-fexperimental-macro-support): the block is built at the instantiation in
// a function scope of its own (it asserted on the lambda's potential
// captures). Both modes.
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -DOPT -fsyntax-only -verify %s
// expected-no-diagnostics
// (Default mode: a block that needs a template parameter is ill-formed; only
// the blocks that need none are read there.)
#include <meta>
using namespace std::meta;
constexpr int f(int y) { auto l = [y](auto) { return y + (consteval { }) 1; }; return l(1); }
static_assert(f(2) == 3);
constexpr int gl3(int y) { auto l = [=](auto) { return y + (consteval { queue_injection(^^{ 1 }); }); }; return l(1.0); }
static_assert(gl3(1) == 2);
#ifdef OPT
constexpr int gl() { auto l = [](auto x) { return (consteval { queue_injection(^^{ \(reflect_constant((int)size_of(^^decltype(x)))) }); }); }; return l(1.0) * 100 + l('c'); }
static_assert(gl() == 801);
constexpr int gl2(int y) { auto l = [=](auto x) { return y + (consteval { queue_injection(^^{ \(reflect_constant((int)size_of(^^decltype(x)))) }); }); }; return l(1.0); }
static_assert(gl2(1) == 9);
template <class T> struct MB { template <class U> static constexpr int g() { return (consteval { queue_injection(^^{ \(reflect_constant((int)(size_of(^^T) + size_of(^^U)))) }); }); } };
static_assert(MB<int>::g<char>() == 5);
template <class T> struct MC { int y = 1; constexpr int g() const { auto l = [=, this](auto x) { return y + (consteval { queue_injection(^^{ \(reflect_constant((int)size_of(^^decltype(x)))) }); }); }; return l(T{}); } };
static_assert(MC<short>{}.g() == 3);
#endif
