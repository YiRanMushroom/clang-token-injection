// Token reflections (T7-REC): what the converted GCC tests
// (gcc/token-reflections) do not pin: a part whose last token is the second
// half of a split '>>', tokens the parser backtracks over, a function-try-block
// cached in its class, and splices of every form.
//
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -Xclang -fexperimental-new-constant-interpreter -fsyntax-only -Xclang -verify %s

#include <meta>

using namespace std::meta;

// The last token of the part is the second half of a split '>>'.
template <class T> struct B { using type = int; };
struct D : B<B<int>> {};
static_assert(base_clause_tokens_of(class_definition_of(^^D)) == ^^{ B<B<int>> });

void f(B<B<int>> x = B<B<int>>{}, int y = sizeof(B<B<int>>));
static_assert(default_argument_of(parameters_of(^^f)[0]) == ^^{ B<B<int>>{} });
static_assert(default_argument_of(parameters_of(^^f)[1]) == ^^{ sizeof(B<B<int>>) });

// Declarations that are parsed tentatively first: their tokens are recorded
// once.
struct T { T(int) {} };
int g() { T (a)(1); int (b) = 2; return b; }
static_assert(body_tokens_of(function_body_of(^^g))
              == ^^{ { T (a)(1); int (b) = 2; return b; } });

// A function-try-block cached in its class: its tokens before the end of the
// class.
struct C {
  int m;
  void h() try { m = 1; } catch (int) { } catch (...) { }
  static constexpr bool early = body_tokens_of(function_body_of(^^h))
      == ^^{ try { m = 1; } catch (int) { } catch (...) { } };
};
static_assert(C::early);

// No splice designates a function body or a class definition.
int k() { return 0; }
struct E { using type = int; };
constexpr info bk = function_body_of(^^k);
constexpr info de = class_definition_of(^^E);
int s1 = [: bk :];           // expected-error {{cannot splice a reflection of a function body}}
typename [: de :] s2;        // expected-error {{cannot splice a reflection of a class definition}}
[: de :]::type s3;           // expected-error {{cannot splice a reflection of a class definition}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -Xclang -ftoken-reflections -Xclang -fexperimental-new-constant-interpreter -fsyntax-only -Xclang -verify %s
