// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// recon/spec/archive/behavior-restrictive.md 3a.1 by default: a base that add_base adds in a template's block is
// dependent exactly when the argument of add_base depends on a template parameter, as a written base is. The
// argument is followed through the functions the block calls: a helper's argument depends on a template parameter
// when the parameters of the helper it reads are given one by the block, also through local variables.
#include <meta>
using namespace std::meta;
template <class T> struct B { int base_v = 1; };
struct Fixed { int fixed_v = 2; };
struct Other { int other_v = 3; };

// The block depends on T (it names the class), the helper's argument does not: an ordinary base.
consteval void add_fixed(info c) { add_base(c, ^^Fixed); }
template <class T> struct A {
  consteval { add_fixed(^^A); }
  consteval { queue_injection(^^{ int g() { return fixed_v; } }); }
};
int a = A<int>{}.g();

// The helper adds what the block gives it: dependent when the block gives B<T>, not when it gives Other.
consteval void add_given(info c, info b) {
  info base = b;
  add_base(c, base);
}
template <class T> struct G {
  consteval { add_given(^^G, ^^B<T>); }
  consteval { add_given(^^G, ^^Other); }
  consteval { queue_injection(^^{ int bad() { return base_v; } int good() { return other_v + this->base_v; } }); }
};
int g1 = G<int>{}.good();
int g2 = G<int>{}.bad(); // expected-error@-3 {{explicit qualification required to use member 'base_v' from dependent base class}}

// A local variable of the block that depends on T.
template <class T> struct L {
  consteval {
    info b = ^^B<T>;
    add_base(^^L, b);
  }
  consteval { queue_injection(^^{ int bad() { return base_v; } }); }
};
int l = L<int>{}.bad(); // expected-error@-2 {{explicit qualification required to use member 'base_v' from dependent base class}}

// Two levels of helpers, the outer one given a fixed base.
consteval void outer(info c, info b) { add_given(c, b); }
template <class T> struct O {
  consteval { outer(^^O, ^^Other); }
  consteval { queue_injection(^^{ int g() { return other_v; } }); }
};
int o = O<int>{}.g();
