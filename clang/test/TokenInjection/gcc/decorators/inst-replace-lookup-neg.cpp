// Converted from gcc/testsuite/g++.dg/decorators/inst-replace-lookup-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Replace at instantiation: names declared after the class template are
// not found when written as plain identifiers in the tokens.

#include <meta>

using namespace std::meta;

namespace lib::detail { }

consteval decorator_result per_arg(info);
consteval decorator_result hooked(info) { return on_instantiation(^^per_arg); }

@hooked template <class T> struct Box { T v; };

namespace lib::detail {
  int helper (int x) { return x * 10; }
  struct Type { int k = 4; };
  constexpr int var = 6;
  template <class U> U twice (U u) { return u + u; }
}
int plain (int x) { return x; }

consteval decorator_result per_arg(info spec) {
  return replace(^^{
    struct Box {
      int f = lib::detail::helper (1);	// expected-error-re {{is not a member of {{.}}lib::detail{{.}}}}
      lib::detail::Type t;		// expected-error-re {{in namespace {{.}}lib::detail{{.}} does not name a type}}
      int v = lib::detail::var;		// expected-error-re {{is not a member of {{.}}lib::detail{{.}}}}
      int w = lib::detail::twice (3);	// expected-error-re {{is not a member of {{.}}lib::detail{{.}}}}
      int p = plain (1);		// expected-error {{was not declared}}
    };
  });
}

Box<int> b;

// add_members from an on_instantiation metafunction: the same rule.
consteval decorator_result add_late(info);
consteval decorator_result hooked2(info) { return on_instantiation(^^add_late); }
@hooked2 template <class T> struct Add { T v; };
int added_later (int x) { return x; }
consteval decorator_result add_late(info) {
  return add_members(^^{
    int a = added_later (1);			// expected-error {{was not declared}}
    int b = \(^^added_later) (2);
  });
}
Add<int> add;

// dg2lit: was { dg-prune-output "in token sequence injected here" }
// dg2lit: was { dg-prune-output "required from here" }
