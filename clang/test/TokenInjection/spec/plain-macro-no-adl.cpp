// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
//
// Spec 3.10 (user 2026-12-14): a macro declared without '!' stays exclusive in
// its own scope only. A function of the same name in another namespace does
// not count, even where argument-dependent lookup would find it: the
// identifier that ordinary lookup finds to be the macro is a call of it, and
// no argument-dependent lookup is done for it, also in a template.
#include <meta>
using seq = std::meta::token_sequence;

namespace other {
struct A {};
constexpr int BAR(A) { return 1; }
}
consteval seq seven(seq, seq) { return ^^{ 7 }; }
consteval BAR(...) = seven;     // OK: other::BAR is in another namespace

static_assert(BAR(other::A{}) == 7);
template <class T> constexpr int use(T t) { return BAR(t); }
static_assert(use(other::A{}) == 7);
