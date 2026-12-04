// Converted from gcc/testsuite/g++.dg/token-injection/template-template-late-name-lookup.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §2.1 — names injected at instantiation are invisible to the template's own non-dependent code
// §2.1 describes this and leaves it open ("For now, we simply note this
// problem"): lookup during the initial parse of the template cannot find a
// member that a consteval block will only inject at instantiation.  The
// paper's workaround is to inject the using code too, as fixed tokens.
// Nothing here is a project decision: both halves follow from two-phase lookup.

#include <meta>

consteval void inject_helpers(std::meta::info t) {
  queue_injection(^^{ static constexpr int helper() { return \(std::meta::reflect_constant(static_cast<int>(size_of(t)))); } });
  queue_injection(^^{ template <class U> static constexpr int vt = sizeof(U) + helper(); });
}

// The workaround: the code that names the injected members is injected as well.
consteval void inject_user() {
  queue_injection(^^{ constexpr int use() const { return helper() + vt<char>; } });
}

template <class T>
struct Late {
  consteval { inject_helpers(^^T); }      // depends on T: runs at instantiation
  consteval { inject_user(); }

  // Not tested: `this->helper()` / `Late::helper()`.  They name a member of
  // the current instantiation that does not exist at the definition and the
  // class has no dependent base, which [temp.dep.type] makes ill-formed, no
  // diagnostic required.
};

static_assert(Late<char>().use() == 1 + 2);
static_assert(Late<int>().use() == sizeof(int) + 1 + sizeof(int));

// Written directly, the same names are not found when the template is parsed.
template <class T>
struct Direct {
  consteval { inject_helpers(^^T); }

  constexpr int a() const { return helper(); }     // expected-error {{}}
  constexpr int b() const { return vt<char>; }     // expected-error {{}}
};
