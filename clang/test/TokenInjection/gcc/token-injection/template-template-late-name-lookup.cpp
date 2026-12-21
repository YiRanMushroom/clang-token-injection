// Converted from gcc/testsuite/g++.dg/token-injection/template-template-late-name-lookup.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// With -fexperimental-macro-support a consteval block of a class template
// that depends on a template parameter runs for each specialization, and the
// member list is read after it: the members it injects are found, also when
// the code that names them is injected too. (By default such a block is an
// error: block-at-definition.cpp.)

#include <meta>
consteval void inject_helpers(std::meta::info t) {
  queue_injection(^^{ static constexpr int helper() { return \(std::meta::reflect_constant(static_cast<int>(size_of(t)))); } });
  queue_injection(^^{ template <class U> static constexpr int vt = sizeof(U) + helper(); });
}

// The code that names the injected members is injected as well.
consteval void inject_user() {
  queue_injection(^^{ constexpr int use() const { return helper() + vt<char>; } });
}

template <class T>
struct Late {
  consteval { inject_helpers(^^T); }
  consteval { inject_user(); }
};

static_assert(Late<char>().use() == 1 + 2);
static_assert(Late<int>().use() == sizeof(int) + 1 + sizeof(int));

// Written directly.
template <class T>
struct Direct {
  consteval { inject_helpers(^^T); }

  constexpr int a() const { return helper(); }
  constexpr int b() const { return vt<char>; }
};
static_assert(Direct<int>().a() == sizeof(int) && Direct<int>().b() == 1 + sizeof(int));
// expected-no-diagnostics
