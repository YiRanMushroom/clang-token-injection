// Converted from gcc/testsuite/g++.dg/decorators/exit-template-whole.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t | FileCheck %s
// X2 decorators round 3 exit — a decorator before the template-head runs once on the template itself, while it is open (a class template at the closing brace of its definition): add_members adds members to the template (they may name its parameters); declaration_tokens_of gives the declaration with its template-head. on_finalize from a decorator before the template-head runs once on the real template.

#include <meta>
#include <cstdio>
#include <cstring>

using seq = std::meta::token_sequence;

// Adds a member function template to the class template.
consteval std::meta::decorator_result with_apply(std::meta::info) {
  return std::meta::add_members(^^{
      template <class F>
      constexpr auto apply(F f) const { return f(value); }
  });
}

template <class T>
struct Plain { T value; };

@with_apply template <class T>
struct Box {
  T value;
  constexpr T get() const { return value; }
};

static_assert(Box<int>{3}.get() == 3);
static_assert(Box<int>{3}.apply([](int v) { return v * 2; }) == 6);
static_assert(Box<double>{1.5}.apply([](double v) { return v + 1; }) == 2.5);

// The decorator sees the template, with its name; the declaration tokens
// start with the template-head.
consteval std::meta::decorator_result check(std::meta::info tmpl) {
  if (not is_template(tmpl) or identifier_of(tmpl) != "Pair") throw "not the template";
  seq decl = declaration_tokens_of(tmpl);
  if (token_kind_of(decl[0]) != std::meta::token_kind::keyword) throw "no template-head";
  return std::meta::keep();
}
@check template <class A, class B> struct Pair { A a; B b; };
static_assert(sizeof(Pair<char, int>) == 2 * sizeof(int));

// Function, variable and alias templates.
consteval std::meta::decorator_result same(std::meta::info t) {
  if (not is_template(t)) throw "not a template";
  return std::meta::keep();
}
@same template <class T> constexpr T twice(T x) { return x + x; }
@same template <class T> constexpr T one = T(1);
@same template <class T> using ptr = T*;
static_assert(twice(2) == 4 and one<long> == 1L);
static_assert(__is_same(ptr<int>, int*));

// At class scope: a member template.
struct Outer {
  @same template <class T> static constexpr T unit = T(1);
  @with_apply template <class T> struct Inner { T value; };
};
static_assert(Outer::unit<int> == 1);
static_assert(Outer::Inner<int>{4}.apply([](int v) { return v + 1; }) == 5);

// on_finalize from a decorator before the template-head: once, on the
// real template.
struct entry {
  const char* name;
  entry* next;
  static inline entry* head = nullptr;
  entry(const char* n) : name(n), next(head) { head = this; }
};
consteval void registered_fin(std::meta::info tmpl) {
  std::meta::queue_injection(^^{
    inline entry \(std::meta::id("reg_", identifier_of(tmpl))){\(std::meta::str_lit(identifier_of(tmpl)))};
  });
}
consteval std::meta::decorator_result registered(std::meta::info) { return std::meta::on_finalize(^^registered_fin); }
@registered template <class T> struct Vec { T* data; };
@registered template <class T> T identity(T x) { return x; }

int main() {
  for (entry* e = entry::head; e; e = e->next)
    std::printf("registered %s\n", e->name);
  if (std::strcmp(entry::head->name, "identity") or std::strcmp(entry::head->next->name, "Vec"))
    __builtin_abort();
  Vec<int> v{nullptr};
  return identity(0) + (v.data ? 1 : 0);
}
// dg2lit: dg-output, see the CHECK lines at the end

// dg-output of the original test:
// CHECK: registered identity{{.*}}
// CHECK-NEXT: registered Vec
