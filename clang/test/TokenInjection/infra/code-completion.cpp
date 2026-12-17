// Code completion (-code-completion-at) on what macro calls, consteval
// blocks and decorators produce: names at namespace scope, members of a
// class completed by a macro call or a decorator, of a replaced class, of a
// specialization whose members waited for instantiation, and right after a
// macro call in a class body or a block.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -code-completion-at=%s:69:14 %s 2>/dev/null | FileCheck --check-prefix=NS %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -code-completion-at=%s:70:13 %s 2>/dev/null | FileCheck --check-prefix=ORIG %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -code-completion-at=%s:71:18 %s 2>/dev/null | FileCheck --check-prefix=WITH %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -code-completion-at=%s:72:34 %s 2>/dev/null | FileCheck --check-prefix=ADDED %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -code-completion-at=%s:73:18 %s 2>/dev/null | FileCheck --check-prefix=TMPL %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -code-completion-at=%s:74:17 %s 2>/dev/null | FileCheck --check-prefix=SIG %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -code-completion-at=%s:77:9 %s 2>/dev/null | FileCheck --check-prefix=THIS %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -code-completion-at=%s:82:13 %s 2>/dev/null | FileCheck --check-prefix=AFTERCLASS %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -code-completion-at=%s:86:4 %s 2>/dev/null | FileCheck --check-prefix=AFTERBLOCK %s

// NS: COMPLETION: made_by_macro : [#int#]made_by_macro(<#int first#>, <#int second#>)
// ORIG: COMPLETION: repl_fn : [#int#]repl_fn(<#int gamma#>)
// ORIG: COMPLETION: repl_member : [#int#]repl_member
// WITH: COMPLETION: after_macro : [#int#]after_macro
// WITH: COMPLETION: macro_field : [#int#]macro_field
// ADDED: COMPLETION: added_a : [#int#]added_a
// ADDED: COMPLETION: added_fn : [#int#]added_fn(<#int delta#>)
// ADDED: COMPLETION: own : [#int#]own
// ADDED: COMPLETION: own_fn : [#int#]own_fn()
// TMPL: COMPLETION: a : [#int#]a
// TMPL: COMPLETION: waits_field : [#int#]waits_field
// TMPL: COMPLETION: z : [#int#]z
// SIG: OVERLOAD: [#int#]made_by_macro(<#int first#>, int second)
// THIS: COMPLETION: added_a : [#int#]added_a
// THIS: COMPLETION: added_fn : [#int#]added_fn(<#int delta#>)
// AFTERCLASS: COMPLETION: m1 : [#int#]m1
// AFTERBLOCK: COMPLETION: k2 : [#int#]k2

#include <meta>

consteval std::meta::token_sequence mkfn_impl(std::meta::token_sequence, std::meta::token_sequence name) {
  return ^^{ int \(name)(int first, int second) { return first + second; } };
}
consteval mkfn!(...) = mkfn_impl;
consteval std::meta::token_sequence field_impl(std::meta::token_sequence, std::meta::token_sequence n) {
  return ^^{ int \(n) = 0; };
}
consteval field!(...) = field_impl;
consteval std::meta::token_sequence begin_decl_impl(std::meta::token_sequence, std::meta::token_sequence n) {
  return ^^{ int \(n) = };
}
consteval begin_decl!(...) = begin_decl_impl;
consteval std::meta::decorator_result outside(std::meta::info) {
  return std::meta::define_outside(^^{ int helper_of_dec(int beta) { return beta; } });
}
consteval std::meta::decorator_result swap_out(std::meta::info) {
  return std::meta::replace(^^{ struct Orig { int repl_member; int repl_fn(int gamma); }; });
}
consteval std::meta::decorator_result add_two(std::meta::info) {
  return std::meta::add_members(^^{ int added_a = 1; int added_fn(int delta) { return delta; } int added_def(int e = 4) { return e; } });
}

mkfn!(made_by_macro)
consteval { std::meta::queue_injection(^^{ int injected_fn(int alpha) { return alpha; } }); }
@outside struct Gen { int g = 0; };
@swap_out struct Orig { };
@add_two struct Added { int own = 0; int own_fn(); };
struct WithMacro { field!(macro_field) int after_macro = 0; };
template <class T> struct Tmpl { int a; field!(waits_field) int z; };

void use() {
  made_by_macro(1, 2);
  Orig r; r.repl_member = 1;
  WithMacro w; w.after_macro = 1;
  Added ad; Added *pa = &ad; pa->own = 1;
  Tmpl<int> t; t.a = 1;
  made_by_macro(1, 2);
}
int Added::own_fn() {
  this->own = 1;
  return 0;
}
struct After {
  field!(m1)
  int m2 = m1;
};
void blk() {
  begin_decl!(k2) 5;
  k2 = 1;
}

// The default argument of an injected member, and of a member written by a
// preprocessor macro, is shown although it is not one piece of a file.
#define MAKE_DEF int macro_def(int m = 7) { return m; }
struct ByDefine { MAKE_DEF };
void defaults(Added *pa, ByDefine *pb) {
  pa->added_def( );
  pb->macro_def( );
}
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -code-completion-at=%s:72:34 %s 2>/dev/null | FileCheck --check-prefix=DEFARG %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -code-completion-at=%s:95:7 %s 2>/dev/null | FileCheck --check-prefix=DEFMACRO %s
// DEFARG: COMPLETION: added_def : [#int#]added_def({#<#int e = 4#>#})
// DEFMACRO: COMPLETION: macro_def : [#int#]macro_def({#<#int m = 7#>#})
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -code-completion-at=%s:69:14 %s 2>/dev/null | FileCheck --check-prefix=NS %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -code-completion-at=%s:70:13 %s 2>/dev/null | FileCheck --check-prefix=ORIG %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -code-completion-at=%s:71:18 %s 2>/dev/null | FileCheck --check-prefix=WITH %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -code-completion-at=%s:72:34 %s 2>/dev/null | FileCheck --check-prefix=ADDED %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -code-completion-at=%s:73:18 %s 2>/dev/null | FileCheck --check-prefix=TMPL %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -code-completion-at=%s:74:17 %s 2>/dev/null | FileCheck --check-prefix=SIG %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -code-completion-at=%s:77:9 %s 2>/dev/null | FileCheck --check-prefix=THIS %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -code-completion-at=%s:82:13 %s 2>/dev/null | FileCheck --check-prefix=AFTERCLASS %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -code-completion-at=%s:86:4 %s 2>/dev/null | FileCheck --check-prefix=AFTERBLOCK %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -code-completion-at=%s:72:34 %s 2>/dev/null | FileCheck --check-prefix=DEFARG %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -code-completion-at=%s:95:7 %s 2>/dev/null | FileCheck --check-prefix=DEFMACRO %s
