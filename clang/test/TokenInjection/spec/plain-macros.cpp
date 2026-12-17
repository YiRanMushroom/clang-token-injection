// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec 3.10: a macro declared without '!' is called by writing its name
// alone, as a C preprocessor macro is.

#include <meta>
using std::meta::token_sequence;

// The arguments: the bracketed group after the name, the brackets included,
// or nothing. The receiver is always empty.
consteval token_sequence count_impl(token_sequence r, token_sequence a) {
  if (!r.empty())
    throw "receiver";
  return ^^{ \(std::meta::reflect_constant(int(a.size()))) };
}
consteval COUNT(...) = count_impl;
static_assert(COUNT == 0);
static_assert(COUNT() == 2);
static_assert(COUNT(a + b) == 5);
static_assert(COUNT!(a) == 3); // the ! form: '( a )'

consteval token_sequence triangles_impl(token_sequence, token_sequence) { return ^^{ 0x0004 }; }
consteval GL_TRIANGLES(...) = triangles_impl;
int mode = GL_TRIANGLES;

// Other macros in the result are calls; the macro's own name is not.
consteval token_sequence outer_impl(token_sequence, token_sequence) { return ^^{ GL_TRIANGLES + 1 }; }
consteval OUTER(...) = outer_impl;
static_assert(OUTER == 5);
consteval token_sequence hold_impl(token_sequence, token_sequence) { return ^^{ struct Holder { int HOLD = 7; }; }; }
consteval HOLD(...) = hold_impl;
HOLD
// Not after '.' or '->'.
static_assert(Holder{}.HOLD == 7);
inline int through(Holder *h) { return h->HOLD; }

// Qualified names.
namespace gl {
consteval token_sequence clear_impl(token_sequence, token_sequence a) { return ^^{ ::gl::cleared \(a) }; }
consteval glClear(...) = clear_impl;
constexpr int cleared(int m) { return m; }
static_assert(glClear(3) == 3);
}
static_assert(gl::glClear(4) == 4 && ::gl::glClear(5) == 5);
static_assert(gl::glClear!(6) == 6);
int in_function() { return gl::glClear(GL_TRIANGLES) + COUNT; }

// In a template: decided at the definition.
template <class T> constexpr int at_definition() { return GL_TRIANGLES + sizeof(T) * 0; }
static_assert(at_definition<int>() == 4);

// A dependent name that finds one only at the instantiation is an error.
struct HasPM {
  consteval PM(...) = count_impl;
};
template <class T> int late() { return T::PM; } // expected-error {{'PM' is a macro declared without '!', found only at the instantiation}}
int use_late() { return late<HasPM>(); } // expected-note {{in instantiation}}

// Injected tokens.
consteval { queue_injection(^^{ constexpr int injected = OUTER; }); }
static_assert(injected == 5);

// Spec 1.1, 1.4: the tokens of a literal are not looked up, so such a macro
// named in a literal is not called where the literal is written; it is
// called where the tokens are read. The operand of an interpolation is code.
// The same for a literal in injected tokens (in place, into a namespace,
// into a class, from a macro).
namespace in_literal {
consteval token_sequence seven_impl(token_sequence, token_sequence) { return ^^{ 7 }; }
consteval SEVEN(...) = seven_impl;
static_assert(^^{ x SEVEN y }.size() == 3);
static_assert(^^{ SEVEN(a b) }.size() == 5 && ^^{ SEVEN(a b) } != ^^{ 7 });
consteval token_sequence n_impl(token_sequence, token_sequence a) {
  return ^^{ \(std::meta::reflect_constant(int(a.size()))) };
}
consteval NTOKENS(...) = n_impl;
consteval token_sequence wrap(token_sequence a) { return ^^{ NTOKENS(\(a)) }; }
constexpr int n = (consteval { queue_injection(wrap(^^{ x y z })); });
static_assert(n == 5);                                   // ( x y z )
consteval token_sequence lit_impl(token_sequence, token_sequence) { return ^^{ ^^{ q } }; }
consteval LIT(...) = lit_impl;
constexpr token_sequence operand = ^^{ a \(LIT) b SEVEN };
static_assert(operand == ^^{ a q b SEVEN });
template <class T> consteval token_sequence in_template() { return ^^{ a \(LIT) b SEVEN(x y) }; }
static_assert(in_template<int>() == ^^{ a q b SEVEN(x y) });
consteval { queue_injection(^^{ consteval token_sequence inner1() { return ^^{ SEVEN(a b) }; } }); }
static_assert(inner1().size() == 5);
namespace N { }
consteval { queue_injection(^^N, ^^{ consteval token_sequence inner2() { return ^^{ SEVEN(a b) }; } }); }
static_assert(N::inner2().size() == 5);
struct S { consteval { queue_injection(^^{ static consteval token_sequence inner3() { return ^^{ SEVEN(a b) }; } }); } };
static_assert(S::inner3().size() == 5);
@std::meta::macro consteval token_sequence mk(token_sequence, token_sequence) {
  return ^^{ consteval token_sequence inner4() { return ^^{ SEVEN(a b) }; } };
}
mk!()
static_assert(inner4().size() == 5);
static_assert(SEVEN == 7 && (consteval { queue_injection(inner4()); }) == 7);   // called where the tokens are read
}

// The preprocessor does not know these macros.
#ifdef GL_TRIANGLES
#error not a preprocessor macro
#endif

// Errors.
consteval BAD(int) = count_impl; // expected-error {{a macro declared without '!' takes the parameter list '(...)'}}
int dup;
consteval dup(...) = count_impl; // expected-error {{'dup' is declared already in this scope}}
// A macro with '!' of the same name, in either order (review M11).
consteval bang1!(int) = count_impl;
consteval bang1(...) = count_impl; // expected-error {{'bang1' is declared already in this scope}}
consteval bang2(...) = count_impl;
consteval bang2!(int) = count_impl; // expected-error {{'bang2' is declared already in this scope}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
