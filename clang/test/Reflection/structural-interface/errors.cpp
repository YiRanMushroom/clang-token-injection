// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter \
// RUN:   -fsyntax-only -Xclang -verify %s

// structural_interface (recon/spec/behavior.md chapter 16): the errors.

#include <meta>
#include <span>
#include <string>
#include <string_view>

// The two functions must agree: checked for each argument.
class Odd {
  int v_;
public:
  constexpr Odd(int v) : v_(v) {}
  constexpr int v() const { return v_; }
};
template <>
struct std::meta::structural_interface<Odd> {
  static constexpr int to_structural(const Odd &o) { return o.v(); }
  static constexpr Odd from_structural(int r)      { return Odd(r + 1); }
};
template <Odd O> struct X {}; // expected-note 2{{template parameter is declared here}}
X<Odd(1)> x;      // expected-error {{for a template argument of type 'Odd', to_structural(from_structural(1)) is 2, not 1}}
X<Odd(5)> x5;     // expected-error {{to_structural(from_structural(5)) is 6, not 5}}
constexpr auto r = std::meta::reflect_constant(Odd(1)); // expected-error {{must be initialized by a constant expression}} \
  // expected-note {{in call to 'reflect_constant<Odd>({1})'}}
// expected-note@*:* {{uncaught exception of type 'std::meta::exception': 'for a value of type 'Odd', to_structural(from_structural(1)) is 2, not 1'}}
// expected-note@*:* {{in call to '__throw_meta_exception(}}

// The object is a constant object: no memory allocated at compile time.
template <>
struct std::meta::structural_interface<std::string> {
  static constexpr std::string_view to_structural(const std::string &s) { return s; }
  static constexpr std::string      from_structural(std::string_view r) { return std::string(r); }
};
template <std::string S> struct G {}; // expected-note 2 {{template parameter is declared here}}
// Whatever the value (a short string fits the small buffer): the parameter
// object exists at run time.
G<"hi"> g;        // expected-error {{'std::basic_string<char>' cannot be a template argument: the template parameter object exists at run time and may own memory allocated at compile time ('std::basic_string<char>' is or contains a 'std::basic_string' or 'std::vector')}}
G<"a string longer than the small buffer"> g2; // expected-error {{'std::basic_string<char>' cannot be a template argument: the template parameter object exists at run time and may own memory allocated at compile time ('std::basic_string<char>' is or contains a 'std::basic_string' or 'std::vector')}}
struct HasString { std::string s; };   // structural by the rule through std::string's interface
template <HasString H> struct HS {};   // expected-note {{template parameter is declared here}}
HS<HasString{"x"}> hs;  // expected-error {{'std::basic_string<char>' cannot be a template argument: the template parameter object exists at run time and may own memory allocated at compile time ('std::basic_string<char>' is or contains a 'std::basic_string' or 'std::vector')}}

// A specialization without both functions, or whose functions do not fit:
// an error where the type is first used as a template argument.
class NoFrom { int v_ = 0; }; // expected-note {{'NoFrom' is not a structural type because it has a non-static data member that is not public}}
template <> struct std::meta::structural_interface<NoFrom> {
  static constexpr int to_structural(const NoFrom &) { return 0; }
};
template <NoFrom N> struct A {}; // expected-error {{'std::meta::structural_interface<NoFrom>' has no static function 'from_structural' that can be called with a value of type 'int'}} \
  // expected-error {{type 'NoFrom' of non-type template parameter is not a structural type}}

class WrongFrom { int v_ = 0; }; // expected-note {{'WrongFrom' is not a structural type because}}
template <> struct std::meta::structural_interface<WrongFrom> {
  static constexpr int to_structural(const WrongFrom &) { return 0; }
  static constexpr int from_structural(int r) { return r; }
};
template <WrongFrom W> struct B {}; // expected-error {{'std::meta::structural_interface<WrongFrom>' has a 'from_structural' that returns 'int', not 'WrongFrom'}} \
  // expected-error {{type 'WrongFrom' of non-type template parameter is not a structural type}}

class NoTo { int v_ = 0; }; // expected-note {{'NoTo' is not a structural type because}}
template <> struct std::meta::structural_interface<NoTo> {};
template <NoTo N> struct C {}; // expected-error {{'std::meta::structural_interface<NoTo>' has no static function 'to_structural' that can be called with a value of type 'NoTo'}} \
  // expected-error {{type 'NoTo' of non-type template parameter is not a structural type}}

// R must be structural.
class NotStructuralR { int v_ = 0; };
class BadR { int v_ = 0; };
template <> struct std::meta::structural_interface<BadR> {
  static constexpr NotStructuralR to_structural(const BadR &) { return {}; }
  static constexpr BadR from_structural(NotStructuralR) { return {}; }
};
static_assert(!std::meta::is_structural_type(^^BadR));

// span<T> with a non-const T: no specialization.
template <std::span<int> S> struct D {}; // expected-error {{type 'std::span<int>' of non-type template parameter is not a structural type}}
// expected-note@*:* {{'std::span<int>' is not a structural type because it has a non-static data member that is not public}}

// An exception from display is an error where the argument is formed.
class Loud {
  int v_;
public:
  constexpr Loud(int v) : v_(v) {}
  constexpr int v() const { return v_; }
};
template <> struct std::meta::structural_interface<Loud> {
  static constexpr int to_structural(const Loud &l) { return l.v(); }
  static constexpr Loud from_structural(int r) { return Loud(r); }
  static consteval std::string display(const Loud &l) {
    if (l.v() < 0)
      throw 0; // expected-note {{uncaught exception of type 'int': '0'}}
    return "loud";
  }
};
template <Loud L> struct E {}; // expected-note {{template parameter is declared here}}
E<Loud(1)> e1;
E<Loud(-1)> e2; // expected-error {{a call of 'std::meta::structural_interface' for this template argument is not a constant expression}} \
                // expected-note {{in call to 'display(}}
