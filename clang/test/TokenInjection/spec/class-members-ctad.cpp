// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
//
// Spec 3a.2 (P3294 fb377b3, 668be8e): the constructor declarations written at
// the top level of a class template's member list are part of the template's
// declaration, read at the definition; implicit deduction guides come from
// them. A macro call in one that needs T is ill-formed (3a.5); one that fails
// for another reason (a member's name) gives no guide. A class whose member
// list is read late has no aggregate deduction.
#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval seq field_impl(seq, seq a) { return ^^{ int \(a) = 0; }; }
consteval field!(...) = field_impl;
consteval seq sz_impl(seq, seq) { return ^^{ int }; }
consteval sz!(int) = sz_impl;
consteval seq ctor_impl(seq, seq) { return ^^{ Hidden(int, int, int) {} }; }
consteval ctor!(...) = ctor_impl;

template <class T> struct Box {
  field!(count)
  Box(T) {}
  using value_type = T;
  Box(value_type, int) {}
};
Box b{1};
static_assert(std::is_same_v<decltype(b), Box<int>>);
Box c{1, 2}; // expected-error {{no viable constructor or deduction guide for deduction of template arguments of 'Box'}}

// A constructor template gives its guide.
template <class T> struct Ptr {
  field!(n)
  template <class U> Ptr(T, U *) {}
};
int i;
Ptr p{1L, &i};
static_assert(std::is_same_v<decltype(p), Ptr<long>>);

// Explicit and constexpr specifiers, after an access specifier.
template <class T> class Priv {
  field!(n)
public:
  explicit constexpr Priv(T, T) {}
};
Priv pr(1, 2);
static_assert(std::is_same_v<decltype(pr), Priv<int>>);

// A macro call that needs T in a constructor declaration.
template <class T> struct Bad {
  field!(n)
  Bad(decltype(sz!(T{}))) {} // expected-error {{call of expression macro 'sz!' cannot be expanded here: choosing the macro needs a type that depends on a template parameter}}
};

// A constructor that a macro adds gives no guide.
template <class T> struct Hidden {
  ctor!()
};
Hidden h{1, 2, 3}; // expected-error {{no viable constructor or deduction guide}}

// No aggregate deduction; a written guide works.
template <class T> struct Agg { field!(x) T v; };
Agg a{1}; // expected-error {{no viable constructor or deduction guide}}
template <class T> struct Agg2 { field!(x) T v; };
template <class T> Agg2(T) -> Agg2<T>;
Agg2 a2{0};
static_assert(std::is_same_v<decltype(a2), Agg2<int>>);

// A macro call in a constructor declaration that does not need T runs once,
// at the definition; each specialization uses the declaration as read.
namespace counter {}
consteval seq once_impl(seq, seq) {
  queue_injection(^^counter, ^^{ constexpr int ran = 1; });
  return ^^{ int };
}
consteval once!(...) = once_impl;
template <class T> struct Once {
  field!(n)
  Once(T, once!()) {}
};
Once o1{1, 2};
Once o2{1L, 2};
static_assert(std::is_same_v<decltype(o2), Once<long>>);
static_assert(counter::ran == 1);

// Each constructor that gave a guide must be read, at each specialization,
// as found at the definition.
consteval seq skip_impl(seq, seq) {
  info p = current_input();
  while (!token_at(p).is(";"))
    p = token_at(p).is("(") ? skip_group(p) : next_input(p);
  queue_resume_at(next_input(p));
  return ^^{};
}
consteval skip_next!(...) = skip_impl;
template <class T> struct Skip {
  skip_next!()
  Skip(T); // expected-note {{the constructor declared here, found at the definition}}
};
Skip<int> *sp; // a pointer needs no read
int use_skip() { return sizeof(Skip<int>); } // expected-error {{the constructor 'Skip(T)', which a deduction guide was made from, is not read as declared when the member list is read for 'Skip<int>'}}

// An item before the constructor that gives `explicit` or a template-head
// changes it, its name where it was. A macro call in the declaration gives
// at every read what it gave at the definition.
consteval seq explicit_impl(seq, seq) { return ^^{ explicit }; }
consteval make_explicit!(...) = explicit_impl;
consteval seq head_impl(seq, seq) { return ^^{ template <class U> }; }
consteval make_template!(...) = head_impl;
template <class T> struct Ex {
  make_explicit!()
  Ex(T); // expected-note {{the constructor declared here, found at the definition}}
};
int use_ex() { return sizeof(Ex<int>); } // expected-error {{the constructor 'Ex(T)', which a deduction guide was made from, is not read as declared when the member list is read for 'Ex<int>'}}
template <class T> struct Head {
  make_template!()
  Head(T); // expected-note {{the constructor declared here, found at the definition}}
};
int use_head() { return sizeof(Head<int>); } // expected-error {{the constructor 'Head(T)', which a deduction guide was made from, is not read as declared when the member list is read for 'Head<int>'}}
struct Later;
consteval seq ty_impl(seq, seq) {
  return is_complete_type(^^Later) ? ^^{ long } : ^^{ int };
}
consteval ty!(...) = ty_impl;
template <class T> struct Same {
  Same(T, ty!());
};
struct Later {};
static_assert(sizeof(Same<int>) > 0);

// A pack and a constructor template, written explicit, are read as declared.
template <class... Ts> struct Pk {
  explicit Pk(Ts...);
  template <class U> Pk(U *, Ts...);
};
Pk pk(1, 2L);
static_assert(sizeof(Pk<int, long>) > 0);

// Reading ahead that stops before the constructor, and skipping one that
// gave no guide, are fine.
template <class T> struct Skip2 {
  using value_type = T;
  skip_next!()
  int dropped;
  Skip2(T) {}
  skip_next!()
  Skip2(value_type, int);
};
Skip2 s2{1};
static_assert(sizeof(s2) > 0);
