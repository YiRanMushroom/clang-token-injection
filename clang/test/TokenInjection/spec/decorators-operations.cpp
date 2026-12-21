// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify=expected -Xclang -verify-ignore-unexpected=note %s

// Spec chapter 10: operations called directly.
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

// 10.1 annotate.
consteval decorator_result tag(info e) {
  annotate(e, reflect_constant(7));
  annotate(e, reflect_constant(7));
  return keep();
}
@tag int a();
static_assert(annotations_of(^^a).size() == 1);
static_assert(extract<int>(annotations_of(^^a)[0]) == 7);
struct SomeOtherClass { };
consteval { annotate(^^SomeOtherClass, reflect_constant(1)); }
static_assert(annotations_of(^^SomeOtherClass).size() == 1);

// 10.2 remove.
consteval decorator_result untag(info e) {
  remove(annotations_of(e)[0]);
  return keep();
}
@untag [[=1]] int u();
static_assert(annotations_of(^^u).size() == 0);
struct [[=2]] Other { };
consteval { remove(annotations_of(^^Other)[0]); }    // permissive-error {{}}
consteval decorator_result rm(info c) {
  remove(members_of(c, access_context::unchecked())[0]);
  return keep();
}
@rm struct RM { int m; };                            // expected-error {{}}

// 10.3 add_base.
struct Base { int b = 1; };
consteval decorator_result base(info c) {
  add_base(c, ^^Base);
  return keep();
}
@base struct D { };
static_assert(D{}.b == 1);
consteval decorator_result vbase(info c) {
  add_base(c, define_base(^^Base, {.is_virtual = true}));
  return keep();
}
@vbase struct VD { };
static_assert(is_virtual(bases_of(^^VD, access_context::unchecked())[0]));
struct Done { };
consteval { add_base(^^Done, ^^Base); }              // expected-error {{}}
consteval decorator_result needs_base(info member) {
  add_base(parent_of(member), ^^Base);
  return keep();
}
struct E { @needs_base int x; };
static_assert(__is_base_of(Base, E));
using T = int;
struct Named { using T = long; };
consteval decorator_result named(info c) { add_base(c, ^^Named); return keep(); }
@named struct F {
  T x;
  int size() { return sizeof(T); }
};
static_assert(__is_same(decltype(F::x), int));

// 10.4 set_body.
consteval decorator_result sb(info f) {
  set_body(f, ^^{ { return 42; } });
  return keep();
}
@sb constexpr int f1() { return 1; }
static_assert(f1() == 42);
@sb constexpr int f2();
static_assert(f2() == 42);
constexpr int f2() { return 0; }                     // expected-error {{redefinition}}
struct S { @sb constexpr int m(); };
static_assert(S{}.m() == 42);
consteval { set_body(^^f1, ^^{ { return 0; } }); }   // expected-error {{}}

// 10.5 set_initializer.
consteval decorator_result si(info v) {
  set_initializer(v, ^^{ = 42 });
  return keep();
}
@si constexpr int g1 = 1;
static_assert(g1 == 42);
@si int g2;
struct TT {
  @si static inline int s;
  @si int nsdm = 0;
};
int use_tt = TT{}.nsdm + TT::s + g2;
static_assert(TT{}.nsdm == 42);
consteval decorator_result da(info f) {
  set_initializer(parameters_of(f)[0], ^^{ = 5 });
  return keep();
}
@da constexpr int h(int x) { return x; }
static_assert(h() == 5);

// 10.6 Queries.
consteval decorator_result q(info c) {
  if (!is_open(c)) throw 1;
  return keep();
}
@q struct QQ { };
static_assert(!is_open(^^QQ) && has_definition(^^QQ));
inline int iv = 0;
static_assert(is_inline(^^iv));

// Spec 9.2: define_outside of a local class puts the tokens in its block,
// right after it, where its locals are visible; also from the decorator of
// a member of a local class, in a member function body, and in each
// specialization of a function template.
consteval decorator_result in_block(info c) {
  return define_outside(^^{ using LL = \(c); constexpr int copy = local; });
}
consteval decorator_result in_block_member(info) {
  return define_outside(^^{ constexpr int twice = local * 2; });
}
consteval decorator_result in_block_size(info c) {
  return define_outside(^^{ static_assert(local == sizeof(\(c))); });
}
void local_define_outside() {
  constexpr int local = 3;
  @in_block struct L { int v = 1; };
  LL l;
  static_assert(copy == 3);
  struct N { @in_block_member int x; };
  static_assert(twice == 6);
  {
    constexpr int local = 4;
    @in_block struct L { int v = 2; };
    static_assert(copy == 4 && LL{}.v == 2);
  }
  (void)l;
}
struct LocalDefineOutside {
  constexpr int f() {
    constexpr int local = 5;
    @in_block struct L { };
    return copy;
  }
};
static_assert(LocalDefineOutside().f() == 5);
template <class T> void local_define_outside_t() {
  constexpr int local = sizeof(T);
  @in_block_size struct L { T a; };
}
template void local_define_outside_t<int>();
template void local_define_outside_t<char>();
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify=expected,permissive -Xclang -verify-ignore-unexpected=note %s
