// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify %s
// expected-no-diagnostics

// Spec 1.2: token_sequence from one token, with no header included (and so
// no std::initializer_list): {t} in copy-list-initialization, as {t1, t2};
// still no implicit conversion from a token.
using namespace std::meta;
consteval int f() {
  token t = ^^{ a }[0];
  token u = ^^{ b }[0];
  token_sequence s = {t};
  token_sequence s2 = {t, u};
  token_sequence s3{t};
  token_sequence s4(t);
  return s.size() + s2.size() + s3.size() + s4.size();
}
static_assert(f() == 5);
static_assert(!__is_convertible(token, token_sequence));
static_assert(__is_constructible(token_sequence, token));
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -verify %s
