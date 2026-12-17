// recon/spec/behavior.md 18.1: completion in a token sequence literal, without
// a recorded injection, offers names of the scope where the literal is written.
#include <meta>
namespace app { int port = 8080; }
struct Box { int width; };
int max_users;
consteval std::meta::token_sequence qualified() { return ^^{ int copy = app::po; }; }
consteval std::meta::token_sequence ordinary() { return ^^{ int copy = max_u; }; }
consteval std::meta::token_sequence member(Box b) { return ^^{ int copy = b.wi; }; }
consteval std::meta::token_sequence interp() { return ^^{ int copy = \(max_u); }; }
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -code-completion-at=%s:7:80 %s | FileCheck --check-prefix=QUAL %s
// QUAL: COMPLETION: port : [#int#]port
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -code-completion-at=%s:8:77 %s | FileCheck --check-prefix=ORD %s
// ORD: COMPLETION: max_users : [#int#]max_users
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -code-completion-at=%s:9:79 %s | FileCheck --check-prefix=MEM %s
// MEM: COMPLETION: width : [#int#]width
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -code-completion-at=%s:10:77 %s | FileCheck --check-prefix=INTERP %s
// INTERP: COMPLETION: max_users : [#int#]max_users
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -code-completion-at=%s:7:80 %s | FileCheck --check-prefix=QUAL %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -code-completion-at=%s:8:77 %s | FileCheck --check-prefix=ORD %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -code-completion-at=%s:9:79 %s | FileCheck --check-prefix=MEM %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -code-completion-at=%s:10:77 %s | FileCheck --check-prefix=INTERP %s
