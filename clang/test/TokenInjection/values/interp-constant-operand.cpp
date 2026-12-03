// An interpolation takes the constant value of its operand: naming a constexpr
// local of an enclosing function there is not an odr-use, so a lambda or a
// consteval block need not capture it (FIX-INTERP-ODR-CAPTURE; as GCC).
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

// Still an odr-use: the arguments of \id(...) are ordinary arguments of
// std::meta::id (as in GCC).
void id_arguments() {
  constexpr std::string_view sv = "v"; // expected-note {{declared here}}
  consteval { auto q = ^^{ \id(sv, 1) }; } // expected-error {{cannot capture variable 'sv' in consteval block}} \
                                           // expected-note {{consteval block begins here}}
}
