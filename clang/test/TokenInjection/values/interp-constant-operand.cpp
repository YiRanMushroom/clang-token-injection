// An interpolation takes the constant value of its operand: naming a constexpr
// local of an enclosing function there is not an odr-use, so a lambda or a
// consteval block need not capture it (FIX-INTERP-ODR-CAPTURE; as GCC), also
// in templates (FIX-INTERP-ODR-TEMPLATE).
//
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fcxx-exceptions -Xclang -fexperimental-new-constant-interpreter -fsyntax-only -Xclang -verify %s

#include <meta>
#include <string_view>

using namespace std::meta;

void values() {
  constexpr int n = 3;
  constexpr info i = ^^int;
  constexpr char arr[] = "ab";
  constexpr std::string_view sv = "ab";
  constexpr token_sequence ts = ^^{ a b };
  constexpr auto lit = tokenize(4, "u");
  consteval {
    if (^^{ x \(n) } != ^^{ x \(3) }) throw 0;
    if (^^{ \(i) } != ^^{ \(^^int) }) throw 0;
    if (^^{ \(arr) } != ^^{ "ab" }) throw 0;
    if (^^{ \(sv) } != ^^{ "ab" }) throw 0;
    if (^^{ \(ts) c } != ^^{ a b c }) throw 0;
    if (^^{ $ts } != ^^{ a b }) throw 0;
    if (^^{ \tokens(ts) } != ^^{ a b }) throw 0;
    if (^^{ \(lit) } != tokenize(4, "u")) throw 0;
    if (^^{ \((n)) \(true ? n : n) } != ^^{ \(3) \(3) }) throw 0;
  }
  (void)[] { return ^^{ \(n) \(ts) \(sv) }; };
}

// The same in templates: instantiation rebuilds the __interp calls, and the
// rule lives on their parameters, so it applies again (FIX-INTERP-ODR-TEMPLATE;
// GCC rejects these, recon/clang/gcc-divergences.md).
template <class T> void dependent_type() {
  constexpr T n = 3;
  constexpr auto ts = ^^{ a b };
  consteval {
    if (^^{ \(n) \(ts) } != ^^{ \(3) a b }) throw 0;
    if (^^{ \tokens(ts) } != ^^{ a b }) throw 0;
  }
  (void)[] { return ^^{ \(n) \(ts) }; };
}
template void dependent_type<int>();

template <class T> void non_dependent_operand(T) {
  constexpr int n = 3;
  constexpr std::string_view sv = "ab";
  consteval {
    if (^^{ \(n) \(sv) } != ^^{ \(3) "ab" }) throw 0;
  }
}
template void non_dependent_operand(int);

template <int... Is> void pack_separator() {
  constexpr auto sep = ^^{ + };
  consteval {
    if (^^{ \(Is...; sep) } != ^^{ \(1) + \(2) }) throw 0;
    if (^^{ \(Is...) } != ^^{ \(1), \(2) }) throw 0;
  }
}
template void pack_separator<1, 2>();

// Still an odr-use: the arguments of \id(...) are ordinary arguments of
// std::meta::id (as in GCC).
void id_arguments() {
  constexpr std::string_view sv = "v"; // expected-note {{declared here}}
  consteval { auto q = ^^{ \id(sv, 1) }; } // expected-error {{cannot capture variable 'sv' in consteval block}} \
                                           // expected-note {{consteval block begins here}}
}
