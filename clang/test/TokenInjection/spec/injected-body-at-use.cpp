// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note -include body.h use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -x c++-header body.h -o body.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note -include-pch body.pch use.cpp

// Archive spec behavior-restrictive.md 3a.1 and 2.4 (by default): the bodies
// of the member functions injected into a class template specialization are
// read when the function is used, as those of a class template's members.
// D<int> is complete in the header; its members are used in the file, also
// after a PCH.

//--- body.h
#pragma once
#include <meta>
using namespace std::meta;
template <class T> struct D {
  consteval {
    queue_injection(^^{
      int unused() { return T::nope; }
      int used() { return T::nope; }
      constexpr int twice(int v) { return v * 2; }
      auto deduced() { return T(3); }
      int fact(int n) { return n <= 1 ? 1 : n * fact(n - 1); }
      int even(int n) { return n == 0 ? 1 : odd(n - 1); }
      int odd(int n) { return n == 0 ? 0 : even(n - 1); }
    });
  }
};
inline int complete = sizeof(D<int>);
template <class T> struct V {
  consteval {
    queue_injection(^^{ virtual int f() { return T::nope; } });
  }
};
inline int vcomplete = sizeof(V<int>);

//--- use.cpp
static_assert(D<int>{}.twice(4) == 8);
int a = D<int>{}.deduced() + D<int>{}.fact(4) + D<int>{}.even(4);
// A body is read at the site of the injection.
int b = D<int>{}.used(); // expected-error@body.h:5 {{type 'int' cannot be used prior to '::' because it has no members}}
V<int> v;                // expected-error@body.h:19 {{type 'int' cannot be used prior to '::' because it has no members}}
