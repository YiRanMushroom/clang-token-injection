// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter

// std::meta::has_definition and std::meta::is_inline (token injection
// extensions, declared by <meta> with -ftoken-injection): the cases of the
// GCC fork's g++.dg/decorators/has-definition-entities.C and is-inline.C
// without the decorators, and the choice of the partial specialization a
// specialization not instantiated yet would be instantiated from.

#include <meta>

using info = std::meta::info;
using namespace std::meta;

consteval bool throws(info r) {
  try { (void) has_definition(r); } catch (std::meta::exception &) { return true; }
  return false;
}

//===--- has_definition ---===//

// Variables.
int g;
extern int eg;
extern int ei = 1; // expected-warning {{'extern' variable has an initializer}}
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

// Static data members of class templates.
template <class T> struct Holder {
  static int declared;
  static inline int defined = 1;
};
static_assert(!has_definition(^^Holder<int>::declared));
static_assert(has_definition(^^Holder<int>::defined));
template <class T> int Holder<T>::declared = 2;
static_assert(has_definition(^^Holder<int>::declared));

// Functions.
void f();
static_assert(!has_definition(^^f));
void f() { }
static_assert(has_definition(^^f));
void del() = delete;
static_assert(has_definition(^^del));

template <class T> T t1(T);
template <class T> T t2(T t) { return t; }
static_assert(!has_definition(^^t1) && has_definition(^^t2));
static_assert(!has_definition(^^t1<int>) && has_definition(^^t2<int>));

struct M {
  M() = default;
  M(int);
  ~M();
  int in() { return 1; }
  int out();
  // Defined in the class: a definition from its declaration on.
  static_assert(has_definition(^^in) && !has_definition(^^out));
};
static_assert(!has_definition(^^M::out) && !has_definition(^^M::~M));
int M::out() { return 2; }
M::~M() { }
static_assert(has_definition(^^M::out) && has_definition(^^M::~M));

// Member functions of class templates.
template <class T> struct Tmpl {
  void in() { }
  void out();
};
static_assert(has_definition(^^Tmpl<int>::in));
static_assert(!has_definition(^^Tmpl<int>::out));
template <class T> void Tmpl<T>::out() { }
static_assert(has_definition(^^Tmpl<int>::out));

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
static_assert(has_definition(^^CT<int>)); // not instantiated yet
template <> struct CT<char>;
static_assert(!has_definition(^^CT<char>));
template <class T> struct P;
template <class T> struct P<T *> { };
static_assert(has_definition(^^P<int *>));
static_assert(!has_definition(^^P<int>));
// The most specialized match decides, as it would for an instantiation, and
// asking records nothing: a partial specialization declared later counts.
template <class T> struct P<const T *>;
static_assert(!has_definition(^^P<const int *>));
template <class T> struct P<const T *> { };
static_assert(has_definition(^^P<const int *>));
// An ambiguous match is not diagnosed here.
template <class T, class U> struct Q;
template <class T> struct Q<T, int> { };
template <class T> struct Q<int, T> { };
static_assert(!has_definition(^^Q<int, int>));
static_assert(has_definition(^^Q<long, int>));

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
static_assert(has_definition(^^::));
static_assert(has_definition(^^C));

// Other reflections throw.
static_assert(throws(^^int));
static_assert(throws(^^int *));
static_assert(throws(std::meta::reflect_constant(42)));
struct Base { };
struct Derived : Base { };
static_assert(throws(bases_of(^^Derived, access_context::unchecked())[0]));
void pf(int a);
static_assert(throws(parameters_of(^^pf)[0]));
static_assert(throws(info()));

constexpr bool b = has_definition(^^int); // expected-error {{constexpr variable 'b' must be initialized by a constant expression}} \
  // expected-note {{reflection does not represent an entity that has a definition}}

//===--- is_inline ---===//

// Variables.
inline int iv;
int nv;
constexpr int cv = 1;
static int sv;
static_assert(is_inline(^^iv));
static_assert(!is_inline(^^nv));
static_assert(!is_inline(^^cv));
static_assert(!is_inline(^^sv));

// Functions.
inline void fi();
void fn();
constexpr int fc() { return 1; }
consteval int fe() { return 1; }
void fd() = delete;
static_assert(is_inline(^^fi));
static_assert(!is_inline(^^fn));
static_assert(is_inline(^^fc));
static_assert(is_inline(^^fe));
static_assert(is_inline(^^fd));

struct IS {
  static inline int a;
  static constexpr int b = 1;
  static const int c = 1;
  static int d;
  int field;
  void defined() { }
  void declared();
  IS() = default;
  IS(const IS &);
  void later();
  IS &operator=(const IS &) = default;
  void gone() = delete;
};
inline void IS::later() { }
void IS::declared() { }
static_assert(is_inline(^^IS::a));
static_assert(is_inline(^^IS::b));
static_assert(!is_inline(^^IS::c));
static_assert(!is_inline(^^IS::d));
static_assert(!is_inline(^^IS::field));
static_assert(is_inline(^^IS::defined));
static_assert(!is_inline(^^IS::declared));
static_assert(is_inline(^^IS::later));
static_assert(is_inline(^^IS::operator=));
static_assert(is_inline(^^IS::gone));

// Namespaces.
inline namespace in { }
namespace nn { }
static_assert(is_inline(^^in));
static_assert(!is_inline(^^nn));
static_assert(!is_inline(^^NA));

// Templates: by the pattern.
template <class T> inline T tv = T();
template <class T> T tnv = T();
template <class T> constexpr T tf() { return T(); }
template <class T> void tnf() { }
static_assert(is_inline(^^tv));
static_assert(!is_inline(^^tnv));
static_assert(is_inline(^^tf));
static_assert(!is_inline(^^tnf));
static_assert(is_inline(^^tv<int>));
static_assert(!is_inline(^^tnv<int>));
static_assert(is_inline(^^tf<int>));
static_assert(!is_inline(^^tnf<int>));

// Other reflections: false.
static_assert(!is_inline(^^int));
static_assert(!is_inline(^^IS));
static_assert(!is_inline(std::meta::reflect_constant(1)));
static_assert(!is_inline(info()));
