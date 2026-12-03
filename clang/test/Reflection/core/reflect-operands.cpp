// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s \
// RUN:   -fexperimental-new-constant-interpreter

// '^^' on every operand kind, and reflection equality between them.

using info = decltype(^^int);

namespace ns {
int v;
int w;
void f();
void f();
void g(int);
void g(double);
template <class T> struct C {};
template <class T> void ft(T);
template <class T> int vt = 0;
template <class T> concept K = true;
template <class T> using A = T *;
enum E { e1, e2 };
enum class SE { x };
struct S {
  int m;
  static int sm;
  void mf();
  static void smf();
  union {
    int u;
  };
};
} // namespace ns
namespace ns2 = ns;
namespace ns {
int later;
}

// The global namespace, namespaces and namespace aliases.
static_assert(^^:: == ^^::);
static_assert(^^ns != ^^::);
static_assert(^^ns == ^^::ns);
static_assert(^^ns2 != ^^ns);
static_assert(^^ns2 == ^^ns2);

// Variables, functions, enumerators, members.
static_assert(^^ns::v == ^^ns::v);
static_assert(^^ns::v != ^^ns::w);
static_assert(^^ns::v != ^^ns::f);
static_assert(^^ns::f == ^^ns::f);
static_assert(^^ns::e1 != ^^ns::e2);
static_assert(^^ns::E::e1 == ^^ns::e1);
static_assert(^^ns::SE::x == ^^ns::SE::x);
static_assert(^^ns::S::m != ^^ns::S::sm);
static_assert(^^ns::S::mf == ^^ns::S::mf);
static_assert(^^ns::S::smf != ^^ns::S::mf);
static_assert(^^ns::S::u == ^^ns::S::u);
static_assert(^^ns2::v == ^^ns::v);

// Templates, concepts, alias templates and template specializations.
static_assert(^^ns::C == ^^ns::C);
static_assert(^^ns::C != ^^ns::C<int>);
static_assert(^^ns::ft != ^^ns::vt);
static_assert(^^ns::K == ^^ns::K);
static_assert(^^ns::A == ^^ns::A);
static_assert(^^ns::vt<int> == ^^ns::vt<int>);
static_assert(^^ns::vt<int> != ^^ns::vt<long>);
static_assert(^^ns::ft<int> == ^^ns::ft<int>);

// Types are not entities of other kinds.
static_assert(^^ns::S != ^^ns::S::m);
static_assert(^^ns::E != ^^ns::e1);

// Structured bindings.
struct P {
  int x, y;
};
constexpr P pp{1, 2};
auto [ba, bb] = pp;
static_assert(^^ba != ^^bb);
static_assert(^^ba == ^^ba);

// Function parameters and local variables.
void h(int p) {
  int local;
  static_assert(^^p == ^^p);
  static_assert(^^local != ^^p);
  (void)[] { (void)^^local; }; // expected-error {{intervening lambda}}
}

// Overload sets and other errors.
constexpr info r1 = ^^ns::g; // expected-error {{overload set}}
struct Q {
  void mf();
  static consteval info get() {
    return ^^mf; // an unqualified non-static member function, as GCC
  }
};
static_assert(Q::get() == ^^Q::mf);
using ns::v;
constexpr info r2 = ^^v; // expected-error {{using-declaration}}
                         // expected-note@-2 {{using declaration}}
constexpr info r3 = ^^undeclared_thing; // expected-error {{undeclared identifier}}

// Dependent operands.
template <class T> constexpr info member_m() { return ^^T::m; }
static_assert(member_m<ns::S>() == ^^ns::S::m);
template <class T> constexpr info member_sm() { return ^^T::sm; }
static_assert(member_sm<ns::S>() == ^^ns::S::sm);
template <class T> constexpr info refl_type() { return ^^T; }
static_assert(refl_type<int>() == ^^int);
template <template <class> class TT> constexpr info refl_tt() { return ^^TT; }
static_assert(refl_tt<ns::C>() == ^^ns::C);
template <class T> struct Holder {
  int field;
  static constexpr info get() { return ^^field; }
};
static_assert(Holder<int>::get() == ^^Holder<int>::field);
static_assert(Holder<int>::get() != ^^Holder<long>::field);
template <auto N> constexpr info refl_nttp() {
  return ^^N; // expected-error {{non-type template parameter}}
}
