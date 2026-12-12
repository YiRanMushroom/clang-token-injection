// recon/spec/behavior.md 2.9, example 1: current_input and the functions on places are declared in <meta>.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;
using seq = token_sequence;

// namespace std::meta {
//   consteval info current_input();                 // the place right after this block or macro call
//   consteval token token_at(info place);           // the token there; at the end, an empty token (is_empty())
//   consteval info next_input(info place);          // the place after that token
//   consteval info skip_group(info place);          // at an opening bracket: the place after its closing one
//   consteval token_sequence tokens_between(info from, info to);   // the tokens of [from, to)
//   consteval void queue_resume_at(info place);     // the compiler skips [current_input(), place)
// }
consteval {
  info here = std::meta::current_input();
  token t = std::meta::token_at(here);
  if (!t.is("(")) throw 1;
  info after = std::meta::skip_group(here);
  if (!std::meta::token_at(after).is("int")) throw 2;
  info next = std::meta::next_input(after);
  if (!std::meta::token_at(next).is("kept")) throw 3;
  token_sequence group = std::meta::tokens_between(here, after);
  if (group != ^^{ (skipped tokens) }) throw 4;
  std::meta::queue_resume_at(after);
}
(skipped tokens) int kept = 1;
int *use_kept = &kept;
