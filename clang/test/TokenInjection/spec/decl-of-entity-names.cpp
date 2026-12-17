// Spec 12.2, 11.3 (FIX-DECL-OF-ENTITY-NAMES): std::meta::decl_of names a
// function template specialization by its template-id (g<int>, the
// arguments as entity tokens) and a member declared outside its class or
// namespace by its scope as an entity token and '::' (N::k, S::f, S::v). So
// replace(\(decl_of(r)) { ... }) of an explicit specialization redeclares the
// specialization, after the 'template <>' the replace adds (it declared a new
// overload before), also when its arguments cannot be deduced.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
#include <meta>
#include <string>
using namespace std::meta;

consteval decorator_result seven(info r) {
  return replace(^^{ \(decl_of(r)) { return 7; } });
}

template <class T> constexpr int g(T) { return 0; }
template <> @seven constexpr int g<int>(int t) { return t * 2; }
static_assert(g<int>(1) == 7 && g(1) == 7 && g(1.0) == 0);

template <class T> constexpr int z() { return 0; }
template <> @seven constexpr int z<int>() { return 1; }
static_assert(z<int>() == 7 && z<char>() == 0);

// Written with 'template <>', as for a class.
consteval decorator_result eight(info r) {
  return replace(^^{ template <> \(decl_of(r)) { return 8; } });
}
template <> @eight constexpr int z<long>() { return 1; }
static_assert(z<long>() == 8);

// What decl_of gives for a member declared outside: '^^N' is the entity
// token for the scope.
consteval std::string text(info r) {
  std::string s;
  for (auto t : decl_of(r))
    (s += display_string_of(t)) += ' ';
  return s;
}
consteval decorator_result is_k(info r) {
  if (text(r) != "^^int ^^N :: k ( ^^int ) ")
    throw text(r);
  return keep();
}
consteval decorator_result is_f(info r) {
  if (text(r) != "^^int ^^S :: f ( ^^int ) const ")
    throw text(r);
  return keep();
}
consteval decorator_result is_v(info r) {
  if (text(r) != "^^int ^^S :: v ")
    throw text(r);
  return keep();
}
namespace N { int k(int); }
@is_k int N::k(int) { return 3; }
struct S { static int v; int f(int) const; };
@is_f int S::f(int) const { return 1; }
@is_v int S::v = 2;
