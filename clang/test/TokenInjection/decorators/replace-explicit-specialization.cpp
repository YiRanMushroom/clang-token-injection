// Spec 12.5, 11 (DECO-14): an explicit specialization of a variable template
// is replaced in place like one made from the template, by decl_of or by
// hand with \(v); its type is read where it is declared. An explicit
// specialization of a function template can be replaced: the specialization
// that deduction formed to match it with its template is not a declaration
// written before it. Both modes.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
#include <meta>
#include <type_traits>
using namespace std::meta;
consteval decorator_result rv(info v) { return replace(^^{ \(decl_of(v)) = 7; }); }
consteval decorator_result rv2(info v) { return replace(^^{ constexpr long \(v) = 8; }); }
consteval decorator_result rf(info f) { return replace(^^{ \(decl_of(f)) { return 2; } }); }
template <class T> constexpr int V = 1;
template <> @rv constexpr int V<char> = 1;
static_assert(V<char> == 7);
template <> @rv2 constexpr int V<short> = 1;
static_assert(V<short> == 8 && std::is_same_v<decltype(V<short>), const long>);
static_assert(V<int> == 1);
template <class T> constexpr int F(T) { return 1; }
template <> @rf constexpr int F<char>(char) { return 1; }
static_assert(F('c') == 2 && F(1) == 1);
int x;
template <class T> int G(T) { return 1; }
int G(long);
consteval decorator_result rg(info f) { return replace(^^{ \(decl_of(f)); }); }
@rg int G(long); // expected-error {{cannot replace 'G': it was declared before this declaration}}
                 // expected-note@-3 {{earlier declaration of 'G'}}
