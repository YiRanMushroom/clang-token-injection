// Spec 3.4a (MACRO-11, review B7; both modes): an operator macro is chosen
// after its expression was read; in its implementation current_input() is
// at the end (token_at gives nothing), queue_resume_at may be given that
// place only, and the input cannot be read past it.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;
struct W { int v; };
consteval seq add_peek(seq, seq) {
  return token_at(current_input()).is_empty() ? ^^{ 1 } : ^^{ 2 };
}
consteval operator+(W, W) = add_peek;
static_assert(W{} + W{} == 1);
template <class T> constexpr int twice(T x) { return x + x; }
static_assert(twice(W{}) == 1);
consteval seq resume_here(seq, seq) {
  queue_resume_at(current_input());
  return ^^{ 5 };
}
consteval operator*(W, W) = resume_here;
static_assert(W{} * W{} + 1 == 6);
consteval seq skip_past(seq, seq) {
  queue_resume_at(next_input(current_input())); // expected-note {{in call to 'next_input(<input place>)'}}
  return ^^{ 5 };
}
consteval operator-(W, W) = skip_past;
int d = W{} - W{}; // expected-error {{expansion of macro 'operator-' is not a constant expression}}
                   // expected-note@-1 {{in call to 'skip_past(}}
// expected-note@*:* {{the place is at the end of the input}}
