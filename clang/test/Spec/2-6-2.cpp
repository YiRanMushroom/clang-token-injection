// recon/spec/behavior.md 2.6, example 2: in a template a (consteval { }) block runs when the compiler reaches
// it, at the definition, once; its tokens are ordinary template code and nothing waits; an expression that
// depends on a template parameter is an error in it; work that needs the parameter goes into a plain block.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;

template <class T>
struct S {
  (consteval { queue_injection(^^{ T value; int count = 0; }); })     // OK: runs once, at the definition
  int get() { return count; }                                         // OK: count is declared above
  int twice();

  (consteval { if (size_of(^^T) > 4) queue_injection(^^{ int big; }); })   // expected-error {{'^^T' is not a constant expression: 'T' is a template parameter}}
  // error: '^^T' is not a constant expression: 'T' is a template parameter

  (consteval { queue_injection(^^{                                    // OK: the plain block is injected now
     consteval { if (size_of(^^T) > 4) queue_injection(^^{ int big; });        // and runs for each S<T>
                 else                  queue_injection(^^{ int small; }); }
  }); })
};
template <class T> int S<T>::twice() { return 2 * count; }             // OK

static_assert(__is_same(decltype(S<int>::value), int) && __is_same(decltype(S<double>::value), double));
static_assert(__is_same(decltype(S<int>::count), int));
static_assert(__is_same(decltype(&S<int>::get), int (S<int>::*)()));
static_assert(__is_same(decltype(S<int>::small), int));     // sizeof(int) is not above 4
static_assert(__is_same(decltype(S<double>::big), int));    // sizeof(double) is
int use() { S<int> s{}; s.count = 3; return s.get() + s.twice(); }

// Added: "once". A second run would declare once_ns::ran again.
namespace once_ns { }
template <class T> struct Once {
  (consteval { queue_injection(^^once_ns, ^^{ int ran; }); })
  T v;
};
Once<int> o1;
Once<long> o2;
int *ran = &once_ns::ran;

// Added (spec 2.6): the error is for a dependent expression the block contains, also on a path that is not taken.
template <class T> struct NotTaken {
  (consteval { if (false) { auto s = size_of(^^T); } queue_injection(^^{ int ok; }); })   // expected-error {{'^^T' is not a constant expression: 'T' is a template parameter}}
};

// Added: the wording for a non-type parameter, a type, and an expression that names no parameter.
template <class T, int N> struct Named {
  (consteval { for (int i = 0; i < N; ++i) queue_injection(^^{ ; }); })   // expected-error {{'N' is not a constant expression: 'N' is a template parameter}}
  (consteval { T x{}; })                                                  // expected-error {{'T' is not a constant expression: 'T' is a template parameter}}
};
template <class T> void unnamed(T t) {
  (consteval { auto n = sizeof(t); })                                     // expected-error {{'t' is not a constant expression: its type depends on a template parameter}}
}

// Added: a template parameter written in a token literal is only a token.
template <class T> struct Lit {
  (consteval { queue_injection(^^{ T *p = nullptr; static constexpr int size = sizeof(T); }); })
};
static_assert(Lit<char>::size == 1 && Lit<long long>::size == sizeof(long long));
