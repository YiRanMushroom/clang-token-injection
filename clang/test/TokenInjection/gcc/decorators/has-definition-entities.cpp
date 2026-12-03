// Converted from gcc/testsuite/g++.dg/decorators/has-definition-entities.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// std::meta::has_definition for every kind of entity: functions,
// variables and static data members (the declaration seen so far is a
// definition), variable templates, classes, unions and enumerations
// (complete; not while being defined), class templates, specializations,
// aliases, namespaces; inside the decorators of the declaration being
// decorated.  Other reflections throw.

#include <meta>

using info = std::meta::info;
using namespace std::meta;

consteval bool throws(info r) {
  try { (void) has_definition(r); } catch (std::meta::exception &) { return true; }
  return false;
}

// Variables.
int g;
extern int eg;
extern int ei = 1;	// expected-warning {{initialized and declared 'extern'}}
inline int ig;
static_assert(has_definition(^^g));
static_assert(!has_definition(^^eg));
static_assert(has_definition(^^ei));
static_assert(has_definition(^^ig));
int eg = 3;
static_assert(has_definition(^^eg));

struct S {
  static int y;
  static inline int x;
  static constexpr int n = 1;
  static const int k = 2;
  int field;
  enum { e1 };
  using alias = int;
  consteval {
    // The class is being defined: not yet.
    if (has_definition(^^S)) throw "S defined";
    if (!has_definition(^^field) || !has_definition(^^e1)) throw "member";
  }
};
static_assert(!has_definition(^^S::y));
static_assert(has_definition(^^S::x));
static_assert(has_definition(^^S::n));
static_assert(!has_definition(^^S::k));
int S::y = 2;
static_assert(has_definition(^^S::y));
static_assert(has_definition(^^S));
static_assert(has_definition(^^S::alias));

// Variable templates.
template <class T> extern T vt;
static_assert(!has_definition(^^vt));
template <class T> T vt = T();
static_assert(has_definition(^^vt));
static_assert(has_definition(^^vt<int>));
template <class T> constexpr T vc = T(1);
static_assert(has_definition(^^vc<long>));

// Functions.
void f();
static_assert(!has_definition(^^f));
void f() { }
static_assert(has_definition(^^f));
void del() = delete;
static_assert(has_definition(^^del));

// Classes, unions, enumerations.
struct Fwd;
union U;
enum class E : int;
enum Plain { p1 };
static_assert(!has_definition(^^Fwd));
static_assert(!has_definition(^^U));
static_assert(!has_definition(^^E));
static_assert(has_definition(^^Plain));
union U { int a; };
enum class E : int { a };
static_assert(has_definition(^^U));
static_assert(has_definition(^^E));

// Class templates and specializations.
template <class T> struct CT;
static_assert(!has_definition(^^CT));
static_assert(!has_definition(^^CT<int>));
template <class T> struct CT { T t; };
static_assert(has_definition(^^CT));
static_assert(has_definition(^^CT<int>));	// not instantiated yet
template <> struct CT<char>;
static_assert(!has_definition(^^CT<char>));
template <class T> struct CT<T *>;
template <class T> struct P;
template <class T> struct P<T *> { };
static_assert(has_definition(^^P<int *>));
static_assert(!has_definition(^^P<int>));

// Aliases, namespaces, concepts.
using IntAlias = int;
template <class T> using TA = T *;
namespace N { }
namespace NA = N;
template <class T> concept C = true;
static_assert(has_definition(^^IntAlias));
static_assert(has_definition(^^TA));
static_assert(has_definition(^^N));
static_assert(has_definition(^^NA));
static_assert(has_definition(^^C));

// Other reflections throw.
static_assert(throws(^^int));
static_assert(throws(std::meta::reflect_constant(42)));
struct Base { };
struct Derived : Base { };
static_assert(throws(bases_of(^^Derived, access_context::unchecked())[0]));
void pf(int a);
static_assert(throws(parameters_of(^^pf)[0]));

// Inside the decorators of the declaration being decorated.
consteval decorator_result defined(info r) {
  if (!has_definition(r)) throw "not defined";
  return keep();
}
consteval decorator_result declared(info r) {
  if (has_definition(r)) throw "defined";
  return keep();
}
@defined int df() { return 1; }
@declared int dd();
@defined int dv = 1;
@declared extern int dx;
@declared struct DS;
struct M {
  @defined static inline int a;
  @declared static int b;
  @defined int c() { return 1; }
  @declared int d();
};
