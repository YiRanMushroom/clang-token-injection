// Converted from gcc/testsuite/g++.dg/decorators/set-initializer-spec.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections %s -o %t
// RUN: %t
// std::meta::set_initializer on members of class template specializations:
// the decorators of a member of a class template run per specialization
// while it is instantiated; the new tokens of a non-static data member
// (its default member initializer) or of a static data member are parsed
// as that specialization's initializer with the names of the template
// parameters bound; initializer_tokens_of gives the template's written
// initializer.  Several specializations get different initializers;
// partial specializations; static data members defined outside the class;
// member variable templates decorated after their template-head.

#include <meta>
#include <type_traits>

using info = std::meta::info;
using namespace std::meta;

consteval bool same(token_sequence a, token_sequence b) { return a == b; }

// The wrap idiom, per specialization: the size of the type is added.
template <class T>
consteval decorator_result plus_size(info v) {
  if (!is_open(v)) throw "closed";
  auto old = initializer_tokens_of(v);
  if (old.size() < 2 || old[0] != ^^{ = }[0]) throw "not = e";
  token_sequence e;
  for (std::size_t i = 1; i < old.size(); ++i)
    e += token_sequence{old[i]};
  set_initializer(v, ^^{ = (\tokens(e)) + sizeof(T) * 100 });
  return keep();
}

// Different initializers for different specializations.
consteval decorator_result by_type(info v) {
  info cls = parent_of(v);
  if (template_arguments_of(cls)[0] == ^^int)
    set_initializer(v, ^^{ { 1 } });
  else if (template_arguments_of(cls)[0] == ^^char)
    set_initializer(v, ^^{ = N * 2 });
  else
    set_initializer(v, ^^{ });
  return keep();
}

consteval decorator_result from_tparm(info v) {
  set_initializer(v, ^^{ = static_cast<T>(N + 0.5) });
  return keep();
}

consteval decorator_result checked(info v) {
  if (!same(initializer_tokens_of(v), ^^{ = sizeof(T) })) throw "tokens";
  return keep();
}

template <class T, int N = 5>
struct Box {
  @plus_size<T> int a = 1;
  @by_type int b = 7;
  @from_tparm T c;
  @plus_size<T> static constexpr int sa = 2;
  @by_type static inline int sb = 9;
  @checked static constexpr int sc = sizeof(T);
  @plus_size<T> static const int sd;
};
template <class T, int N>
const int Box<T, N>::sd = 3;

consteval decorator_result from_partial(info v) {
  if (!same(initializer_tokens_of(v), ^^{ = 0 })) throw "partial tokens";
  set_initializer(v, ^^{ = T(sizeof(T *) - sizeof(T) + 3) });
  return keep();
}

template <class T>
struct Box<T *, 3> {
  @from_partial T c = 0;
};

// The template's initializer is not substituted for a specialization that
// got its own (here it would be ill-formed).
consteval decorator_result no_value(info v) {
  if (template_arguments_of(parent_of(v))[0] == ^^int)
    set_initializer(v, ^^{ = -1 });
  return keep();
}
template <class T>
struct Q {
  @no_value static constexpr int z = T::value;
};
struct HasValue { static constexpr int value = 3; };
static_assert(Q<int>::z == -1);
static_assert(Q<HasValue>::z == 3);

static_assert(Box<int>::sa == 402);
static_assert(Box<char>::sa == 102);
static_assert(Box<int>::sc == sizeof(int));

// A member variable template decorated after its template-head: per
// specialization of the member template.
consteval decorator_result twice(info v) {
  auto old = initializer_tokens_of(v);
  token_sequence e;
  for (std::size_t i = 1; i < old.size(); ++i)
    e += token_sequence{old[i]};
  set_initializer(v, ^^{ = U(2) * \tokens(e) });
  return keep();
}

struct H {
  template <class U> @twice static constexpr U vt = 21;
  // Decorated before its template-head: the template's initializer.
  @twice template <class U> static constexpr U wt = 4;
};
static_assert(H::vt<int> == 42);
static_assert(H::vt<long> == 42L);
static_assert(H::wt<int> == 8);

int main() {
  Box<int> bi;
  Box<char> bc;
  Box<double> bd;
  if (bi.a != 401 || bc.a != 101 || bd.a != 801)
    __builtin_abort();
  if (bi.b != 1 || bc.b != 10)
    __builtin_abort();
  if (bi.c != 5 || bc.c != 5 || bd.c != 5.5)
    __builtin_abort();
  if (Box<int>::sb != 1 || Box<char>::sb != 10 || Box<double>::sb != 0)
    __builtin_abort();
  if (Box<int>::sd != 403 || Box<char>::sd != 103)
    __builtin_abort();
  Box<long *, 3> bp;
  if (bp.c != 3)
    __builtin_abort();
}
