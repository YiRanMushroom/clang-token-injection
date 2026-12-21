// recon/spec/behavior.md 2.4, example 1: a block in a class template runs at each instantiation, never at the definition.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;
using seq = token_sequence;

template <class T>
struct Box {
  consteval { queue_injection(^^{ T value; }); }   // T may be used by name
};
Box<int> b;                    // Box<int> has a member `int value;`

template <class T>
struct Never {
  consteval { queue_injection(^^{ this is not C++ }); }
};                             // OK as long as Never is not instantiated

static_assert(__is_same(decltype(b.value), int));
static_assert(__is_same(decltype(Box<long>::value), long));
Never<int> *never_instantiated;
