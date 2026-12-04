// Converted from gcc/testsuite/g++.dg/modules/tokseq-inject-module-neg.C by dg2lit.py
// XFAIL: *
// clang: the rejection itself is done (T1-MODDECL, infra/inject-module-decl.cpp); still needs decorators (decorator_result, define_outside, add_members) and injection into class template specializations; Clang reports errors in injected tokens at the injection site, so the expectations of the literal and macro cases need adapting.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Tokens produced by metaprogramming cannot change the module structure of
// a translation unit (owner decision): a module-declaration or an
// import-declaration in injected tokens is an error at the token, with a
// note at the injection.  Also at the start of a line inside a token
// sequence literal, where the preprocessor would otherwise see a module
// directive.

module;
#include <meta>
export module inj;
// dg2lit: was { dg-module-cmi !inj }

using seq = std::meta::token_sequence;
using namespace std::meta;

// queue_injection at namespace scope, every form.
consteval { queue_injection(^^{ import other; }); }		// expected-error {{an import-declaration cannot come from injected tokens; write the import in the source file}}
consteval { queue_injection(^^{ export import other; }); }	// expected-error {{an import-declaration cannot}}
consteval { queue_injection(^^{ import "other.h"; }); }		// expected-error {{an import-declaration cannot}}
consteval { queue_injection(^^{ import <vector>; }); }		// expected-error {{an import-declaration cannot}}
consteval { queue_injection(^^{ import :part; }); }		// expected-error {{an import-declaration cannot}}
consteval { queue_injection(^^{ module; }); }			// expected-error {{a module-declaration cannot come from injected tokens}}
consteval { queue_injection(^^{ module other; }); }		// expected-error {{a module-declaration cannot}}
consteval { queue_injection(^^{ export module other; }); }	// expected-error {{a module-declaration cannot}}
consteval { queue_injection(^^{ module :private; }); }		// expected-error {{a module-declaration cannot}}
// After other declarations, and the note at the injection.
consteval { queue_injection(^^{ int a1; import other; int a2; }); } // expected-error {{an import-declaration cannot}}
// expected-note@-1 {{the tokens are injected here}}

// At the start of a line inside the literal: not a directive.
consteval { queue_injection(^^{
import other;		// expected-error {{an import-declaration cannot}}
}); }
consteval { queue_injection(^^{
export module other;	// expected-error {{a module-declaration cannot}}
}); }
consteval { queue_injection(^^{
module :private;	// expected-error {{a module-declaration cannot}}
}); }

// A raw-token macro.
consteval seq imp(seq, seq) { return ^^{ import other; }; }	// expected-error {{an import-declaration cannot}}
imp!();

// At the start of a line in the arguments of a macro call the
// preprocessor still sees a directive; rejected when injected.
consteval seq ident(seq, seq a) { return a; }
ident!(
import other;		// expected-error {{an import-declaration cannot}}
)

// define_outside, add_members of a decorator; a decorator macro.
consteval decorator_result out(info) { return define_outside(^^{ module other; }); } // expected-error {{a module-declaration cannot}}
@out struct D1 {};
consteval decorator_result mem(info) { return add_members(^^{ import other; }); } // expected-error {{an import-declaration cannot}}
@mem struct D2 {};
consteval seq dmac(seq, info) { return ^^{ import other; }; }	// expected-error {{an import-declaration cannot}}
@dmac{} struct D3 {};

// Tokens made by tokenize (no preprocessing).
consteval { queue_injection(tokenize("import other;")); }	// expected-error {{an import-declaration cannot}}

// Block scope.
void f ()
{
  consteval { queue_injection(^^{ import other; }); }		// expected-error {{an import-declaration cannot}}
}

// A class template: the tokens are injected per specialization.
template <class T> struct Tm {
  consteval { queue_injection(^^{ module; }); }			// expected-error {{a module-declaration cannot}}
};
Tm<int> tm;

// Not module declarations: the names import and module elsewhere, and a
// token sequence literal inside the tokens (data, not injected here).
consteval { queue_injection(^^{ constexpr int import = 1; constexpr int module = import + 1; constexpr auto lit = ^^{ import other; }; }); }
static_assert (module == 2);
