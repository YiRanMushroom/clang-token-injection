// Converted from gcc/testsuite/g++.dg/token-injection/clone-neg-declaration-of.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §2.7 — limits of declaration cloning: what declaration_of rejects, and where a declaration description may be interpolated
// The paper shows declaration_of on member functions, member function
// templates (§2.7), virtual functions (§2.8) and a class template (§2.9), and
// states no limits.  Everything here is this project's reading.
// dg2lit: was { dg-prune-output "in token sequence injected here" }

#include <meta>

using namespace std::meta;

int var;
namespace ns { }
struct S {
  int data;
  S();
  ~S();
  void f(int);
  S& operator=(int);
  operator int() const;
};
enum E { e0 };
void fn(int);
template <class T> T vt;
template <class T> concept C = true;
using alias = int;

// DECIDED: which reflections declaration_of accepts.
// Accepted: functions and function templates of every kind except
// destructors (constructors, operators and conversion functions included:
// §2.7 filters those out by hand, which suggests cloning them is not itself
// refused), and every other template (§2.9 needs class templates; variable
// and alias templates and concepts have template parameter lists just the
// same).  Rejected: everything else.  A rejection is an error at the call,
// not a std::meta::exception.
constexpr auto ok1 = declaration_of(^^fn);
constexpr auto ok2 = declaration_of(^^S::f);
constexpr auto ok3 = declaration_of(^^S::operator int);
constexpr auto ok4 = declaration_of(^^vt);
constexpr auto ok5 = declaration_of(^^C);
constexpr auto no1 = declaration_of(^^var);       // expected-error {{}}
constexpr auto no2 = declaration_of(^^S::data);   // expected-error {{}}
constexpr auto no3 = declaration_of(^^ns);        // expected-error {{}}
constexpr auto no4 = declaration_of(^^S);         // expected-error {{}}
constexpr auto no5 = declaration_of(^^int);       // expected-error {{}}
constexpr auto no6 = declaration_of(^^e0);        // expected-error {{}}
constexpr auto no7 = declaration_of(^^alias);     // expected-error {{}}
constexpr auto no8 = declaration_of(info());      // expected-error {{}}
constexpr auto no9 = declaration_of(declaration_of(^^fn));   // expected-error {{}}
constexpr auto no10 = declaration_of(^^S::~S);    // expected-error {{}}

// The transformations and fragment functions accept only descriptions.
constexpr auto no11 = argument_list_for(^^fn);    // expected-error {{}}
// The declaration head of a template that is not a function template does
// not exist.
constexpr auto no12 = ^^{ \(declaration_of(^^vt)) };   // expected-error {{}}

// DECIDED: a declaration description interpolated outside declarator position.
// §2 says an interpolated info becomes a token "whose meaning is what e
// represents"; for a description the paper only ever writes `\(d) { ... }`
// at the start of a member-declaration.  Assumed: building the sequence is
// always fine (nothing is parsed), and injecting it is an error unless the
// token stands where a function declarator (with its decl-specifiers) or a
// template head may start.
// (The errors of the injections are reported on the head's tokens, which
// have the location of the interpolation that made them.)
constexpr auto in_expression = ^^{ int x = \(declaration_of(^^fn)); };        // expected-error {{}}
constexpr auto as_type = ^^{ \(declaration_of(^^fn)) variable; };            // expected-error {{}}

consteval { queue_injection(in_expression); }
consteval { queue_injection(as_type); }

void block() {
  consteval {
    // a function definition at block scope is ill-formed however it is spelled
    queue_injection(^^{ \(declaration_of(^^fn, {.name = ^^{ local_fn }})) { } });   // expected-error {{}}
  }
}

// A member function clone injected at namespace scope: the clone of
// `void S::f(int)` there declares a free function `void f(int)`.
// DECIDED: cloning a member function into a non-class scope (and a free function into a class):
// allowed when the declaration makes sense there; a cv- or
// ref-qualified or virtual member clone at namespace scope is the ordinary
// error for such a declaration.
namespace free_clones {
  consteval { queue_injection(^^{ \(declaration_of(^^S::f)) { } }); }
  static_assert(requires { f(1); });
  consteval { queue_injection(^^{ \(declaration_of(^^S::operator int)) { return 0; } }); }   // expected-error {{}}
}

// A declaration-only injection `\(d);` followed by a second, defining one
// with a different description of the same function: an ordinary
// redeclaration, fine.
namespace redecl {
  consteval { queue_injection(^^{ \(declaration_of(^^::fn)); }); }
  consteval { queue_injection(^^{ \(declaration_of(^^::fn)) { } }); }
  // Two definitions: ordinary redefinition error.
  consteval { queue_injection(^^{ \(declaration_of(^^::fn)) { } }); }   // expected-error {{}}
}

// The body of a clone sees the clone's names only (p0), and is parsed where
// it is injected like any other tokens.
namespace body {
  consteval { queue_injection(^^{ \(declaration_of(^^::fn)) { undeclared_name(p0); } }); }   // expected-error {{}}
}
