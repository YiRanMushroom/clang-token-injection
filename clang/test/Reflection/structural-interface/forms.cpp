// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fsyntax-only -Xclang -verify %s

// structural_interface (recon/spec/behavior.md chapter 16):
// - the parameter object is initialized by from_structural(r) itself: what
//   its constructor points into is the object's own;
// - to_structural may return a reference;
// - display may return anything convertible to std::string_view;
// - is_structural_type of a class whose interface cannot be used is false,
//   not an error, and a template argument for a parameter of that type adds
//   no error of its own.
// Chapter 6: a call through a consteval function pointer held by a template
// parameter object.

#include <meta>
#include <string>
#include <string_view>

class SelfRef {
  int v_;
  const int *p_;
public:
  constexpr SelfRef(int x) : v_(x), p_(&v_) {}
  constexpr SelfRef(const SelfRef &o) : v_(o.v_), p_(&v_) {}
  constexpr int get() const { return *p_; }
};
template <> struct std::meta::structural_interface<SelfRef> {
  static constexpr int to_structural(const SelfRef &s) { return s.get(); }
  static constexpr SelfRef from_structural(int r) { return SelfRef(r); }
};
template <SelfRef S> struct TS { static constexpr int v = S.get(); };
static_assert(TS<SelfRef(4)>::v == 4);
static_assert(TS<SelfRef(4)>::v == TS<SelfRef(2 + 2)>::v);

class M {
  int v_;
public:
  constexpr M(int v) : v_(v) {}
  constexpr int v() const { return v_; }
};
constexpr int gi = 3;
template <> struct std::meta::structural_interface<M> {
  static constexpr const int &to_structural(const M &) { return gi; }
  static constexpr M from_structural(const int &r) { return M(r); }
};
template <M x> struct TM { static constexpr int v = x.v(); };
static_assert(TM<M(1)>::v == 3);

class Named {
  int v_;
public:
  constexpr Named(int v) : v_(v) {}
  constexpr int v() const { return v_; }
};
template <> struct std::meta::structural_interface<Named> {
  static constexpr int to_structural(const Named &n) { return n.v(); }
  static constexpr Named from_structural(int r) { return Named(r); }
  static constexpr const char *display(const Named &n) {
    return n.v() == 1 ? "one" : "other";
  }
};
static_assert(std::meta::display_string_of(std::meta::reflect_constant(Named(1))) == "one");

class A {
  int v_; // expected-note {{has a non-static data member that is not public}}
public:
  constexpr A(int v) : v_(v) {}
  constexpr int v() const { return v_; }
};
template <> struct std::meta::structural_interface<A> {
  static constexpr int to_structural(const A &a) { return a.v(); }
};
static_assert(!std::meta::is_structural_type(^^A));
template <A x> struct TA {}; // expected-error {{'std::meta::structural_interface<A>' has no static function 'from_structural' that can be called with a value of type 'int'}} \
                             // expected-error {{type 'A' of non-type template parameter is not a structural type}}
TA<A(1)> ta;

consteval int plus1(int x) { return x + 1; }
struct F { int (*f)(int); };
constexpr F f{plus1};
template <F X> int callF() { return X.f(1); }
template <auto X> int callA() { return X.f(1); }
int c = callF<f>();
int d = callA<f>();

// R may point into the argument while r is formed: here a std::string_view,
// itself structural by its interface, which copies the characters.
template <std::size_t N> class fixed_string {
  char data_[N]{};
public:
  constexpr fixed_string(const char (&s)[N]) { for (std::size_t i = 0; i < N; ++i) data_[i] = s[i]; }
  constexpr fixed_string(std::string_view s) { for (std::size_t i = 0; i < s.size() && i < N; ++i) data_[i] = s[i]; }
  constexpr std::string_view view() const { return {data_, N - 1}; }
};
template <std::size_t N> struct std::meta::structural_interface<fixed_string<N>> {
  static constexpr std::string_view to_structural(const fixed_string<N> &s) { return s.view(); }
  static constexpr fixed_string<N> from_structural(std::string_view v) { return fixed_string<N>(v); }
};
template <fixed_string S> struct Name { static constexpr std::size_t len = S.view().size(); };
static_assert(Name<"abc">::len == 3);

// A template argument converted to a view into a temporary: the conversion
// and to_structural are one evaluation; only r is checked. Also when R is
// itself structural by its interface.
template <std::string_view S> struct SV { static constexpr auto n = S.size(); };
static_assert(SV<std::string("a string much longer than any small buffer")>::n == 42);
static_assert(std::is_same_v<SV<std::string("abc")>, SV<"abc">>);

class ViewName {
  std::string_view v_;
public:
  constexpr ViewName(std::string_view v) : v_(v) {}
  constexpr std::string_view v() const { return v_; }
};
template <> struct std::meta::structural_interface<ViewName> {
  static constexpr std::string_view to_structural(const ViewName &n) { return n.v(); }
  static constexpr ViewName from_structural(std::string_view r) { return ViewName(r); }
};
class Outer {
  std::string_view v_;
public:
  constexpr Outer(std::string_view v) : v_(v) {}
  constexpr std::string_view v() const { return v_; }
};
template <> struct std::meta::structural_interface<Outer> {
  static constexpr ViewName to_structural(const Outer &o) { return ViewName(o.v()); }
  static constexpr Outer from_structural(ViewName r) { return Outer(r.v()); }
};
template <Outer O> struct OT { static constexpr auto n = O.v().size(); };
static_assert(OT<Outer(std::string("a string much longer than any small buffer"))>::n == 42);
static_assert(std::is_same_v<OT<Outer(std::string("abc"))>, OT<Outer("abc")>>);
template <ViewName N> struct VT { static constexpr auto n = N.v().size(); };
static_assert(VT<ViewName(std::string("abc"))>::n == 3);
