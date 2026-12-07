// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fsyntax-only -Xclang -verify %t/use.cpp -include %t/defs.h
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter \
// RUN:   -fsyntax-only -Xclang -verify %t/use.cpp -include %t/defs.h
//
// The same from a PCH and from a module: what the arguments formed there stand
// for is kept for printing.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -x c++-header %t/defs.h -o %t/defs.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -include-pch %t/defs.pch -fsyntax-only \
// RUN:   -Xclang -verify %t/use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection --precompile %t/M.cppm -o %t/M.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fmodule-file=M=%t/M.pcm -fsyntax-only \
// RUN:   -Xclang -verify %t/use-module.cpp

// How an argument of a type structural by its structural_interface is printed
// (recon/spec/behavior.md chapter 16): by the display of the specialization,
// else as "T-R{r}"; members the same way, nested.

//--- defs.h
#include <meta>
#include <numeric>
#include <span>
#include <string>
#include <string_view>
#include <tuple>

class Celsius {
  int tenths_;
public:
  constexpr explicit Celsius(int t) : tenths_(t) {}
  constexpr int tenths() const { return tenths_; }
};
template <>
struct std::meta::structural_interface<Celsius> {
  static constexpr int     to_structural(const Celsius &c) { return c.tenths(); }
  static constexpr Celsius from_structural(int r)          { return Celsius(r); }
};
template <Celsius C> struct Thermostat {};
struct Reading { Celsius low, high; int room; };
template <Reading R> struct Report {};

class Frac {
  int n_, d_;
public:
  constexpr Frac(int n, int d) : n_(n), d_(d) {}
  constexpr int num() const { return n_; }
  constexpr int den() const { return d_; }
};
struct FracRep { int n, d; };
template <>
struct std::meta::structural_interface<Frac> {
  static constexpr FracRep to_structural(const Frac &f) {
    int g = std::gcd(f.num(), f.den());
    return {f.num() / g, f.den() / g};
  }
  static constexpr Frac from_structural(FracRep r) { return Frac(r.n, r.d); }
};
template <Frac F> struct Scale {};

class Shown {
  int tenths_;
public:
  constexpr explicit Shown(int t) : tenths_(t) {}
  constexpr int tenths() const { return tenths_; }
};
template <>
struct std::meta::structural_interface<Shown> {
  static constexpr int   to_structural(const Shown &c) { return c.tenths(); }
  static constexpr Shown from_structural(int r)        { return Shown(r); }
  static consteval std::string display(const Shown &c) {
    return std::to_string(c.tenths() / 10) + "." + std::to_string(c.tenths() % 10) + "C";
  }
};
template <Shown C> struct Dial {};

template <std::string_view S> struct Name {};
template <std::span<const int> S> struct Sum {};
template <std::tuple<int, std::string_view> T> struct Field {};
template <std::meta::access_context A> struct Acc {};
constexpr int a3[] = {1, 2, 3};

// Formed here, printed in use.cpp.
using T1 = Thermostat<Celsius(215)>;
using T2 = Report<Reading{Celsius(180), Celsius(215), 3}>;
using T3 = Scale<Frac(2, 4)>;
using T4 = Dial<Shown(215)>;
using T5 = Name<"abc">;
using T6 = Sum<a3>;
using T7 = Field<std::tuple(1, std::string_view("x"))>;
using T8 = Acc<std::meta::access_context::unprivileged()>;
template <class T> constexpr std::string_view name_of() { return __PRETTY_FUNCTION__; }
inline constexpr std::string_view n1 = name_of<T1>(), n2 = name_of<T2>(), n3 = name_of<T3>(),
                           n4 = name_of<T4>(), n5 = name_of<T5>(), n6 = name_of<T6>(),
                           n7 = name_of<T7>(), n8 = name_of<T8>();

//--- M.cppm
module;
#include "defs.h"
export module M;
export using ::T1, ::T2, ::T3, ::T4, ::T5, ::T6, ::T7, ::T8, ::n1, ::n2, ::n3, ::n4, ::n5,
    ::n6, ::n7, ::n8, ::Celsius, ::Thermostat;

//--- checks.h
template <auto S> struct Show; // expected-note 0+{{template is declared here}}
Show<n1> s1; // expected-error {{'Show<"std::string_view name_of() [T = Thermostat<Celsius-int{215}>]">'}}
Show<n2> s2; // expected-error {{'Show<"std::string_view name_of() [T = Report<Reading{Celsius-int{180}, Celsius-int{215}, 3}>]">'}}
Show<n3> s3; // expected-error {{'Show<"std::string_view name_of() [T = Scale<Frac-FracRep{1, 2}>]">'}}
Show<n4> s4; // expected-error {{'Show<"std::string_view name_of() [T = Dial<21.5C>]">'}}
Show<n5> s5; // expected-error {{'Show<"std::string_view name_of() [T = Name<\"abc\">]">'}}
Show<n6> s6; // expected-error {{'Show<"std::string_view name_of() [T = Sum<{1, 2, 3}>]">'}}
Show<n7> s7; // expected-error {{'Show<"std::string_view name_of() [T = Field<{1, \"x\"}>]">'}}
Show<n8> s8; // expected-error {{'Show<"std::string_view name_of() [T = Acc<access_context{(global-namespace)}>]">'}}
// Diagnostics print the canonical type.
T1::nope e1; // expected-error {{no type named 'nope' in 'Thermostat<Celsius-int{215}>'}}
T4::nope e4; // expected-error {{no type named 'nope' in 'Dial<21.5C>'}}

//--- use.cpp
#include "checks.h"
constexpr auto d1 = std::meta::display_string_of(std::meta::template_arguments_of(dealias(^^T1))[0]);
static_assert(d1 == "Celsius-int{215}");
constexpr auto d4 = std::meta::display_string_of(std::meta::template_arguments_of(dealias(^^T4))[0]);
static_assert(d4 == "21.5C");
// A type named as written keeps its argument as written (as X<1 + 1>).
static_assert(std::meta::display_string_of(^^Dial<Shown(215)>) == "Dial<Shown(215)>");

//--- use-module.cpp
// Without <meta>: the interfaces go with the types.
import M;
#include "checks.h"
