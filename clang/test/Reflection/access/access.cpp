// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter

// Access contexts (G4): access_context::current() / unprivileged() /
// unchecked() / via(), is_accessible, is_public / is_protected / is_private,
// has_inaccessible_*, and the access filtering of the member queries. The
// resource <meta> without a standard library (no vector<info> queries: the
// members are taken from __builtin_meta_members_gather directly).

#include <meta>

using std::meta::access_context;
using std::meta::info;
using size_t = __SIZE_TYPE__;

enum : unsigned { Members, Bases, Statics, Nonstatics, Subobjects };

consteval size_t count(info r, unsigned q, access_context ctx) {
  return __builtin_meta_members_gather(nullptr, 0, r, q, ctx.scope(),
                                       ctx.designating_class());
}
// The i-th reflection of the query, unchecked.
consteval info nth(info r, unsigned q, size_t i) {
  size_t n = count(r, q, access_context::unchecked());
  info *p = new info[n];
  (void)__builtin_meta_members_gather(p, n, r, q, info{}, info{});
  info x = p[i];
  delete[] p;
  return x;
}

class C {
  int priv;
protected:
  int prot;
public:
  int pub;

  // current() in a member function: the members of C are accessible.
  static consteval bool check(info m) {
    return std::meta::is_accessible(m, access_context::current());
  }
  static consteval info scope() { return access_context::current().scope(); }
  static consteval size_t visible() {
    return count(^^C, Nonstatics, access_context::current());
  }
  friend consteval size_t friend_visible();
};
consteval size_t friend_visible() {
  return count(^^C, Nonstatics, access_context::current());
}

constexpr info priv = nth(^^C, Nonstatics, 0);
constexpr info prot = nth(^^C, Nonstatics, 1);
constexpr info pub = nth(^^C, Nonstatics, 2);

// The access specifiers.
static_assert(std::meta::is_private(priv));
static_assert(std::meta::is_protected(prot));
static_assert(std::meta::is_public(pub));
static_assert(!std::meta::is_public(priv));
static_assert(!std::meta::is_public(^^int));
static_assert(!std::meta::is_public(^^::));

// The scope of current().
static_assert(access_context::current().scope() == ^^::);
static_assert(C::scope() == ^^C::scope);
namespace N {
constexpr info here = access_context::current().scope();
}
static_assert(N::here == ^^N);

// From C, from a friend, from outside.
static_assert(C::check(priv));
static_assert(C::check(prot));
static_assert(C::visible() == 3);
static_assert(friend_visible() == 3);
static_assert(!std::meta::is_accessible(priv, access_context::current()));
static_assert(!std::meta::is_accessible(prot, access_context::current()));
static_assert(std::meta::is_accessible(pub, access_context::current()));
static_assert(!std::meta::is_accessible(priv, access_context::unprivileged()));
static_assert(std::meta::is_accessible(priv, access_context::unchecked()));
static_assert(count(^^C, Nonstatics, access_context::current()) == 1);
static_assert(count(^^C, Nonstatics, access_context::unchecked()) == 3);
// Not class members: always accessible.
static_assert(std::meta::is_accessible(^^int, access_context::unprivileged()));
static_assert(std::meta::is_accessible(^^N, access_context::unprivileged()));

// current() as a default argument is the caller's.
consteval bool accessible(info m, access_context ctx = access_context::current()) {
  return std::meta::is_accessible(m, ctx);
}
struct Friendly;
class F {
  int secret;
  friend struct Friendly;
};
constexpr info secret = nth(^^F, Nonstatics, 0);
struct Friendly {
  static consteval bool sees() { return accessible(secret); }
};
static_assert(Friendly::sees());
static_assert(!accessible(secret));

// A protected member through a derived class (via). Inside D, the name prot
// finds the member C::prot, so the reflection is named with a leading ::.
struct D : C {
  static consteval bool sees_prot_via_d() {
    return std::meta::is_accessible(::prot,
                                    access_context::current().via(^^D));
  }
};
static_assert(D::sees_prot_via_d());

// Bases.
struct E : private C, public F {};
constexpr info baseC = nth(^^E, Bases, 0);
constexpr info baseF = nth(^^E, Bases, 1);
static_assert(std::meta::is_private(baseC));
static_assert(std::meta::is_public(baseF));
static_assert(!std::meta::is_accessible(baseC, access_context::current()));
static_assert(std::meta::is_accessible(baseF, access_context::current()));
static_assert(count(^^E, Bases, access_context::current()) == 1);
static_assert(std::meta::has_inaccessible_bases(^^E, access_context::current()));
static_assert(!std::meta::has_inaccessible_bases(^^E, access_context::unchecked()));
static_assert(std::meta::has_inaccessible_nonstatic_data_members(
    ^^C, access_context::current()));
static_assert(!std::meta::has_inaccessible_nonstatic_data_members(
    ^^C, access_context::unchecked()));
static_assert(std::meta::has_inaccessible_subobjects(^^E,
                                                     access_context::current()));

// In a consteval block, the class being defined is accessible.
class G {
  int a;
  int b;
  consteval {
    static_assert(count(^^G, Nonstatics, access_context::current()) == 2);
  }
};

// via() requires a complete class type.
struct Incomplete;
static_assert(access_context::unprivileged().via(^^int).scope() == ^^::); // expected-error {{not an integral constant expression}} \
  // expected-note@__meta/access.h:* {{expected a reflection of a complete class type, but got a type}} \
  // expected-note {{in call to}}
static_assert(access_context::unprivileged().via(^^Incomplete).scope() == ^^::); // expected-error {{not an integral constant expression}} \
  // expected-note@__meta/access.h:* {{expected a reflection of a complete class type, but got a type}} \
  // expected-note {{in call to}}
static_assert(access_context::unprivileged().via(info{}).scope() == ^^::);
