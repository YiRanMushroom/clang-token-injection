// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fsyntax-only -Xclang -verify %s -DSTDLIB -DITANIUM
// The targets' spellings, without a standard library (the builtin that
// linkage_name_of wraps):
// RUN: %clang_cc1 -std=c++26 -freflection -fcxx-exceptions -fexperimental-new-constant-interpreter -triple x86_64-linux-gnu -fsyntax-only -verify -DITANIUM %s
// RUN: %clang_cc1 -std=c++26 -freflection -fcxx-exceptions -fexperimental-new-constant-interpreter -triple x86_64-w64-windows-gnu -fsyntax-only -verify -DITANIUM %s
// RUN: %clang_cc1 -std=c++26 -freflection -fcxx-exceptions -fexperimental-new-constant-interpreter -triple x86_64-pc-windows-msvc -fms-compatibility -fsyntax-only -verify -DMSVC %s
// expected-no-diagnostics

// Spec 16e: is_constexpr, is_immediate_function, linkage_name_of and
// has_linkage_name. The linkage name is the target's: Itanium on Linux and
// MinGW, Microsoft on the MSVC ABI.

#include <meta>
using namespace std::meta;

// The spec's example.
namespace geo { struct Pet { }; consteval int sq(int x) { return x * x; } constexpr int dbl(int x) { return 2 * x; } }
namespace { struct X { }; }
inline auto f() { struct L { }; return L{}; }

static_assert(is_immediate_function(^^geo::sq) && is_constexpr(^^geo::sq));
static_assert(!is_immediate_function(^^geo::dbl) && is_constexpr(^^geo::dbl));
static_assert(has_linkage_name(^^decltype(f())) && !has_linkage_name(^^X));   // L has one, X has none

consteval bool same(const char *a, const char *b) {
  while (*a && *a == *b)
    ++a, ++b;
  return *a == *b;
}
#ifdef STDLIB
#define LN(r) linkage_name_of(r).data()
#else
#define LN(r) __builtin_meta_linkage_name_of(r)
#endif

#ifdef ITANIUM
static_assert(same(LN(^^geo::Pet), "N3geo3PetE"));
static_assert(same(LN(^^geo::dbl), "_ZN3geo3dblEi"));
#else
static_assert(same(LN(^^geo::Pet), ".?AUPet@geo@@"));
static_assert(same(LN(^^geo::dbl), "?dbl@geo@@YAHH@Z"));
#endif

// Variables; a function with C language linkage has its own name.
constexpr int cv = 1;
inline int iv = 2;
extern "C" int c_fn(int);
static_assert(is_constexpr(^^cv) && !is_constexpr(^^iv) && !is_immediate_function(^^cv));
static_assert(has_linkage_name(^^iv) && same(LN(^^c_fn), "c_fn"));

// Escalation (6a): a constexpr function that calls a consteval function with
// a non-constant argument is immediate; a template specialization too, before
// anything used it.
constexpr int esc(int x) { return geo::sq(x); }
template <class T> constexpr T esc_t(T x) { return geo::sq(x); }
static_assert(is_immediate_function(^^esc) && is_constexpr(^^esc));
static_assert(is_immediate_function(^^esc_t<int>));
static_assert(!is_constexpr(^^c_fn) && !is_immediate_function(^^c_fn));
static_assert(!is_constexpr(^^int) && !is_immediate_function(^^geo));

// None for a TU-local entity, a specialization with a TU-local argument, a
// static function, a local class of a non-inline function, a type alias, a
// non-class type or a namespace.
template <class T> struct Ho { };
static int st() { return 0; }
auto g() { struct M { }; return M{}; }
using Alias = geo::Pet;
static_assert(has_linkage_name(^^Ho<geo::Pet>) && !has_linkage_name(^^Ho<X>));
static_assert(!has_linkage_name(^^st) && !has_linkage_name(^^decltype(g())));
static_assert(!has_linkage_name(^^Alias) && !has_linkage_name(^^int) &&
              !has_linkage_name(^^geo));

#ifdef STDLIB
// linkage_name_of throws for them.
consteval bool throws(info r) {
  try {
    (void)linkage_name_of(r);
  } catch (const exception &e) {
    return same(e.what(),
                "reflection does not represent an entity with a linkage name");
  }
  return false;
}
static_assert(throws(^^X) && throws(^^Ho<X>) && throws(^^int));
#endif
