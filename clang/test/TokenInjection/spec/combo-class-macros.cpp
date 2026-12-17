// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Combinations, spec 3.7: macro calls in a class template body, read where
// the template is defined, mixed with ordinary template code (names used
// before the call, nested classes, member templates, dependent bases,
// explicit and implicit instantiation).
// expected-no-diagnostics
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

consteval seq typ_of(seq, seq args) { return args; }
consteval typ!(...) = typ_of;
consteval seq field_of(seq, seq args) { return ^^{ \(args) f_field; }; }
consteval field!(...) = field_of;
consteval seq fn_of(seq, seq args) { return ^^{ constexpr int \(args)() { return 7; } }; }
consteval fn!(...) = fn_of;

// (1) A member function before the call uses a member that the call
// declares: function bodies are read when the class is complete, so the name
// is found, unqualified too.
template <class T> struct A1 {
  int unqualified() { return later; }
  constexpr int get() { return this->later + A1::later; }
  typ!(int) later = 3;
};
static_assert(A1<int>{}.get() == 6);

// (2) A nested class before and after the call.
template <class T> struct A2 {
  struct In { int i = 1; };
  typ!(T) w;
  struct In2 { T j; };
};
static_assert(__is_same(decltype(A2<long>::In2::j), long));
static_assert(A2<int>::In{}.i == 1);

// (3) A call inside a nested class of a class template.
template <class T> struct A3 {
  int outer;
  struct In {
    typ!(T) v;
  };
};
static_assert(__is_same(decltype(A3<char>::In::v), char));

// (4) A member template after the call, and one that calls a macro.
template <class T> struct A4 {
  typ!(T) v;
  template <class U> constexpr U conv() const { return U(v); }
  template <class U> struct M { typ!(U) u; };
};
static_assert(A4<int>{2}.conv<long>() == 2);
static_assert(__is_same(decltype(A4<int>::M<char>::u), char));

// (5) A dependent base and a call together; this-> and unqualified uses.
template <class T> struct Base5 { int b = 5; };
template <class T> struct A5 : Base5<T> {
  constexpr int sum() { return this->b + this->later(); }
  int unqualified() { return later(); }
  fn!(later)
};
static_assert(A5<int>{}.sum() == 12);

// (6) Explicit instantiation definition.
template <class T> struct A6 {
  field!(T)
  int z = 6;
};
template struct A6<int>;
static_assert(__is_same(decltype(A6<int>::f_field), int));

// (7) Explicit instantiation declaration, then use.
template <class T> struct A7 {
  typ!(T) v;
};
extern template struct A7<long>;
static_assert(__is_same(decltype(A7<long>::v), long));

// (8) An explicit specialization does not have the members of the template.
template <class T> struct A8 {
  field!(T)
};
template <> struct A8<char> { int own; };
static_assert(sizeof(A8<char>) == sizeof(int));
static_assert(__is_same(decltype(A8<int>::f_field), int));

// (11) A member that a call declares, used by a later member together with
// a member of a dependent base.
template <class T> struct A11 : Base5<T> {
  typ!(int) x = 1;
  int y() { return x + this->b; }
};
int r11 = A11<int>{}.y();

// (12) Qualified lookup into another specialization is still dependent.
template <class T> struct A12 {
  typ!(int) m = 12;
};
template <class T> int use12() { return A12<T>::m_value_of(); }
template <class T> int use12b(A12<T> a) { return a.m; }
int r12 = use12b(A12<int>{});

// (13) A class template used as a base of another class template, with the
// call in the base.
template <class T> struct D13 : A1<T> {
  int g() { return this->later; }
};
int r13 = D13<int>{}.g();

// (14) Member decorators after a call run per specialization.
consteval decorator_result mark(info m) { annotate(m, reflect_constant(14)); return keep(); }
template <class T> struct A14 {
  typ!(T) v;
  @mark int w;
};
static_assert(annotations_of(^^A14<int>::w).size() == 1);

// (15) A friend function defined after a call.
template <class T> struct A15 {
  typ!(T) v;
  friend int peek(A15 a) { return 15; }
};
int r15 = peek(A15<int>{});

// (16) The (consteval { }) form inside a member function template's
// declaration in a class template.
template <class T> struct A16 {
  int a = 16;
  template <class U> constexpr (consteval { queue_injection(^^{ U }); }) id(U u) { return u; }
};
static_assert(A16<int>{}.id(3L) == 3L);

// (17) A member template with a call, named through a template parameter
// in another template's function body.
template <class T> int use17() { return T::template M<int>::value; }
struct H17 { template <class U> struct M { typ!(static constexpr int) value = 17; }; };
int r17 = use17<H17>();

// (18) A member declared by a call or after one can be defined outside the
// class.
template <class T> struct A18 {
  static typ!(T) s;
  typ!(int) f();
};
template <class T> typ!(T) A18<T>::s = T(9);
template <class T> int A18<T>::f() { return 10; }
int r18 = A18<int>::s + A18<int>{}.f();
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
