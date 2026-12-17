// Spec 2.7 (MACRO-8, function templates; both modes): is_well_formed in a
// block of a function template checks the tokens after the block in the
// specialization: the locals before the block are seen, the template
// parameters are the arguments.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
#include <meta>
using std::meta::is_well_formed;
using std::meta::queue_injection;
#define PICK(TOKS)                                                           \
  consteval {                                                                \
    if (is_well_formed(^^TOKS))                                              \
      queue_injection(^^{ r = 1; });                                         \
    else                                                                     \
      queue_injection(^^{ r = 2; });                                         \
  }
template <class T> constexpr int local() { int r = 0; PICK({ r = 5; }) return r; }
template <class T> constexpr int param() { int r = 0; PICK({ T y; }) return r; }
template <class T> constexpr int nested() { int r = 0; PICK({ typename T::nope y; }) return r; }
template <class T> constexpr int spliced() { int r = 0; PICK({ \(^^T) y; }) return r; }
template <class T> constexpr int bad() { int r = 0; PICK({ int y = "str"; }) return r; }
struct N { using nope = int; };
static_assert(local<int>() == 1 && param<int>() == 1 && spliced<int>() == 1);
static_assert(nested<N>() == 1 && nested<int>() == 2 && bad<int>() == 2);
