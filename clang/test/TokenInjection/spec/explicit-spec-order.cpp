// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -verify %s

// Spec 12.5: an explicit specialization must come before the first use that
// would have instantiated it implicitly; after such a use it is an error.
// Instantiating the enclosing class is not such a use for a member template's
// specialization that was not used yet.

#include <meta>
using namespace std::meta;
consteval decorator_result tag(info) { return keep(); }

template <class T> @tag struct B { };
B<int> bi;                                    // expected-note {{implicit instantiation first required here}}
template <> struct B<int> { };                // expected-error {{explicit specialization of 'B<int>' after instantiation}}

template <class T> struct F {
  template <class U> @tag struct MT { };
  template <class U> static constexpr U ft(U u) { return u; }
  template <class U> static constexpr U vt = U();
};

// Not used yet: instantiating F<char> is not a use of F<char>::MT<...>.
F<char> fc;
template <> template <class U> struct F<char>::MT { static constexpr int own = 1; };
template <> template <class U> constexpr U F<char>::ft(U) { return U(1); }
template <> template <class U> constexpr U F<char>::vt = U(2);
static_assert(F<char>::MT<int>::own == 1);
static_assert(F<char>::ft(0) == 1);
static_assert(F<char>::vt<int> == 2);

// Used: F<int>::MT<int>, F<int>::ft<int>, F<int>::vt<int> were instantiated.
F<int>::MT<int> fm;                           // expected-note {{implicit instantiation first required here}}
int fi = F<int>::ft(0);                       // expected-note {{implicit instantiation first required here}}
int vi = F<int>::vt<int>;                     // expected-note {{implicit instantiation first required here}}
template <> template <class U> struct F<int>::MT { };          // expected-error {{explicit specialization of 'MT' after instantiation}}
template <> template <class U> constexpr U F<int>::ft(U) { return U(); } // expected-error {{explicit specialization of 'ft' after instantiation}}
template <> template <class U> constexpr U F<int>::vt = U();   // expected-error {{explicit specialization of 'vt' after instantiation}}

// Only named, not instantiated: still fine.
F<long>::MT<int> *pm;
template <> template <class U> struct F<long>::MT { };
// An explicit specialization of one specialization does not count as a use.
template <> template <> struct F<short>::MT<int> { };
template <> template <class U> struct F<short>::MT { };
