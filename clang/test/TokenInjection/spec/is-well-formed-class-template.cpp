// Spec 2.7 (MACRO-8, class templates; both modes): is_well_formed in a block
// of a class template checks the tokens where queue_injection would put
// them, in the specialization: the template parameters are its arguments,
// and complete-class contexts (a default member initializer) are checked;
// try_queue_injection queues only the items that pass.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
#include <meta>
using std::meta::is_well_formed;
using std::meta::queue_injection;
using std::meta::reflect_constant;
template <class T> struct S {
  consteval {
    queue_injection(^^{
      static constexpr bool param = \(reflect_constant(is_well_formed(^^{ T x; })));
      static constexpr bool nested = \(reflect_constant(is_well_formed(^^{ typename T::nope y; })));
      static constexpr bool implicit = \(reflect_constant(is_well_formed(^^{ T::nope z; })));
      static constexpr bool init = \(reflect_constant(is_well_formed(^^{ int w = "str"; })));
      static constexpr bool plain = \(reflect_constant(is_well_formed(^^{ int u = 1; })));
    });
  }
};
struct N { using nope = int; };
static_assert(S<int>::param && !S<int>::nested && !S<int>::implicit);
static_assert(S<N>::param && S<N>::nested && S<N>::implicit);
static_assert(!S<int>::init && S<int>::plain);
template <class T> struct Q {
  consteval {
    (void)std::meta::try_queue_injection(
        {^^{ int bad = "str"; }, ^^{ static constexpr int ok = 1; }});
  }
};
static_assert(Q<int>::ok == 1);
template <class C> concept HasBad = requires { C::bad; };
static_assert(!HasBad<Q<int>>);
