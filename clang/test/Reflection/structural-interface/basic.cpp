// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter \
// RUN:   -fsyntax-only -Xclang -verify %s

// Template arguments of types that are not structural: structural_interface
// (recon/spec/behavior.md chapter 16). The examples of the chapter.

// expected-no-diagnostics

#include <meta>
#include <numeric>
#include <span>
#include <string_view>
#include <tuple>
#include <type_traits>

class Celsius {
  int tenths_;                                           // private: Celsius is not structural
public:
  constexpr explicit Celsius(int t) : tenths_(t) {}
  constexpr int tenths() const { return tenths_; }
};

template <>
struct std::meta::structural_interface<Celsius> {
  static constexpr int     to_structural(const Celsius &c) { return c.tenths(); }
  static constexpr Celsius from_structural(int r)          { return Celsius(r); }
};

template <Celsius C> struct Thermostat {
  static constexpr int t = C.tenths();
};

static_assert(Thermostat<Celsius(215)>::t == 215);
static_assert(std::is_same_v<Thermostat<Celsius(215)>, Thermostat<Celsius(200 + 15)>>);
static_assert(!std::is_same_v<Thermostat<Celsius(215)>, Thermostat<Celsius(216)>>);

// What is structural now.
static_assert(std::meta::is_structural_type(^^Celsius));
static_assert(__builtin_is_structural(Celsius));
struct Reading { Celsius low, high; int room; };
static_assert(std::meta::is_structural_type(^^Reading));
template <Reading R> struct Report { static constexpr int span = R.high.tenths() - R.low.tenths(); };
static_assert(Report<Reading{Celsius(180), Celsius(215), 3}>::span == 35);

class NoInterface { int v_ = 0; };
static_assert(!std::meta::is_structural_type(^^NoInterface));
struct HasNoInterface { NoInterface n; };
static_assert(!std::meta::is_structural_type(^^HasNoInterface));

// reflect_constant and a deduced auto.
template <auto V> struct Holder { static constexpr int t = V.tenths(); };
static_assert(Holder<Celsius(5)>::t == 5);
static_assert(extract<Celsius>(std::meta::reflect_constant(Celsius(7))).tenths() == 7);
static_assert(std::meta::reflect_constant(Celsius(7)) == std::meta::reflect_constant(Celsius(7)));
static_assert(std::meta::template_arguments_of(^^Thermostat<Celsius(3)>)[0] ==
              std::meta::reflect_constant(Celsius(3)));

// Several values, one argument.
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
    return {f.num() / g, f.den() / g};                    // lowest terms
  }
  static constexpr Frac from_structural(FracRep r) { return Frac(r.n, r.d); }
};

template <Frac F> struct Scale { static constexpr int num = F.num(); };

static_assert(std::is_same_v<Scale<Frac(2, 4)>, Scale<Frac(1, 2)>>);
static_assert(Scale<Frac(2, 4)>::num == 1);               // F is Frac(1, 2)

// R structural by its interface in turn.
class Kelvin {
  Celsius c_;
public:
  constexpr explicit Kelvin(Celsius c) : c_(c) {}
  constexpr Celsius celsius() const { return c_; }
};
template <>
struct std::meta::structural_interface<Kelvin> {
  static constexpr Celsius to_structural(const Kelvin &k) { return k.celsius(); }
  static constexpr Kelvin from_structural(Celsius c) { return Kelvin(c); }
};
template <Kelvin K> struct Cold { static constexpr int t = K.celsius().tenths(); };
static_assert(Cold<Kelvin(Celsius(-2731))>::t == -2731);

// Inside a template, the parameter object goes on as an argument.
template <Celsius C> struct Outer { using In = Thermostat<C>; };
static_assert(std::is_same_v<Outer<Celsius(9)>::In, Thermostat<Celsius(9)>>);

// The library: string_view and span by contents, tuple, access_context.
template <std::string_view S> struct Name {
  static constexpr std::size_t len = S.size();
};

static_assert(Name<"abc">::len == 3);                      // OK: a string literal may be the argument
static_assert(std::is_same_v<Name<"abc">, Name<std::string_view("abcd", 3)>>);   // same contents
static_assert(!std::is_same_v<Name<"abc">, Name<"abd">>);
static_assert(Name<"">::len == 0);

template <std::string_view S> constexpr const char *data_of = S.data();
static_assert(data_of<"abc"> == data_of<std::string_view("xabc").substr(1)>);
static_assert(std::is_string_literal(data_of<"abc">) == false);

constexpr int a3[] = {1, 2, 3};
template <std::span<const int> S> struct Sum { static constexpr int v = S[0] + S[1] + S[2]; };
static_assert(Sum<a3>::v == 6);                            // OK
constexpr int b3[] = {1, 2, 3};
static_assert(std::is_same_v<Sum<a3>, Sum<b3>>);
template <std::span<const int, 2> S> struct Two { static constexpr int v = S[1]; };
static_assert(Two<std::span<const int, 2>(a3, 2)>::v == 2);

template <std::tuple<int, std::string_view> T> struct Field {};
using namespace std::literals;
static_assert(std::is_same_v<Field<std::tuple(1, "x"sv)>, Field<std::tuple(1, std::string_view("xy", 1))>>);
static_assert(!std::is_same_v<Field<std::tuple(1, "x"sv)>, Field<std::tuple(2, "x"sv)>>);

template <std::meta::access_context A> struct Acc {
  static constexpr bool unchecked = A.scope() == std::meta::info();
};
static_assert(!Acc<std::meta::access_context::unprivileged()>::unchecked);
static_assert(Acc<std::meta::access_context::unchecked()>::unchecked);

static_assert(std::meta::is_structural_type(^^std::string_view));
static_assert(std::meta::is_structural_type(^^std::span<const int>));
static_assert(!std::meta::is_structural_type(^^std::span<int>));
static_assert(std::meta::is_structural_type(^^std::tuple<int, std::string_view>));
static_assert(std::meta::is_structural_type(^^std::meta::access_context));

// A span of views: the elements go by contents too.
template <std::span<const std::string_view> S> struct Words { static constexpr auto n = S.size(); };
constexpr std::string_view ws[] = {"a", "bc"};
static_assert(Words<ws>::n == 2);

// Annotations hold values formed as template arguments.
[[=Celsius(42), =std::string_view("tag")]] int annotated;
static_assert(extract<Celsius>(std::meta::annotations_of(^^annotated)[0]).tenths() == 42);
static_assert(extract<std::string_view>(std::meta::annotations_of(^^annotated)[1]) == "tag");

// A type structural by the standard rule never uses an interface of its own.
struct Pub { int v; };
template <> struct std::meta::structural_interface<Pub> {
  static constexpr int to_structural(const Pub &) { return 0; }
  static constexpr Pub from_structural(int) { return {0}; }
};
template <Pub P> struct UsesPub { static constexpr int v = P.v; };
static_assert(UsesPub<Pub{3}>::v == 3);
