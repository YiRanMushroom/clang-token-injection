// recon/spec/behavior.md 16, examples 5 and 6: how an argument of a type that
// is structural by its interface is printed: by the specialization's display,
// else as the type, a '-', the type R and the value r.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fsyntax-only -Xclang -verify -DDISPLAY %s

#include <meta>
#include <string>
#include <string_view>

class Celsius {
  int tenths_;                                           // private: Celsius is not structural
public:
  constexpr explicit Celsius(int t) : tenths_(t) {}
  constexpr int tenths() const { return tenths_; }
};

#ifdef DISPLAY
template <>
struct std::meta::structural_interface<Celsius> {
  static constexpr int     to_structural(const Celsius &c) { return c.tenths(); }
  static constexpr Celsius from_structural(int r)          { return Celsius(r); }
  static consteval std::string display(const Celsius &c) {
    std::string s;                                             // std::to_string is not constexpr
    for (int n = c.tenths() / 10; n; n /= 10) s.insert(s.begin(), char('0' + n % 10));
    return (s.empty() ? "0" : s) + "." + char('0' + c.tenths() % 10) + "C";
  }
};
#else
template <>
struct std::meta::structural_interface<Celsius> {
  static constexpr int     to_structural(const Celsius &c) { return c.tenths(); }
  static constexpr Celsius from_structural(int r)          { return Celsius(r); }
};
#endif

template <Celsius C> struct Thermostat {
  static constexpr int t = C.tenths();
};
struct Reading { Celsius low, high; int room; };
template <Reading R> struct Report { static constexpr int span = R.high.tenths() - R.low.tenths(); };

template <class T> constexpr std::string_view name_of() { return __PRETTY_FUNCTION__; }
using T1 = Thermostat<Celsius(215)>;
using T2 = Report<Reading{Celsius(180), Celsius(215), 3}>;
using T3 = Thermostat<Celsius(5)>;

#ifdef DISPLAY
// Thermostat<Celsius(215)> is printed Thermostat<21.5C>
T1::nope e1;  // expected-error {{no type named 'nope' in 'Thermostat<21.5C>'}}
T3::nope e3;  // expected-error {{no type named 'nope' in 'Thermostat<0.5C>'}}
static_assert(name_of<T1>().ends_with("[T = Thermostat<21.5C>]"));
static_assert(display_string_of(template_arguments_of(dealias(^^T1))[0]) == "21.5C");
static_assert(name_of<T2>().ends_with("[T = Report<Reading{18.0C, 21.5C, 3}>]"));
#else
T1::nope e1;  // expected-error {{no type named 'nope' in 'Thermostat<Celsius-int{215}>'}}
T2::nope e2;  // expected-error {{no type named 'nope' in 'Report<Reading{Celsius-int{180}, Celsius-int{215}, 3}>'}}
static_assert(name_of<T1>().ends_with("[T = Thermostat<Celsius-int{215}>]"));
static_assert(name_of<T2>().ends_with("[T = Report<Reading{Celsius-int{180}, Celsius-int{215}, 3}>]"));
static_assert(display_string_of(template_arguments_of(dealias(^^T1))[0]) == "Celsius-int{215}");
#endif

// A type named as written in the source keeps the argument as written.
static_assert(display_string_of(^^Thermostat<Celsius(215)>) == "Thermostat<Celsius(215)>");
