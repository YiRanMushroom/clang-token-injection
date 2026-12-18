// REQUIRES: cxx-stdlib
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexpansion-depth=8 -fsyntax-only -DMACRO %s 2>&1 | FileCheck %s --check-prefix=MACRO
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexpansion-depth=8 -fsyntax-only -DTRIAL %s 2>&1 | FileCheck %s --check-prefix=TRIAL
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexpansion-depth=8 -fsyntax-only -DMETA %s 2>&1 | FileCheck %s --check-prefix=META

// Spec 0.1: every route by which generated code can generate the same code
// again stops at -fexpansion-depth (found looking for A1's cause): what a
// macro implementation queues where the call stands, a check of
// is_well_formed in the tokens a check parses, and queue_meta_function in the
// metafunction it applies. Each used to recurse until the stack ran out.

#include <meta>
using namespace std::meta;
using seq = token_sequence;

#ifdef MACRO
consteval seq m_impl(seq, seq) {
  queue_injection(^^{ m!() });
  return ^^{ };
}
consteval m!(...) = m_impl;
m!()
// MACRO: error: nested macro expansions and injections exceeded maximum depth of 8
#endif

#ifdef TRIAL
consteval bool check() {
  return is_well_formed(^^{ consteval { if (!check()) throw 1; } });
}
consteval { (void)check(); }
// TRIAL: error: nested macro expansions and injections exceeded maximum depth of 8
#endif

#ifdef META
consteval void again(info r) { queue_meta_function(r, ^^again); }
struct S {};
consteval { again(^^S); }
// META: error: nested metafunctions applied with 'queue_meta_function' exceeded maximum depth of 8
#endif
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fexpansion-depth=8 -fsyntax-only -DMACRO %s 2>&1 | FileCheck %s --check-prefix=MACRO
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fexpansion-depth=8 -fsyntax-only -DTRIAL %s 2>&1 | FileCheck %s --check-prefix=TRIAL
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fexpansion-depth=8 -fsyntax-only -DMETA %s 2>&1 | FileCheck %s --check-prefix=META
