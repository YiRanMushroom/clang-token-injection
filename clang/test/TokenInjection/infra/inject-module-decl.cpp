// Module and import declarations in injected tokens are errors (T1-MODDECL,
// GCC cp_reject_module_tokens): tokens produced by metaprogramming cannot
// change the module structure of the translation unit (here a module unit;
// the same holds outside one). The declaration is dropped up to its ';' (which stays as an empty
// declaration), so nothing else is reported. Clang reports an error in
// injected tokens at the injection site, the spelling in a note. Inside a token sequence literal,
// 'import' and 'module' at the start of a line are plain identifiers: no
// header is looked up, no module name is formed.
// RUN: %clang -std=c++26 -freflection -ftoken-injection -fproc-macro -fexperimental-new-constant-interpreter -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note -x c++-module %s

module;
#include <meta>
export module inj;

using std::meta::queue_injection;

consteval { queue_injection(^^{ import other; }); }          // expected-error {{cannot inject an import-declaration}}
consteval { queue_injection(^^{ export import other; }); }   // expected-error {{cannot inject an import-declaration}}
consteval { queue_injection(^^{ import "nothere.h"; }); }    // expected-error {{cannot inject an import-declaration}}
consteval { queue_injection(^^{ import <nothere>; }); }      // expected-error {{cannot inject an import-declaration}}
consteval { queue_injection(^^{ import :part; }); }          // expected-error {{cannot inject an import-declaration}}
consteval { queue_injection(^^{ module; }); }                // expected-error {{cannot inject a module-declaration}}
consteval { queue_injection(^^{ module other; }); }          // expected-error {{cannot inject a module-declaration}}
consteval { queue_injection(^^{ export module other; }); }   // expected-error {{cannot inject a module-declaration}}
consteval { queue_injection(^^{ module :private; }); }       // expected-error {{cannot inject a module-declaration}}
consteval { queue_injection(^^{ constexpr int a1 = 1; import other; constexpr int a2 = 2; }); } // expected-error {{cannot inject an import-declaration}}
static_assert(a1 + a2 == 3);

// At the start of a line inside the literal.
consteval { queue_injection(^^{ // expected-error {{cannot inject an import-declaration}}
import "nothere.h";
}); }
consteval { queue_injection(^^{ // expected-error {{cannot inject a module-declaration}}
export module other;
}); }
constexpr auto at_line_start = ^^{
import other;
module;
};
static_assert(at_line_start == ^^{ import other; module; });

// Tokens made by tokenize (no preprocessing).
consteval { queue_injection(std::meta::tokenize("import other;")); } // expected-error {{cannot inject an import-declaration}}

// Block scope.
void f() {
  consteval { queue_injection(^^{ import other; }); }        // expected-error {{cannot inject an import-declaration}}
}

// Not module declarations: the names elsewhere, and a token sequence literal
// inside the tokens (data).
consteval { queue_injection(^^{ constexpr int import = 1; constexpr int module = import + 1; constexpr auto lit = ^^{ import other; }; }); }
static_assert(module == 2);

// A raw-token macro, and import at the start of a line in the arguments of
// a macro call (the preprocessor sees a directive there; rejected when the
// tokens are injected).
using seq = std::meta::token_sequence;
consteval seq imp(seq, seq) { return ^^{ import other; }; } consteval imp!(...) = imp;
imp!();                                                       // expected-error {{cannot inject an import-declaration}}
consteval seq ident(seq, seq a) { return a; } consteval ident!(...) = ident;
ident!(
import other;                                               // expected-error {{cannot inject an import-declaration}}
)
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fproc-macro -fexperimental-new-constant-interpreter -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note -x c++-module %s
