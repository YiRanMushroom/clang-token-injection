// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Wno-unused-value -verify %s
//
// Ported from GCC g++.dg/reflect/init6.C (P4101 consteval-only values): the
// dg- directives are replaced by -verify expectations of Clang's diagnostics,
// which are on the lines of GCC's.




using info = decltype(^^int);

struct S {
  info i;
};

struct N {
  info i = ^^void;
};

S s1;
constinit S s2{};
constexpr S s3{^^int};

N n1; // expected-error {{'n1' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a reflection is a consteval-only value (subobject i)}}
constinit N n2; // expected-error {{'n2' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a reflection is a consteval-only value (subobject i)}}
constexpr N n3;

template<typename T>
struct X {
  T t;
};

X<info> x1;
constinit X<info> x2{};
constexpr X<info> x3{^^int};

void
g ()
{
  static constexpr S s{^^void};
  static constexpr X<info> x{^^void};
  static constexpr N n;
}
