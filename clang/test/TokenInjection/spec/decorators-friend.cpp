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
  @tag friend Y;                                                       // expected-error {{a friend declaration without a class-key cannot be decorated}}
};
static_assert(twice(HF{2}) == 4);
// X is declared, not defined: define_outside waits for its definition (spec 9.2).
class X { };
int sx = saw_x;

// In a class template a decorated friend is a decorated member (chapter 12):
// it comes into being with each specialization, and the decorator runs for each.
consteval decorator_result per_spec(info f) {
  return define_outside(^^{ int \(id("ran_", display_string_of(template_arguments_of(type_of(parameters_of(f)[0]))[0]))); });
}
template <class T> struct H { @per_spec friend int get(H) { return 0; } };
H<int> a;
H<char> b;
int r = get(a) + get(b) + ran_int + ran_char;

template <class T> consteval decorator_result fc_tag(info c) { annotate(c, reflect_constant(sizeof(T))); return keep(); }
struct FC; struct FD;
template <class T> struct H2 { @fc_tag<T> friend struct FC; };
H2<int> h2i;
H2<long> h2l;
static_assert(annotations_of(^^FC).size() == 2);
template <class T> struct H3 { @fc_tag<T> friend struct FD; };
static_assert(annotations_of(^^FD).size() == 0);   // no specialization yet

// 12.4: a friend function that does not depend on the template's
// parameters is one function: its decorators run once, where the template
// is defined, on that function.
consteval decorator_result fonce(info c) { return define_outside(^^{ int \(id("ran_", identifier_of(c))) = 1; }); }
consteval decorator_result ftag(info c) { annotate(c, reflect_constant(1)); return keep(); }
consteval decorator_result frg(info c) { return replace(^^{ friend constexpr int \(id(identifier_of(c)))() { return 9; } }); }
int g3();
template <class T> struct Q3 { @fonce @ftag friend int g3(); };
int a3 = ran_g3;
static_assert(annotations_of(^^g3).size() == 1);
Q3<int> q3a; Q3<char> q3b;
static_assert(annotations_of(^^g3).size() == 1);
template <class T> struct Q5 { @ftag friend int g5(); };
Q5<int> q5a; Q5<char> q5b;
int g5();
static_assert(annotations_of(^^g5).size() == 1);
template <class T> struct Q2 { @frg friend constexpr int g2(); };
Q2<int> q2;
constexpr int g2();
static_assert(g2() == 9);
int g6();
template <class T> struct Q6 { @frg friend int g6(); };   // expected-error {{declared before}}
