// Converted from gcc/testsuite/g++.dg/token-injection/add-base-basic.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// add_base: a base appended to a class from a consteval block in its body is a direct base at once: bases_of in the class and after, lookup from members declared later, member function bodies, NSDMIs and default arguments (parsed at completion), derived-to-base conversions; the returned reflection is the new direct base relationship; members declared before the addition keep what they found

#include <meta>
using namespace std::meta;

constexpr auto ctx = access_context::unchecked();

using type = long;
struct HasType {
  using type = short;
  int hb = 5;
  int get() const { return hb; }
  static constexpr int k = 3;
};
struct Plain { int p = 11; };

struct S : Plain {
  type before;			// ::type, found before the base was added
  consteval {
    if (bases_of(^^S, ctx).size() != 1)
      throw "one base";
    info r = add_base(^^S, ^^HasType);
    if (r != bases_of(^^S, ctx)[1] || type_of(r) != ^^HasType
	|| parent_of(r) != ^^S || !is_public(r) || is_virtual(r))
      throw "the new base";
  }
  static_assert(bases_of(^^S, ctx).size() == 2);
  type after;			// HasType::type
  int arr[k];			// HasType::k
  int nsdmi = hb + 1;		// parsed at completion
  int body() const { return get() + hb + p; }
  int defarg(int x = k) const { return x; }
};

static_assert(type_of(^^S::before) == ^^long);
static_assert(type_of(^^S::after) == ^^short);
static_assert(sizeof(S::arr) == 3 * sizeof(int));
static_assert(bases_of(^^S, ctx).size() == 2);
static_assert(type_of(bases_of(^^S, ctx)[0]) == ^^Plain);
static_assert(type_of(bases_of(^^S, ctx)[1]) == ^^HasType);
static_assert(std::is_base_of_v<HasType, S>);

// A base description is a value; display_string_of names it.
constexpr info d = define_base(^^HasType, {.access = access_kind::private_});
static_assert(d == define_base(^^HasType, {.access = access_kind::private_}));
static_assert(d != define_base(^^HasType));
static_assert(display_string_of(d) == "<base description of HasType>");

// A class-key class: a type passed directly is still a public base.
class C {
  consteval { add_base(^^C, ^^HasType); }
public:
  int f() { return hb; }
};
static_assert(is_public(bases_of(^^C, ctx)[0]));

int take(const HasType &h) { return h.hb; }

int main() {
  S s;
  if (s.nsdmi != 6 || s.body() != 21 || s.defarg() != 3)
    __builtin_abort();
  HasType &h = s;
  Plain &p = s;
  if (take(s) != 5 || h.hb != 5 || p.p != 11)
    __builtin_abort();
  C c;
  if (c.f() != 5 || take(c) != 5)
    __builtin_abort();
}
