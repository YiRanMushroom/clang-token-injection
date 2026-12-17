// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// REQUIRES: cxx-stdlib

// Spec 3.5 (P3294 89891be): argument-dependent lookup of macros applies only
// to the receiver form and to operator macros; name!(...) uses ordinary
// lookup alone.
#include <meta>
using namespace std::meta;
using seq = token_sequence;

namespace lib {
struct Pt { int x; };
consteval seq show_pt(seq, seq a) { return ^^{ ((\(a)).x) }; }
consteval show!(Pt) = show_pt;
consteval seq len_impl(seq r, seq) { return ^^{ ((\(r)).x + 10) }; }
consteval len!(this const Pt&) = len_impl;
consteval seq plus_impl(seq a, seq b) { return ^^{ ((\(a)).x + (\(b)).x + 100) }; }
consteval operator+(Pt, Pt) = plus_impl;
}

constexpr lib::Pt p{1};
constexpr int a = show!(p);       // expected-error {{there is no macro 'show!'}}
constexpr int b = lib::show!(p);  // qualified
static_assert(b == 1);
constexpr int c = p.len!();       // receiver form: found through lib::Pt
static_assert(c == 11);
constexpr int d = p + p;          // operator: found through lib::Pt
static_assert(d == 102);
namespace user {
using lib::show;
int show = 0;                     // does not get in the way
constexpr int e = show!(p);
static_assert(e == 1);
}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
