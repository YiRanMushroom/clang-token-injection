// Converted from gcc/testsuite/g++.dg/token-reflections/member-initializers.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// project extension X1 — member_initializers_of(body): one (what is initialized, initializer tokens) pair per mem-initializer, in source order

#include <cstddef>
#include <meta>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

struct Base { constexpr Base(int) {} };
template <class T> struct TBase { constexpr TBase(T) {} };

struct S : Base, TBase<int> {
  int a, b;
  constexpr S() : Base(0), TBase<int>(0), a(1), b{2} {}
  constexpr S(int v) : S() { a = v; }                 // delegating to S()
  // clang: -Wunused-value is on by default.
  constexpr S(int x, int y) : Base{x}, TBase<int>{y}, a(x + y), b((x, y)) { int unused = 0; (void)unused; } // expected-warning {{left operand of comma operator has no effect}}
  constexpr S(char c) : S(c, 1) { }                   // delegating to S(int, int)
  constexpr S(long) noexcept(true) : Base(2), TBase(2), a(), b() {}
  S(double);                                          // defined out of class below
  constexpr S(float, int = 3) try : b(5), a(later), TBase<int>(3), Base(3) {} catch (...) {}
  static constexpr int later = 3;
};
S::S(double d) : Base(9), TBase<int>(9), a(static_cast<int>(d)), b(0) {}

consteval std::meta::info ctor(std::meta::info cls, std::meta::info first_param_type, std::size_t arity) {
  for (auto m : members_of(cls, std::meta::access_context::unchecked())) {
    if (!is_constructor(m) || !is_user_provided(m)) continue;
    auto ps = parameters_of(m);
    if (ps.size() != arity) continue;
    if (arity == 0 || type_of(ps[0]) == first_param_type) return m;
  }
  throw "no such constructor";
}
consteval auto inits(std::meta::info c) { return member_initializers_of(function_body_of(c)); }

static_assert(std::is_same_v<decltype(member_initializers_of(function_body_of(ctor(^^S, ^^void, 0)))),
			     std::vector<std::pair<std::meta::info, std::meta::token_sequence>>>);

// Bases give the type, members the member; the tokens keep ( ) or { }.
static_assert(inits(ctor(^^S, ^^void, 0)).size() == 4);
static_assert(inits(ctor(^^S, ^^void, 0))[0].first == ^^Base);
static_assert(inits(ctor(^^S, ^^void, 0))[0].second == ^^{ (0) });
static_assert(inits(ctor(^^S, ^^void, 0))[1].first == ^^TBase<int>);
static_assert(inits(ctor(^^S, ^^void, 0))[1].second == ^^{ (0) });
static_assert(inits(ctor(^^S, ^^void, 0))[2].first == ^^S::a);
static_assert(inits(ctor(^^S, ^^void, 0))[2].second == ^^{ (1) });
static_assert(inits(ctor(^^S, ^^void, 0))[3].first == ^^S::b);
static_assert(inits(ctor(^^S, ^^void, 0))[3].second == ^^{ {2} });

// A delegating constructor: the constructor that the delegation selects.
static_assert(inits(ctor(^^S, ^^int, 1)).size() == 1);
static_assert(inits(ctor(^^S, ^^int, 1))[0].first == ctor(^^S, ^^void, 0));
static_assert(inits(ctor(^^S, ^^int, 1))[0].first != ^^S);
static_assert(is_constructor(inits(ctor(^^S, ^^int, 1))[0].first));
static_assert(inits(ctor(^^S, ^^int, 1))[0].second == ^^{ () });
static_assert(inits(ctor(^^S, ^^char, 1))[0].first == ctor(^^S, ^^int, 2));
static_assert(inits(ctor(^^S, ^^char, 1))[0].second == ^^{ (c, 1) });

static_assert(inits(ctor(^^S, ^^int, 2))[0].second == ^^{ {x} });
static_assert(inits(ctor(^^S, ^^int, 2))[1].second == ^^{ {y} });
static_assert(inits(ctor(^^S, ^^int, 2))[2].second == ^^{ (x + y) });
static_assert(inits(ctor(^^S, ^^int, 2))[3].second == ^^{ ((x, y)) });
// A base named by its injected-class-name / with deduced arguments.
static_assert(inits(ctor(^^S, ^^long, 1))[1].first == ^^TBase<int>);
static_assert(inits(ctor(^^S, ^^long, 1))[2].second == ^^{ () });
// Defined out of class.
static_assert(inits(ctor(^^S, ^^double, 1)).size() == 4);
static_assert(inits(ctor(^^S, ^^double, 1))[2].first == ^^S::a);
static_assert(inits(ctor(^^S, ^^double, 1))[2].second == ^^{ (static_cast<int>(d)) });
// function-try-block; source order, not initialization order.
static_assert(inits(ctor(^^S, ^^float, 2))[0].first == ^^S::b);
static_assert(inits(ctor(^^S, ^^float, 2))[1].first == ^^S::a);
static_assert(inits(ctor(^^S, ^^float, 2))[1].second == ^^{ (later) });
static_assert(inits(ctor(^^S, ^^float, 2))[3].first == ^^Base);

// No ctor-initializer, and non-constructors: empty.
struct Plain {
  int v;
  constexpr Plain() { v = 1; }
  constexpr Plain(int) try { v = 2; } catch (...) {}
  void f() { }
};
static_assert(inits(ctor(^^Plain, ^^void, 0)).empty());
static_assert(inits(ctor(^^Plain, ^^int, 1)).empty());
static_assert(inits(^^Plain::f).empty());

// A pack expansion in a constructor of a specialization: one entry per
// expanded base, each with the pattern's initializer tokens (no `...').
struct A { constexpr A(int = 0) {} };
struct B { constexpr B(int = 0) {} };
template <class... Bases>
struct Mixed : Bases... {
  int m;
  template <class... Args>
  constexpr Mixed(Args... args) : Bases(args...)..., m{1} {}
  constexpr Mixed(char) : m(2), Bases()... {}
};
static_assert(inits(ctor(^^Mixed<A, B>, ^^char, 1)).size() == 3);
static_assert(inits(ctor(^^Mixed<A, B>, ^^char, 1))[0].first == ^^Mixed<A, B>::m);
static_assert(inits(ctor(^^Mixed<A, B>, ^^char, 1))[1].first == ^^A);
static_assert(inits(ctor(^^Mixed<A, B>, ^^char, 1))[1].second == ^^{ () });
static_assert(inits(ctor(^^Mixed<A, B>, ^^char, 1))[2].first == ^^B);
static_assert(inits(ctor(^^Mixed<A, B>, ^^char, 1))[2].second == ^^{ () });
// An empty pack: no entry.
static_assert(inits(ctor(^^Mixed<>, ^^char, 1)).size() == 1);
static_assert(inits(ctor(^^Mixed<>, ^^char, 1))[0].first == ^^Mixed<>::m);
static_assert(inits(ctor(^^Mixed<>, ^^char, 1))[0].second == ^^{ (2) });
// The constructor template, asked as a template and as a specialization.
consteval std::meta::info ctor_template(std::meta::info cls) {
  for (auto m : members_of(cls, std::meta::access_context::unchecked()))
    if (is_constructor_template(m)) return m;
  throw "no constructor template";
}
static_assert(inits(ctor_template(^^Mixed<A, B>)).size() == 3);
static_assert(inits(ctor_template(^^Mixed<A, B>))[0].first == ^^A);
static_assert(inits(ctor_template(^^Mixed<A, B>))[0].second == ^^{ (args...) });
static_assert(inits(ctor_template(^^Mixed<A, B>))[1].first == ^^B);
static_assert(inits(ctor_template(^^Mixed<A, B>))[1].second == ^^{ (args...) });
static_assert(inits(ctor_template(^^Mixed<A, B>))[2].first == ^^Mixed<A, B>::m);
static_assert(inits(ctor_template(^^Mixed<A, B>))[2].second == ^^{ {1} });
static_assert(inits(ctor_template(^^Mixed<>)).size() == 1);
static_assert(inits(substitute(ctor_template(^^Mixed<B, A>), {^^int})).size() == 3);
static_assert(inits(substitute(ctor_template(^^Mixed<B, A>), {^^int}))[0].first == ^^B);

// Templates: members are those of the class the constructor belongs to; a
// dependent base is the base of that class, with the tokens of the pattern.
// The constructor's definition does not have to be instantiated.
template <class T>
struct Box : Base, TBase<T> {
  T value;
  constexpr Box() : Base(1), TBase<T>(T()), value(T(2)) { }
  constexpr Box(int) : Box() { }
};
static_assert(inits(ctor(^^Box<long>, ^^void, 0)).size() == 3);
static_assert(inits(ctor(^^Box<long>, ^^void, 0))[0].first == ^^Base);
static_assert(inits(ctor(^^Box<long>, ^^void, 0))[1].first == ^^TBase<long>);
static_assert(inits(ctor(^^Box<long>, ^^void, 0))[1].second == ^^{ (T()) });
static_assert(inits(ctor(^^Box<long>, ^^void, 0))[2].first == ^^Box<long>::value);
static_assert(inits(ctor(^^Box<long>, ^^void, 0))[2].second == ^^{ (T(2)) });
// A base named through a dependent typedef, a partial specialization.
template <class T> struct Wrapper : TBase<T> {
  using base_type = TBase<T>;
  Wrapper() : base_type{T()} { T::never_instantiated(); }
};
template <class T> struct Wrapper<T*> : TBase<T>, Base {
  Wrapper() : TBase<T>(T()), Base(0) { }
};
static_assert(inits(ctor(^^Wrapper<int>, ^^void, 0))[0].first == ^^TBase<int>);
static_assert(inits(ctor(^^Wrapper<int>, ^^void, 0))[0].second == ^^{ {T()} });
static_assert(inits(ctor(^^Wrapper<char*>, ^^void, 0)).size() == 2);
static_assert(inits(ctor(^^Wrapper<char*>, ^^void, 0))[0].first == ^^TBase<char>);
static_assert(inits(ctor(^^Wrapper<char*>, ^^void, 0))[0].second == ^^{ (T()) });
static_assert(inits(ctor(^^Wrapper<char*>, ^^void, 0))[1].first == ^^Base);
// A delegation in a class template: the target constructor of the
// specialization.  The delegating constructor's definition is instantiated
// by the query if it has not been yet.
static_assert(inits(ctor(^^Box<long>, ^^int, 1))[0].first == ctor(^^Box<long>, ^^void, 0));
static_assert(inits(ctor(^^Box<long>, ^^int, 1))[0].second == ^^{ () });
constexpr Box<short> used(1);
static_assert(inits(ctor(^^Box<short>, ^^int, 1))[0].first == ctor(^^Box<short>, ^^void, 0));
static_assert(inits(ctor(^^Box<short>, ^^int, 1))[0].first != ctor(^^Box<long>, ^^void, 0));

// A constructor template asked as a template is a pattern: the target is
// known only for a specialization of it.
struct Del {
  int d;
  constexpr Del() : d(0) {}
  constexpr Del(int, int) : d(2) {}
  template <class U> constexpr Del(U) : Del() {}
  template <class U> constexpr Del(U u, char) : Del(u, u) {}   // only valid for some U
};
consteval std::meta::info ctor_template_n(std::meta::info cls, std::size_t n) {
  for (auto m : members_of(cls, std::meta::access_context::unchecked()))
    if (is_constructor_template(m) && --n == 0) return m;      // the n-th, in declaration order
  throw "no constructor template";
}
consteval bool target_unknown(std::meta::info c) {
  try { (void)member_initializers_of(function_body_of(c)); return false; }
  catch (const std::meta::exception&) { return true; }
}
static_assert(target_unknown(ctor_template_n(^^Del, 1)));
static_assert(target_unknown(ctor_template_n(^^Del, 2)));
static_assert(!target_unknown(substitute(ctor_template_n(^^Del, 1), {^^long})));
static_assert(inits(substitute(ctor_template_n(^^Del, 1), {^^long}))[0].first == ctor(^^Del, ^^void, 0));
static_assert(inits(substitute(ctor_template_n(^^Del, 2), {^^int}))[0].first == ctor(^^Del, ^^int, 2));
// clang: an escaping exception is the error of the constant expression (the
// initializer of the constexpr variable); the uncaught exception is a note.
constexpr auto pattern = member_initializers_of(function_body_of(ctor_template_n(^^Del, 1)));  // expected-error {{must be initialized by a constant expression}} expected-note@*:* {{known only at instantiation}}
