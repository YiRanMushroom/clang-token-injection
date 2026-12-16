// R2 K3 (spec 3a.2, -fexperimental-macro-support): code completion in a part
// kept to be read at an instantiation is reached where an instantiation reads
// it, with the actual types: names a macro or a block declared are offered.
// A kept function body that no instantiation read by the end of the
// translation unit is read at the definition, as without the option; a kept
// member list, expression or generic lambda body is read only at an
// instantiation.
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -code-completion-at=%s:27:17 %s | FileCheck --check-prefix=DECL %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -code-completion-at=%s:31:20 %s | FileCheck --check-prefix=BLOCK %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -code-completion-at=%s:36:22 %s | FileCheck --check-prefix=NOINST %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -code-completion-at=%s:39:57 %s | FileCheck --check-prefix=MEMBER %s
// DECL: COMPLETION: v : [#int#]v
// DECL: COMPLETION: w : [#int#]w
// BLOCK: COMPLETION: injected_k : [#int#]injected_k
// NOINST: COMPLETION: local_v : [#int#]local_v
// MEMBER: COMPLETION: member_local : [#int#]member_local
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;
struct Pt { int v; int w; };
consteval seq copy_pt(seq a, seq n) { return ^^{ Pt \(n){(\(a)).v, 2}; }; }
consteval decl!(this Pt, ...) = copy_pt;
consteval seq twice_impl(seq, seq a) { return ^^{ ((\(a)) * 2) }; }
consteval twice!(...) = twice_impl;
template <class T> int f(T t) {
  t.decl!(t_copy);
  return t_copy.v;
}
template <class T> struct S {
  consteval { queue_injection(^^{ int injected_k = 3; }); }
  int g() { return injected_k; }
};
int r = f(Pt{}) + S<int>{}.g();
template <class T> int h(T t) {
  int local_v = 1;
  return twice!(t) + local_v;
}
template <class T> struct U {
  int m(T t) { int member_local = 2; return twice!(t) + member_local; }
};
int r2 = U<int>{}.m(1);
