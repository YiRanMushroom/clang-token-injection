// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fproc-macro -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fproc-macro -fexperimental-new-constant-interpreter -fsyntax-only -verify -fti-splice-stress %s

// Calls without a bracket, name! and obj.name!, and token sequence variables
// name! (T2-BRACKETLESS): the parts of GCC bracketless-basic.C that need no
// expression macros (T2-OPER) and no deferral (T3-DEPMAC), and the edges.

#include <meta>

using seq = std::meta::token_sequence;

struct P { int y; };
struct S {
  int v;
  P p;
  const P* pp;
  int arr[3];
  constexpr int get() const { return v; }
  static constexpr auto getter = ^^{ get() };
  static constexpr seq field = ^^{ v };
  static constexpr int not_seq = 3;
};
consteval seq val(seq r, seq) { return ^^{ (\(r)).v }; } consteval val!(this auto&&, ...) = val;
consteval seq sub(seq r, seq) { return ^^{ (\(r)).p }; } consteval sub!(this auto&&, ...) = sub;
consteval seq ptr(seq r, seq) { return ^^{ (\(r)).pp }; } consteval ptr!(this auto&&, ...) = ptr;
consteval seq arr(seq r, seq a) { return a.empty() ? ^^{ (\(r)).arr } : ^^{ ((\(r)).arr[\(a)] * 100) }; } consteval arr!(this auto&&, ...) = arr;
consteval seq one(seq, seq a) { return a.empty() ? ^^{ 1 } : ^^{ (\(a)) }; } consteval one!(...) = one;
namespace ns {
consteval seq three(seq, seq) { return ^^{ 3 }; } consteval three!(...) = three;
}

constexpr P p0{9};
constexpr S x{5, {7}, &p0, {1, 2, 3}};

// obj.name! is obj.name!(); what follows the '!' continues the expression.
static_assert(x.val! + 1 == 6);
static_assert(x.sub!.y == 7);
static_assert(x.ptr!->y == 9);
static_assert(x.arr![0] == 100);                // a bracket: the arguments
static_assert((x.arr!)[1] == 2);
static_assert(x.val! != 4);                     // '!' then '!='
static_assert(x.v!= 4 and x.v!=4);              // '!=': no call
// At the start of a statement, followed by '='.
constexpr int f() { S s = x; s.val! = 4; s.field! = s.v + 1; int r = s.val!; return r; }
static_assert(f() == 5);

// No macro of that name: a static token_sequence member of the class of the
// object replaces name!, the object stays.
static_assert(x.getter! == 5);                  // x.get()
static_assert(x.field! == 5 and (&x)->field! == 5);
static_assert(x.not_seq! == 3);                 // expected-error {{there is no macro 'not_seq!'}}
// A macro found by name comes first.
struct W { int v; static constexpr seq val = ^^{ v + 100 }; };
static_assert(W{1}.val! == 1);

// Plain name! of a macro is name!().
static_assert(one! + one!(2) == 3 and ns::three! == 3 and ::ns::three! == 3);

// A token sequence variable is expanded, also before a bracket; a parameter
// is not a variable here (GCC: VAR_P).
constexpr auto callee = ^^{ one };
static_assert(callee!!(4) == 4);                // one!(4)
consteval seq param(seq r, seq) { return r!; }  // expected-error {{expected ';' after return statement}}
consteval int not_constant() {
  seq s = ^^{ 1 };                              // expected-note {{declared here}}
  return s!;                                    // expected-error {{expansion of macro 's' is not a constant expression}}
}
// A variable that expands to itself stops at the depth limit.
constexpr auto again = ^^{ again! };
int forever = again!; // expected-error {{macro expansions and injections nested more than 256 deep (use '-fexpansion-depth=' to increase the maximum)}} \
                      // expected-note-re 256 {{in expansion of macro 'again'{{.*}}}}
