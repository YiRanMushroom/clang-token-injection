// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Combinations, spec 8.1 / 12 / 13.2 / 13.3: the queue on templates, before
// and after the template-head, with on_substitution and on_instantiation.
// expected-no-diagnostics
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

template <int N> consteval decorator_result nb(info e) {
  annotate(e, reflect_constant(N));
  return keep();
}
consteval int at(info e, int k) { return extract<int>(annotations_of(e)[k]); }
consteval int count(info e) { return annotations_of(e).size(); }
@std::meta::macro consteval seq put3(seq, seq) { return ^^{ @nb<3> }; }
// On a template (which takes no annotation) a decorator adds a static member
// mN; the members of a specialization are in the order they were added.
template <int N> consteval decorator_result mk(info e) {
  return add_members(^^{ static constexpr int \(id("m", N)) = \(reflect_constant(N)); });
}
@std::meta::macro consteval seq putm3(seq, seq) { return ^^{ @mk<3> }; }
consteval int mark(info c, int k) {
  auto v = static_data_members_of(c, access_context::unchecked());
  int n = 0;
  for (auto m : v)
    if (identifier_of(m).starts_with("m") && identifier_of(m).size() <= 3)
      if (n++ == k) return extract<int>(m);
  return -1;
}
consteval int marks(info c) {
  int n = 0;
  for (auto m : static_data_members_of(c, access_context::unchecked()))
    n += identifier_of(m).starts_with("m") && identifier_of(m).size() <= 3;
  return n;
}

// (1) Before the head: macro, token and info decorators all run once, on the
// template; the token decorator gets the head.
consteval decorator_result th(seq decl) {
  if (decl != ^^{ template <class T> struct X1 { T v; }; }) throw 1;
  return replace(^^{ template <class T> struct X1 { T v; static constexpr int k = 1; }; });
}
@mk<1> @th @putm3 template <class T> struct X1 { T v; };
static_assert(X1<int>::k == 1);
static_assert(marks(^^X1<int>) == 2 && mark(^^X1<int>, 0) == 1 && mark(^^X1<int>, 1) == 3);

// (2) After the head: the token decorator runs once, without the head; the
// macro's decorator and the info decorator run on every specialization.
consteval decorator_result tn(seq decl) {
  if (decl != ^^{ struct X2 { T v; }; }) throw 2;
  return keep();
}
template <class T> @nb<1> @tn @put3 struct X2 { T v; };
static_assert(count(^^X2<int>) == 2 && at(^^X2<int>, 0) == 1 && at(^^X2<int>, 1) == 3);
static_assert(count(^^X2<long>) == 2);

// (3) Before the head, an info decorator brings in a token decorator: it
// gets the template declaration with the head, and replaces the template.
consteval decorator_result th4(seq decl) {
  if (decl != ^^{ template <class T> struct X3 { T v; }; }) throw 3;
  return replace(^^{ template <class T> struct X3 { static constexpr int k = 3; }; });
}
consteval decorator_result late3(info) { return then(^^th4); }
@late3 template <class T> struct X3 { T v; };
static_assert(X3<int>::k == 3);

// (4) Before the head: on_substitution and on_instantiation from one result,
// and then() of a decorator that attaches more.
consteval void sub_note(info s) {
  queue_injection(^^{ consteval int subst_seen(\(s)*) { return \(reflect_constant((int)template_arguments_of(s).size())); } });
}
consteval void inst_note(info s) { annotate(s, reflect_constant(7)); }
consteval decorator_result hooks(info) {
  return on_substitution(^^sub_note).with_next(then(^^mk<2>));
}
consteval decorator_result inst(info) { return on_instantiation(^^inst_note); }
@hooks @inst template <class T> struct X4 { };
X4<int>* p4;                         // formed, not instantiated
static_assert(subst_seen((X4<int>*)nullptr) == 1);
X4<int> x4;
static_assert(count(^^X4<int>) == 1 && at(^^X4<int>, 0) == 7 && X4<int>::m2 == 2);

// (5) on_instantiation returns then(): the decorator brought in runs on the
// specialization, right after.
consteval decorator_result inst_then(info) { return then(^^nb<5>); }
consteval decorator_result inst2(info) { return on_instantiation(^^inst_then); }
@inst2 template <class T> struct X5 { };
static_assert(count(^^X5<int>) == 1 && at(^^X5<int>, 0) == 5);

// (6) A decorator after the head returns then() of a token decorator: it runs
// for the specialization, on the tokens of the declaration, which begin as
// decl_of writes it (12.2), and may replace the specialization.
consteval decorator_result tsp(seq decl) {
  return replace(^^{ \(decl.subseq(0, 2)) { static constexpr int k = 6; }; });
}
consteval decorator_result after_then(info) { return then(^^tsp); }
template <class T> @after_then struct X6 { T v; };
static_assert(X6<int>::k == 6);

// (7) on_substitution attached by a token decorator before the head: applied
// once the template is parsed.
consteval decorator_result tsub(seq) { return on_substitution(^^sub_note); }
@tsub template <class T, class U> struct X7 { };
X7<int, int>* p7;
static_assert(subst_seen((X7<int, int>*)nullptr) == 2);

// (8) on_finalize of a template attaches on_substitution.
consteval decorator_result late_sub(info) { return on_substitution(^^sub_note); }
consteval decorator_result fin_late(info) { return on_finalize(^^late_sub); }
@fin_late template <class T> struct X8 { };
X8<int>* p8;
static_assert(subst_seen((X8<int>*)nullptr) == 1);

// (9) A function template: before the head, macro + token + info; after the
// head, info per specialization.
consteval decorator_result tf(seq decl) {
  if (decl != ^^{ template <class T> constexpr T f9(T t) { return t; } }) throw 9;
  return replace(^^{ template <class T> constexpr T f9(T t) { return t + 1; } });
}
consteval decorator_result fo(info f) { return define_outside(^^{ constexpr int f9_out = 1; }); }
@fo @tf template <class T> constexpr T f9(T t) { return t; }
static_assert(f9(1) == 2 && f9_out == 1);

template <class T> @nb<1> @put3 constexpr T f10(T t) { return t; }
static_assert(f10(1) == 1);
static_assert(count(^^f10<int>) == 2 && at(^^f10<int>, 0) == 1);

// (10) A variable template after the head: info decorator per
// specialization, then() of a token decorator that replaces it.
consteval decorator_result tv(seq decl) {
  // decl_of's tokens of v11<int>: its type and name; the type is replaced.
  return replace(^^{ long \(decl.subseq(1, 1)) = 11; });
}
consteval decorator_result after_v(info) { return then(^^tv); }
template <class T> @after_v T v11 = T();
static_assert(__is_same(decltype(v11<int>), long));

// (11) Members of a class template: the three kinds, per specialization.
consteval decorator_result to_static(seq decl) {
  return replace(^^{ static constexpr int \(decl) });
}
template <class T> struct X12 {
  @nb<1> @to_static @put3 x = sizeof(T);
};
static_assert(X12<char>::x == 1 && count(^^X12<char>::x) == 2);
static_assert(X12<int>::x == sizeof(int));

// (12) A member decorator in a class template returns on_class_completing:
// it runs on each specialization at its end.
consteval void cls_note(info c) { annotate(c, reflect_constant(12)); }
consteval decorator_result mc(info) { return on_class_completing(^^cls_note); }
template <class T> struct X13 {
  @mc int a;
};
static_assert(count(^^X13<int>) == 1 && at(^^X13<int>, 0) == 12);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
