// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter

// The members, scopes and templates builtins (G3): type_of, parent_of,
// has_parent, dealias, template_of, has_template_arguments, and the native
// gather behind members_of, bases_of, static_data_members_of,
// nonstatic_data_members_of, subobjects_of, enumerators_of and
// template_arguments_of (queries 0-6, clang::meta::MemberQuery).

using info = decltype(^^int);
using size_t = __SIZE_TYPE__;

enum : unsigned { Members, Bases, Statics, Nonstatics, Subobjects, Enumerators,
                  TArgs };

// The two calls <meta> makes: the count, then the reflections.
consteval size_t count(info r, unsigned q) {
  return __builtin_meta_members_gather(nullptr, 0, r, q, info{}, info{});
}
consteval info nth(info r, unsigned q, size_t i) {
  size_t n = count(r, q);
  info *p = new info[n];
  (void)__builtin_meta_members_gather(p, n, r, q, info{}, info{});
  info x = p[i];
  delete[] p;
  return x;
}

struct B1 { int b; };
struct B2 {};
struct S : B1, private B2 {
  int a;
  static int s;
  void f();
  using T = int;
  struct N {};
  template <class> void g();
  int : 3;
  enum E { e1, e2 };
};

// Members in declaration order (the implicit special members follow).
static_assert(nth(^^S, Members, 0) == ^^S::a);
static_assert(nth(^^S, Members, 1) == ^^S::s);
static_assert(nth(^^S, Members, 2) == ^^S::f);
static_assert(nth(^^S, Members, 3) == ^^S::T);
static_assert(nth(^^S, Members, 4) == ^^S::N);
static_assert(nth(^^S, Members, 5) == ^^S::g);
static_assert(nth(^^S, Members, 7) == ^^S::E);
static_assert(count(^^S, Members) > 8);
// An alias of the class gives the same members.
using SA = S;
static_assert(count(^^SA, Members) == count(^^S, Members));

// A class with all special members declared has no implicit ones.
struct P {
  P();
  P(const P &);
  P(P &&);
  P &operator=(const P &);
  P &operator=(P &&);
  ~P();
  int x, y;
};
static_assert(count(^^P, Members) == 8);

// Data members: the unnamed bit-field is not a member, so not a non-static
// data member (it is listed by members_of only).
static_assert(count(^^S, Statics) == 1);
static_assert(nth(^^S, Statics, 0) == ^^S::s);
static_assert(count(^^S, Nonstatics) == 1);
static_assert(nth(^^S, Nonstatics, 0) == ^^S::a);

// Bases (unchecked: the private one too), and subobjects.
static_assert(count(^^S, Bases) == 2);
static_assert(__builtin_meta_type_of(nth(^^S, Bases, 0)) == ^^B1);
static_assert(__builtin_meta_type_of(nth(^^S, Bases, 1)) == ^^B2);
static_assert(__builtin_meta_parent_of(nth(^^S, Bases, 1)) == ^^S);
static_assert(count(^^S, Subobjects) == 3);
static_assert(nth(^^S, Subobjects, 2) == ^^S::a);
static_assert(count(^^B2, Bases) == 0);

// Specializations are instantiated first.
template <class T> struct TS { T t; };
static_assert(count(^^TS<long>, Nonstatics) == 1);
static_assert(__builtin_meta_type_of(nth(^^TS<long>, Nonstatics, 0)) == ^^long);

// A class being defined shows the members declared so far.
struct D {
  int x;
  static_assert(__builtin_meta_members_gather(nullptr, 0, ^^D, 0, info{},
                                              info{}) == 1);
  int y;
  static_assert(__builtin_meta_members_gather(nullptr, 0, ^^D, 0, info{},
                                              info{}) == 2);
};

// Namespaces, through an alias too.
namespace NS {
int x;
void f();
struct C;
namespace In {}
} // namespace NS
namespace NA = NS;
static_assert(count(^^NS, Members) == 4);
static_assert(count(^^NA, Members) == 4);
static_assert(nth(^^NS, Members, 0) == ^^NS::x);
static_assert(nth(^^NS, Members, 3) == ^^NS::In);
// In a namespace, nothing is access-checked.
static_assert(__builtin_meta_members_gather(nullptr, 0, ^^NS, 0, ^^::,
                                            info{}) == 4);

// Enumerators.
enum class Col { r, g, b };
static_assert(count(^^Col, Enumerators) == 3);
static_assert(nth(^^Col, Enumerators, 1) == ^^Col::g);
static_assert(count(^^S::E, Enumerators) == 2);

// Template arguments: types, templates, values (the arguments of a class
// template specialization are its converted ones).
template <class T, int N, template <class> class TT> struct X {};
template <class> struct Y {};
static_assert(count(^^X<int, 3, Y>, TArgs) == 3);
static_assert(nth(^^X<int, 3, Y>, TArgs, 0) == ^^int);
static_assert(__builtin_meta_type_of(nth(^^X<int, 3, Y>, TArgs, 1)) == ^^int);
static_assert(nth(^^X<int, 3, Y>, TArgs, 2) == ^^Y);

// template_of, has_template_arguments: an alias of a specialization is an
// alias.
using XI = X<int, 3, Y>;
static_assert(__builtin_meta_template_of(^^X<int, 3, Y>) == ^^X);
static_assert(__builtin_meta_has_template_arguments(^^X<int, 3, Y>));
static_assert(!__builtin_meta_has_template_arguments(^^XI));
static_assert(!__builtin_meta_has_template_arguments(^^S));
static_assert(!__builtin_meta_has_template_arguments(^^X));
static_assert(__builtin_meta_has_template_arguments(__builtin_meta_dealias(^^XI)));

// type_of.
static_assert(__builtin_meta_type_of(^^S::a) == ^^int);
static_assert(__builtin_meta_type_of(^^S::s) == ^^int);
static_assert(__builtin_meta_type_of(^^NS::x) == ^^int);
static_assert(__builtin_meta_type_of(^^Col::g) == ^^Col);
const int ci = 1;
static_assert(__builtin_meta_type_of(^^ci) == ^^const int);

// parent_of and has_parent.
extern "C" void cfun();
static_assert(__builtin_meta_parent_of(^^S::a) == ^^S);
static_assert(__builtin_meta_parent_of(^^S::N) == ^^S);
static_assert(__builtin_meta_parent_of(^^NS::x) == ^^NS);
static_assert(__builtin_meta_parent_of(^^NS::In) == ^^NS);
static_assert(__builtin_meta_parent_of(^^NS) == ^^::);
static_assert(__builtin_meta_parent_of(^^X<int, 3, Y>) == ^^::);
static_assert(__builtin_meta_parent_of(^^Col::g) == ^^Col);
static_assert(__builtin_meta_has_parent(^^S::a));
static_assert(__builtin_meta_has_parent(^^NS));
static_assert(!__builtin_meta_has_parent(^^::));
static_assert(!__builtin_meta_has_parent(^^int));
static_assert(!__builtin_meta_has_parent(^^cfun));
static_assert(!__builtin_meta_has_parent(info{}));

// dealias.
static_assert(__builtin_meta_dealias(^^SA) == ^^S);
static_assert(__builtin_meta_dealias(^^NA) == ^^NS);
static_assert(__builtin_meta_dealias(^^S::a) == ^^S::a);

// Errors.
struct Inc;
enum class Opaque : int;
static_assert(__builtin_meta_members_gather(nullptr, 0, ^^Inc, 0, info{}, info{})); // expected-error {{not an integral constant expression}} \
  // expected-note {{cannot introspect the members of an incomplete type}}
static_assert(__builtin_meta_members_gather(nullptr, 0, ^^Col, 0, info{}, info{})); // expected-error {{not an integral constant expression}} \
  // expected-note {{cannot introspect the members of a non-class type}} \
  // expected-note {{did you mean to use 'enumerators_of'?}}
static_assert(__builtin_meta_members_gather(nullptr, 0, ^^int, 1, info{}, info{})); // expected-error {{not an integral constant expression}} \
  // expected-note {{cannot introspect the bases of a non-class type}}
static_assert(__builtin_meta_members_gather(nullptr, 0, ^^NS, 2, info{}, info{})); // expected-error {{not an integral constant expression}} \
  // expected-note {{expected a reflection of a class type, but got a namespace}}
static_assert(__builtin_meta_members_gather(nullptr, 0, ^^Opaque, 5, info{}, info{})); // expected-error {{not an integral constant expression}} \
  // expected-note {{expected a reflection of an enumeration type with a reachable definition, but got a type}}
static_assert(__builtin_meta_members_gather(nullptr, 0, ^^XI, 6, info{}, info{})); // expected-error {{not an integral constant expression}} \
  // expected-note {{expected a reflection of a template specialization, but got a type alias}}
// Class members and bases are access-checked (G4; Reflection/access/): from
// the global namespace, S's members are all public, its base B2 is private.
static_assert(__builtin_meta_members_gather(nullptr, 0, ^^S, 0, ^^::,
                                            info{}) == count(^^S, Members));
static_assert(__builtin_meta_members_gather(nullptr, 0, ^^S, 1, ^^::,
                                            info{}) == 1);
static_assert(__builtin_meta_type_of(^^int) == ^^int); // expected-error {{not an integral constant expression}} \
  // expected-note {{a type has no type}}
static_assert(__builtin_meta_parent_of(^^::) == ^^::); // expected-error {{not an integral constant expression}} \
  // expected-note {{the global namespace has no parent}}
static_assert(__builtin_meta_parent_of(^^cfun) == ^^::); // expected-error {{not an integral constant expression}} \
  // expected-note {{cannot query the parent of a function with C language linkage}}
static_assert(__builtin_meta_template_of(^^S) == ^^S); // expected-error {{not an integral constant expression}} \
  // expected-note {{expected a reflection of a template specialization, but got a type}}
