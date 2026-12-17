// Code completion in the arguments of a macro call: the arguments are parsed
// as expressions where the call is (locals, members and the overloads of a
// call in an argument are seen).
#include <meta>
consteval std::meta::token_sequence twice_impl(std::meta::token_sequence,
                                               std::meta::token_sequence a) {
  return ^^{ ((\(a)) * 2) };
}
consteval twice!(...) = twice_impl;
struct P { int field; int get(long) const; };
int f(P p) {
  int local = 1;
  return twice!(local + p.get(p.field));
}
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only \
// RUN:   -code-completion-at=%s:13:17 %s | FileCheck -check-prefix=CC1 %s
// CC1: COMPLETION: local : [#int#]local
// CC1: COMPLETION: p : [#P#]p
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only \
// RUN:   -code-completion-at=%s:13:27 %s | FileCheck -check-prefix=CC2 %s
// CC2: COMPLETION: field : [#int#]field
// CC2: COMPLETION: get : [#int#]get(<#long#>)[# const#]
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only \
// RUN:   -code-completion-at=%s:13:31 %s | FileCheck -check-prefix=CC3 %s
// CC3: OVERLOAD: [#int#]get(<#long#>)
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only \
// RUN:   -code-completion-at=%s:13:17 %s | FileCheck -check-prefix=CC4 %s
// CC4-NOT: OVERLOAD
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only \
// RUN:   -code-completion-at=%s:13:17 %s | FileCheck -check-prefix=CC1 %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only \
// RUN:   -code-completion-at=%s:13:27 %s | FileCheck -check-prefix=CC2 %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only \
// RUN:   -code-completion-at=%s:13:31 %s | FileCheck -check-prefix=CC3 %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only \
// RUN:   -code-completion-at=%s:13:17 %s | FileCheck -check-prefix=CC4 %s
