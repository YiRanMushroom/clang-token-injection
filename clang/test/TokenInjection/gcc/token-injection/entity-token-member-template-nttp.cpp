// Converted from gcc/testsuite/g++.dg/token-injection/entity-token-member-template-nttp.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support %s -o %t
// RUN: %t
// An entity token ^^\(r) for a member function template of a class
// template specialization, used as an std::meta::info template argument in
// an injected function template.  When the member template was variadic
// (std::vector<int>::emplace_back), its reflection was substituted with the
// null arguments of the non-dependent expression and the compiler crashed in
// retrieve_specialization.
#include <meta>
#include <vector>

template <class T> struct V {
  template <class U> void e(U) {}
  template <class... U> void v(U...) {}
  template <class U> void o(U);
};
template <class T> template <class U> void V<T>::o(U) {}

consteval std::meta::info
member (std::meta::info c, std::string_view n)
{
  for (std::meta::info m : members_of(c, std::meta::access_context::unchecked()))
    if (has_identifier(m) && identifier_of(m) == n) return m;
  return {};
}

std::string_view got;
bool got_vlong;

#define BODY							\
  template <std::meta::info R> void h() {			\
    static constexpr std::string_view n = identifier_of(R);	\
    got = n;							\
    static constexpr bool vl = parent_of(R) == ^^V<long>;	\
    got_vlong = vl;						\
  }

// Hand-written.
struct S0 : V<int> {
  BODY
  template <class... A> void k(A&&...) { this->h<^^V<int>::v>(); }
};

// Injected function templates.
struct S1 : V<int> {
  BODY
  consteval {
    queue_injection(^^{ template <class... A> void ke(A&&...) { this->h<(\(std::meta::reflect_constant(member(^^V<int>, "e"))))>(); } });
    queue_injection(^^{ template <class... A> void kv(A&&...) { this->h<(\(std::meta::reflect_constant(member(^^V<int>, "v"))))>(); } });
    queue_injection(^^{ template <class... A> void ko(A&&...) { this->h<(\(std::meta::reflect_constant(member(^^V<int>, "o"))))>(); } });
  }
};

// The original case: std::vector<int>::emplace_back, defined outside the
// class; and the same call from a non-template.
struct S2 : std::vector<int> {
  BODY
  consteval {
    queue_injection(^^{ template <class... A> void k(A&&...) { this->h<(\(std::meta::reflect_constant(member(^^std::vector<int>, "emplace_back"))))>(); } });
    queue_injection(^^{ void n() { this->h<(\(std::meta::reflect_constant(member(^^std::vector<int>, "emplace_back"))))>(); } });
  }
};

// Injected into a class template specialization.
template <class T> struct W : V<T> {
  BODY
  consteval {
    queue_injection(^^{ template <class... A> void k(A&&...) { this->h<(\(std::meta::reflect_constant(member(^^V<T>, "v"))))>(); } });
  }
};

int
main ()
{
  S0 s0;
  s0.k(1);
  if (got != "v") __builtin_abort ();
  S1 s1;
  s1.ke(1);
  if (got != "e") __builtin_abort ();
  s1.kv(1, 2);
  if (got != "v") __builtin_abort ();
  s1.ko();
  if (got != "o") __builtin_abort ();
  S2 s2;
  got = "";
  s2.k(1);
  if (got != "emplace_back") __builtin_abort ();
  got = "";
  s2.n();
  if (got != "emplace_back") __builtin_abort ();
  W<long> w;
  w.k();
  if (got != "v" || !got_vlong) __builtin_abort ();
}
