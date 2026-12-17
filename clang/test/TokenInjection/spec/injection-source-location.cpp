// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

// End of spec chapter 2: std::source_location::current() written in injected
// tokens is a valid call that gives a value; which location is unspecified.
#include <meta>
#include <source_location>
using namespace std::meta;

consteval {
  queue_injection(^^{ constexpr auto sl = std::source_location::current(); constexpr unsigned ln = sl.line(); });
}
static_assert(ln == sl.line());
struct S {
  consteval {
    queue_injection(^^{ unsigned f(std::source_location l = std::source_location::current()) { return l.line(); } });
  }
};
unsigned u = S{}.f();
template <class T> struct ST {
  consteval { queue_injection(^^{ static constexpr unsigned l = std::source_location::current().line(); }); }
};
unsigned l2 = ST<int>::l;
consteval std::meta::token_sequence here() { return ^^{ std::source_location::current().column() }; }
consteval decorator_result loc(info) { return define_outside(^^{ constexpr auto from_decorator = std::source_location::current(); }); }
@loc struct D { };
constexpr const char *file = from_decorator.file_name();
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
