// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fproc-macro -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fproc-macro -fexperimental-new-constant-interpreter -fsyntax-only -verify -fti-splice-stress %s

// Raw-token macro calls name!(...) (T2-CALL): the expansion is spliced into
// the token stream like a C macro (GCC, milestones-r1 2026-12-02 "macro
// expansion changed to splicing").

#include <meta>

using seq = std::meta::token_sequence;

consteval seq id(seq, seq a) { return a; } consteval id!(...) = id;
consteval seq stmt(seq, seq b) { return ^^{ \(b); }; } consteval stmt!(...) = stmt; consteval stmt!(this auto&&, ...) = stmt;
consteval seq paren(seq, seq a) { return ^^{ (\(a)) }; } consteval paren!(...) = paren;

// Expression position: spliced, not one expression.
static_assert(id!(1 + 2) * 3 == 7);
static_assert(paren!(1 + 2) * 3 == 9);
static_assert(id!(1 +) 2 == 3);
// All three brackets; whitespace between the parts.
static_assert(id![4] + id!{5} + id ! (6) == 15);
// Brackets of any kind balance inside the argument.
static_assert(id!([] { return (7); }()) == 7);

// Qualified names.
namespace ns {
consteval seq two(seq, seq) { return ^^{ 2 }; } consteval two!(...) = two;
namespace in { consteval seq three(seq, seq) { return ^^{ 3 }; } consteval three!(...) = three; }
} // namespace ns
static_assert(ns::two!() + ::ns::in::three!() == 5);

// Declaration position, with the ';' rule.
stmt!(constexpr int g1 = 1);
stmt!(constexpr int g2 = 2)
id!(constexpr int g3 = 3;);
static_assert(g1 + g2 + g3 == 6);

// Member declarations.
struct S {
  stmt!(int x = 4);
  id!(int) y = 5;
  int z = id!(6);
};
static_assert(S{}.x + S{}.y + S{}.z == 15);

constexpr int f() {
  stmt!(int n = 1);
  stmt!(n += 1);
  // One statement under if/else: the expansion brings its own ';' (the
  // tokens are read as written, spec 3.1).
  if (n == 2)
    stmt!(n = 3)
  else
    stmt!(n = 4)
  id!(int) k = n;                  // a decl-specifier
  for (id!(int) i = 0; i < 2; ++i) // a for-init declaration
    k += id!(i);
  return k;                        // 3 + 0 + 1
}
static_assert(f() == 4);

// "! matches macros only": a variable or a type of that name is ignored.
consteval seq twice(seq, seq a) { return ^^{ ((\(a)) * 2) }; } consteval twice!(...) = twice;
constexpr int r1() { int twice = 5; return twice!(twice); }
static_assert(r1() == 10);
constexpr int r2() { struct twice {}; return twice!(4); }
static_assert(r2() == 8);

// Rescan: calls in an expansion are expanded in turn.
consteval seq nest(seq, seq a) { return ^^{ id!(\(a)) + 1 }; } consteval nest!(...) = nest;
static_assert(nest!(nest!(1)) == 3);

// Errors.
int variable;
int plain(int);
constexpr auto not_consteval(seq, seq x) -> seq { return x; }
consteval seq fails(seq, seq) { int z = 0; return ^^{ \(std::meta::reflect_constant(1 / z)) }; } consteval fails!(...) = fails; // expected-note {{division by zero}}

int e1 = variable!(1);      // expected-error {{no macro named 'variable!'}}
int e2 = undeclared!(1);    // expected-error {{no macro named 'undeclared!'}}
int e3 = not_consteval!(1); // expected-error {{no macro named 'not_consteval!'}}
int e5 = plain!(1);         // expected-error {{no macro named 'plain!'}}
int e6 = fails!(1);         // expected-error {{expansion of macro 'fails!' is not a constant expression}} expected-note {{in call to}}
int e7 = id!( ( ] ) );      // expected-error {{mismatched ']' in macro argument}}
int e8 = nowhere::id!(1);   // expected-error {{use of undeclared identifier 'nowhere'}}

// Not calls: '!=' is one token.
constexpr bool neq = 1 !=(0);
static_assert(neq);

// Value and entity tokens (from interpolations in an expansion) inside the
// arguments of a call in that expansion reach the macro as one token each, as
// in GCC: they are tokens of the sequence, not parser annotations.
consteval seq count(seq, seq a) {
  int n = 0;
  for (auto t : a)
    ++n;
  return ^^{ \(std::meta::reflect_constant(n)) };
} consteval count!(...) = count;
consteval seq value_arg(seq, seq) { int v = 5; return ^^{ id!( \(std::meta::reflect_constant(v)) + 1 ) }; } consteval value_arg!(...) = value_arg;
consteval seq count_value(seq, seq) { int v = 5; return ^^{ count!( \(std::meta::reflect_constant(v)) + 1 ) }; } consteval count_value!(...) = count_value;
consteval seq entity_arg(seq, seq) { return ^^{ id!( typename \(^^int) ) }; } consteval entity_arg!(...) = entity_arg;
static_assert(value_arg!() == 6);
static_assert(count_value!() == 3);
entity_arg!() from_entity = 3;
static_assert(__is_same(decltype(from_entity), int));

// A macro that expands to itself stops at the depth limit. Its chain of
// expansions shows the innermost and outermost levels, as many as
// -fmacro-backtrace-limit (6 by default).
consteval seq self(seq, seq) { return ^^{ self!() }; } consteval self!(...) = self;
int e9 = self!(); // expected-error {{nested macro expansions and injections exceeded maximum depth of 256}} \
                  // expected-note-re 6 {{in expansion of macro 'self'{{.*}}}} \
                  // expected-note {{(skipping 250 expansions in backtrace; use -fmacro-backtrace-limit=0 to see all)}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fproc-macro -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fproc-macro -fexperimental-new-constant-interpreter -fsyntax-only -verify -fti-splice-stress %s
