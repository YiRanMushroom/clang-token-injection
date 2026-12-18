// FIX-P-MSVC-XSTRING (spec 3a.2): with the option, the constructors of a kept
// member list are read at the definition for deduction guides; their default
// arguments and exception specifications, which may name members the read
// of the member list declares, are not errors there (the MSVC STL's
// basic_string() noexcept(is_nothrow_default_constructible_v<_Alty>)). And a
// lambda's 'static' specifier is not a static block: the member list of L is
// not kept, and its error is reported at the definition in both modes.
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -verify %s
template <class T> constexpr bool nd_v = true;
template <class A, class E> struct rebind { using type = A; };
template <class A, class E> using rebind_t = typename rebind<A, E>::type;

template <class E, class A> class S {
  using Al = rebind_t<A, E>;
public:
  S() noexcept(nd_v<Al>) {}
  constexpr S(int x, int y = sizeof(Al)) : v(x + y) {}
  int v = 0;
  consteval { }
};
S<char, int> s;
static_assert(noexcept(S<char, int>()));
static_assert(S<char, int>(1).v == 1 + sizeof(int));

template <class T> struct L {
  int f() { return [](int x) static { return x; }(1); }
  int g() { return [](int x) constexpr static { return x; }(2); }
  void h() { undeclared_zz(); } // expected-error {{use of undeclared identifier 'undeclared_zz'}}
};
