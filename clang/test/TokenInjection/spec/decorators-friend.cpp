// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec 7.5: decorators on friend declarations.
#include <meta>
using namespace std::meta;

consteval decorator_result tag(info e) { annotate(e, reflect_constant(1)); return keep(); }
consteval decorator_result want_fn(info e) {
  if (!is_function(e) || !is_namespace(parent_of(e))) throw 1;
  return keep();
}
consteval decorator_result want_class(info e) {
  if (!is_type(e) || identifier_of(e) != "X") throw 1;
  return define_outside(^^{ int saw_x; });
}

struct Y { };
struct HF {
  int v;
  @want_fn @tag friend constexpr int twice(HF h) { return 2 * h.v; }   // receives ^^twice
  @want_fn friend int other(HF);                                       // receives ^^other
  @want_class friend class X;                                          // as  @want_class class X;
  @tag friend Y;                                                       // expected-error {{declares nothing}}
};
static_assert(twice(HF{2}) == 4);
int sx = saw_x;
