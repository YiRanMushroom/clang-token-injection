// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -fexperimental-new-constant-interpreter -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Declarations a decorator may precede that GCC refuses or misreads
// (T4-DEC-CONCEPT, T4-DEC-BLOCK-ALIAS).

#include <meta>

using namespace std::meta;

void fail(); // Called in a decorator: not a constant expression.

consteval decorator_result keeps(info) { return keep(); }
consteval decorator_result a_concept(info r) {
  if (!is_concept(r) || identifier_of(r) != "C")
    fail();
  return keep();
}
consteval decorator_result int_alias(info r) {
  if (!is_type_alias(r) || dealias(r) != ^^int)
    fail();
  return keep();
}
consteval decorator_result one_int(info) { return add_members(^^{ int v; }); }

// A concept, with the decorators before its template-head: they run on the
// concept.
@a_concept template <class T> concept C = sizeof(T) > 1;
static_assert(C<int> && !C<char>);
@one_int template <class T> concept D = true; // expected-error {{'add_members' applies to the definition of a class}}

// At block scope: aliases (GCC refuses alias-declarations, a gap), typedefs;
// a using-directive declares no entity.
void block() {
  @int_alias using I = int;
  @int_alias typedef int J;
  I i = J();
  @keeps using namespace std; // expected-error {{a using-directive cannot be decorated}}
  (void)i;
}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -Xclang -fdecorators -fexperimental-new-constant-interpreter -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
