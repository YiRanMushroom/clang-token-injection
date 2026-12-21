// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec 7.4 and chapter 12: decorators and templates.
#include <meta>
#include <cstddef>
using seq = std::meta::token_sequence;
using namespace std::meta;

consteval decorator_result tag1(info e) { annotate(e, reflect_constant(1)); return keep(); }

// 7.4 / 12.1 Before or after the template-head.
template <class T> @tag1 T tf(T t) { return t; }
consteval decorator_result once_tpl(info t) {
  if (!is_function_template(t)) throw 1;
  return define_outside(^^{ int tg_once; });
}
@once_tpl template <class T> T tg(T t) { return t; }
int use_tf = tf(1) + tg(2) + tg(3L) + tg_once;
static_assert(annotations_of(^^tf<int>).size() == 1);

consteval decorator_result d_am(info) { return add_members(^^{ int added = 3; }); }
@d_am template <class T> struct Box { T v; };
static_assert(Box<int>{}.added == 3 && Box<char>{}.added == 3);
template <class T> @d_am struct Box2 { T v; };
static_assert(Box2<int>{}.added == 3);

consteval decorator_result d_out(info) { return define_outside(^^{ int once_after; }); }
@d_out template <class T> struct Once { };
int oa = once_after;

template <int N> consteval decorator_result tag(info e) { annotate(e, reflect_constant(N)); return keep(); }
template <class T> @tag<sizeof(T)> struct Box3 { };
static_assert(extract<int>(annotations_of(^^Box3<double>)[0]) == sizeof(double));

// 12.2 Running for each specialization.
consteval decorator_result hf(info c) {
  return add_members(^^{ friend std::size_t hash(const \(c)&) { return 0; } });
}
template <class T> @hf struct H { };
H<int> h;
std::size_t hh = hash(h);

consteval decorator_result out(info c) { return define_outside(^^{ void reg(\(c)*); }); }
template <class T> @out struct R { };
R<int> *rp;
R<int> r;
void use_reg() { reg(&r); }

static_assert(annotations_of(^^Box3<char>).size() == 1);

consteval decorator_result rep(info c) {
  return replace(^^{ \(decl_of(c)) { int replaced = 1; }; });
}
template <class T> @rep struct V { T v; };          // #vpat
V<int> ok;
static_assert(V<long>{}.replaced == 1);
static_assert(nonstatic_data_members_of(^^V<int>, access_context::unchecked()).size() == 1);
V<void> bad;
// expected-error@#vpat {{incomplete type 'void'}}
struct VBase { int b; };
consteval decorator_result rep2(info c) {
  return replace(^^{ \(decl_of(c)) final { int p = 2; public: constexpr int get() { return p; } }; int v2_rest; });
}
template <class T> @rep2 struct V2 : VBase { T v; };
static_assert(V2<int>{}.get() == 2 && __is_final(V2<int>) && !__is_base_of(VBase, V2<int>));
int v2r = v2_rest;

// Names in tokens parsed at an instantiation: visible at the template
// definition, plus ADL.
consteval decorator_result uses_later(info c) { return add_members(^^{ int f() { return later(); } }); }
template <class T> @uses_later struct UL { };
int later();
int ul = UL<int>{}.f();                              // expected-error@*:* {{undeclared identifier 'later'}}

// on_instantiation from a decorator before the head.
consteval decorator_result inst_hook(info c) { return add_members(^^{ int per_spec = 9; }); }
consteval decorator_result oi(info) { return on_instantiation(^^inst_hook); }
@oi template <class T> struct OI { };
static_assert(OI<int>{}.per_spec == 9);

// 12.3 on_substitution.
template <class T> struct Traits { static constexpr bool special = false; };
consteval void mk_traits(info spec) {
  queue_injection(^^{ template <> struct Traits<\(spec)> { static constexpr bool special = true; }; });
}
consteval decorator_result traited(info) { return on_substitution(^^mk_traits); }
@traited template <class T> struct SB { T v; };
SB<long> *sbp;
static_assert(Traits<SB<long>>::special);
static_assert(Traits<SB<int>>::special);

template <class T> auto hh2(T t) -> decltype(Traits<SB<T>>::special);
void hh2(...);
auto x = hh2(1.0);

consteval void fn_hook(info spec) {
  queue_injection(^^{ constexpr bool \(id("seen_", display_string_of(template_arguments_of(spec)[0]))) = true; });
}
consteval decorator_result fnsub(info) { return on_substitution(^^fn_hook); }
@fnsub template <class T> T fsub(T t) { return t; }
int fs = fsub(short(1));
static_assert(seen_short);

template <class U> struct Uses { SB<U> *p; };
Uses<char> *up;

// 12.4 Other templates and members of templates.
template <class T> struct E {
  @tag1 int m();
  @tag1 struct In { };
};
static_assert(annotations_of(^^E<int>::m).size() == 1);
static_assert(annotations_of(^^E<int>::In).size() == 1);
template <class T> int g() {
  @tag1 struct L { };
  constexpr int n = annotations_of(^^L).size();
  return n;
}
int gl = g<int>();

consteval decorator_result sb(info f) { set_body(f, ^^{ { return 42; } }); return keep(); }
template <class T> @sb int fsb(T);
int fsb1 = fsb(1);

// 12.5 Specializations written by the user.
template <> @tag1 struct Box2<char> { };
static_assert(annotations_of(^^Box2<char>).size() == 1);
template <> int E<char>::m();
static_assert(annotations_of(^^E<char>::m).size() == 0);

template <class T> @tag1 struct P { };
template <class T> struct P<T*> { };                 // OK (review [3.11])
template <class T> struct Q { };
consteval decorator_result null_only(info e) { if (e != info{}) throw 1; return keep(); }
template <class T> @null_only struct Q<T*> { };      // OK: it receives info{}
@null_only template <class T> struct Q<T**> { };     // OK

// 12.4 A specialization of a function template is not replaced.
consteval decorator_result rf(info) { return replace(^^{ int frep(int); }); }
template <class T> @rf int frep(T) { return 0; }
int fr = frep(1);                                    // expected-error@* {{cannot be replaced}}

// A local class of a function template: members added for each specialization.
consteval decorator_result am4(info) { return add_members(^^{ int added = 4; }); }
template <class T> int gl2() {
  @am4 struct L { };
  return L{}.added;
}
int gl2i = gl2<int>();

// Members of a class template are replaced for each specialization.
consteval decorator_result to_long(info m) {
  return replace(^^{ long \(id(identifier_of(m))) = 7; int extra_member_rest; });
}
template <class T> class TM {
  @to_long T x;
public:
  T y;
  long get() { return x; }
};
static_assert(__is_same(decltype(TM<int>{}.y), int));
int tm_rest = extra_member_rest;
int tmx = TM<int>{}.x;                               // expected-error {{private member}}

// A hook of on_substitution that injects a class while the declarator of a
// decorated declaration is parsed: the decorator gets its own entity.
template <class T> struct tagged { T value; int tag; };
template <class T> struct Mark { };
consteval void mark_hook(info s) { queue_injection(^^::, ^^{ template <> struct Mark<\(s)> { int marked; }; }); }
consteval decorator_result marked(info) { return on_substitution(^^mark_hook); }
@marked template <class T> struct tagged2 { T value; };
consteval decorator_result want_fn(info f) { if (!is_function(f) || identifier_of(f) != "tag_of") throw 1; return keep(); }
@want_fn int tag_of(tagged2<int> t);
static_assert(sizeof(Mark<tagged2<int>>) == sizeof(int));

// 12.5: an explicit specialization is replaced as an ordinary class.
consteval decorator_result rep_es(info c) {
  return replace(^^{ template <> struct Box2<short> { int replaced = 1; }; });
}
template <> @rep_es struct Box2<short> { int old; void f() { this is not parsed } };
static_assert(Box2<short>{}.replaced == 1);
static_assert(nonstatic_data_members_of(^^Box2<short>, access_context::unchecked()).size() == 1);

// The replacing tokens of a specialization: decorators (also those that take
// tokens), attributes and a base clause.
struct VB { int b = 5; };
consteval decorator_result countm(info c) {
  int n = nonstatic_data_members_of(c, access_context::unchecked()).size();
  return add_members(^^{ static constexpr int n = \(reflect_constant(n)); });
}
consteval decorator_result rep3(info c) {
  // The class-key, then an attribute, then the name (spec 12.2: decl_of).
  return replace(^^{ @countm \(decl_of(c).subseq(0, 1)) alignas(16)
                     \(decl_of(c).subseq(1)) : VB { int p = 2; }; });
}
template <class T> @rep3 struct V3 { T v; };
static_assert(V3<int>{}.b == 5 && V3<int>{}.p == 2 && V3<int>::n == 1 && alignof(V3<int>) == 16);
consteval decorator_result widen(seq decl) {
  // The tokens of the replacing declaration: decl_of's, then { };
  if (decl.size() != 5) throw 1;
  return replace(^^{ \(decl.subseq(0, 2)) : VB { int p = 2; int q = 3; }; });
}
consteval decorator_result rep4(info c) { return replace(^^{ @widen @countm \(decl_of(c)) { }; }); }
template <class T> @rep4 struct V4 { T v; };
static_assert(V4<int>::n == 2 && V4<int>{}.b == 5);

// 12.4: a specialization of a variable template is replaced like one of a
// class template, when it is formed, before anything sees its type.
consteval decorator_result to_long_var(info v) {
  return replace(^^{ long \(v) = 7; int var_rest; });
}
template <class T> @to_long_var T vt = T();
static_assert(__is_same(decltype(vt<int>), long));
int vti = vt<int> + var_rest;
consteval decorator_result arr_var(info v) {
  return replace(^^{ constexpr int \(v)[3] = {1, 2, 3}; });
}
template <class T> @arr_var T va = T();
static_assert(va<char>[2] == 3 && sizeof(va<char>) == 3 * sizeof(int));
consteval decorator_result wrong_var(info) { return replace(^^{ int other_name = 1; }); }
template <class T> @wrong_var T vw = T();
int vwi = vw<int>;                                   // expected-error@* {{same kind}}

// 12.3: the function of on_substitution returns nothing or a
// decorator_result, applied when the specialization is instantiated.
consteval decorator_result sub_result(info) { return add_members(^^{ static constexpr int from_sub = 1; }); }
consteval decorator_result with_sub(info) { return on_substitution(^^sub_result); }
@with_sub template <class T> struct WithSub { };
WithSub<int> *with_sub_p;
static_assert(WithSub<int>::from_sub == 1);
// A function template: its return type is known where it is called (O20).
template <class R = int> consteval R sub_tmpl(info) { return R{}; }
consteval decorator_result bad_sub2(info) { return on_substitution(^^sub_tmpl); }
@bad_sub2 template <class T> struct BadSub2 { };
BadSub2<int> *bad_sub2_p; // expected-error {{an 'on_substitution' function must return 'void' or 'decorator_result', not 'int'}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
