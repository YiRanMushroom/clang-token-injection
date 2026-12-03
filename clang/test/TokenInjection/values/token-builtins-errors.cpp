// Errors of the token sequence builtins (T1-OPS): bad pieces for id, str_lit
// and tokenize and values that cannot become tokens are notes of a failed
// evaluation; malformed builtin calls are errors.
//
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-new-constant-interpreter -fsyntax-only -verify -verify-ignore-unexpected=note %s

#include <meta>

using namespace std::meta;

constexpr auto a = id(1, "x");      // expected-error 2 {{}} expected-note@*:* {{the first argument must be a string}}
constexpr auto b = id("a b");       // expected-error 2 {{}} expected-note@*:* {{'a b' is not a valid identifier}}
constexpr auto c = id("int");       // expected-error 2 {{}} expected-note@*:* {{'int' is not a valid identifier}}
constexpr auto d = id();            // expected-error 2 {{}} expected-note@*:* {{'' is not a valid identifier}}
constexpr auto e = id("1x");        // expected-error 2 {{}} expected-note@*:* {{'1x' is not a valid identifier}}
constexpr auto f = id("x", -1);     // expected-error 2 {{}} expected-note@*:* {{'x-1' is not a valid identifier}}
constexpr auto g = id("and");       // expected-error 2 {{}} expected-note@*:* {{'and' is not a valid identifier}}
constexpr auto h = id("x", ^^int);  // expected-error 2 {{}} expected-note@*:* {{arguments must be strings or integers}}
constexpr auto i = str_lit(nullptr);   // expected-error 2 {{}} expected-note@*:* {{cannot become a token}}
constexpr auto j = str_lit(L"wide");   // expected-error 2 {{}} expected-note@*:* {{only ordinary and UTF-8 strings}}
constexpr auto k = tokenize("a # b");  // expected-error 2 {{}} expected-note@*:* {{cannot tokenize 'a # b': stray '#' in program}}
constexpr auto l = tokenize("\"open"); // expected-error 2 {{}} expected-note@*:* {{stray '"' in program}}

struct S { int x; };
constexpr auto m = __interp(S{1});     // expected-error 2 {{}} expected-note@*:* {{'S' cannot become a token}}
constexpr auto n = __interp(nullptr);  // expected-error 2 {{}} expected-note@*:* {{cannot become a token}}

consteval void calls() {
  (void)__builtin_ti_token_seq(99);        // expected-error {{operation 99 does not exist}}
  (void)__builtin_ti_token_query(0);       // expected-error {{operation 0 takes 1 argument after the operation}}
  (void)__builtin_ti_token_seq(2, 1, 2);   // expected-error {{argument 2 of type 'int' is not a token sequence}}
  (void)__builtin_ti_token_seq(5, 1);      // expected-error {{argument 2 of type 'int' is not a std::meta::info}}
  int op = 1;
  (void)__builtin_ti_token_seq(op);        // expected-error {{must be a constant integer}}
}
