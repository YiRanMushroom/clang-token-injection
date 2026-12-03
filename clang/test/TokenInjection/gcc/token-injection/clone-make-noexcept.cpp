// Converted from gcc/testsuite/g++.dg/token-injection/clone-make-noexcept.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §2.8 — cloning a declaration strips noexcept; make_noexcept(d) declares the clone noexcept
// "cloning a declaration will strip the noexcept by default so we can add it
// back (proper noexcept handling is still an open question)".
// dg2lit: was { dg-prune-output "in token sequence injected here" }

#include <meta>

struct Source {
  int plain(int x) { return x; }
  int nothrow(int x) noexcept { return x; }
  int cond(int x) noexcept(sizeof(int) == 4) { return x; }
  template <class T> T dependent(T t) noexcept(noexcept(T(t))) { return t; }
};

struct Clone {
  consteval {
    // stripped by default
    auto d1 = declaration_of(^^Source::nothrow, {.name = ^^{ stripped }});
    queue_injection(^^{ \(d1) { return p0; } });

    // added back, as §2.8 does: `if (is_noexcept(type_of(m))) d = make_noexcept(d);`
    auto d2 = make_noexcept(declaration_of(^^Source::nothrow, {.name = ^^{ restored }}));
    queue_injection(^^{ \(d2) { return p0; } });

    // added to a function that was not noexcept
    auto d3 = make_noexcept(declaration_of(^^Source::plain, {.name = ^^{ added }}));
    queue_injection(^^{ \(d3) { return p0; } });

    auto d4 = declaration_of(^^Source::plain);
    queue_injection(^^{ \(d4) { return p0; } });
  }
};

static_assert(noexcept(Source().nothrow(1)));
static_assert(!noexcept(Clone().stripped(1)));
static_assert(noexcept(Clone().restored(1)));
static_assert(noexcept(Clone().added(1)));
static_assert(!noexcept(Clone().plain(1)));
static_assert(is_noexcept(^^Clone::restored));
static_assert(!is_noexcept(^^Clone::stripped));

// make_noexcept returns a new description and composes with make_override.
struct B { virtual int v(int) const noexcept = 0; virtual ~B() = default; };
struct D : B {
  consteval {
    auto d = declaration_of(^^B::v);
    auto dn = make_noexcept(d);
    if (d == dn) throw "make_noexcept must return a new description";
    queue_injection(^^{ public: \(make_override(dn)) { return p0; } });
  }
};
static_assert(noexcept(D().v(1)));

// Without make_noexcept the override of a noexcept virtual is ill-formed
// (looser exception specification): the consequence of stripping.
struct D2 : B {
  consteval {
    auto d = make_override(declaration_of(^^B::v));
    queue_injection(^^{ public: \(d) { return p0; } });   // expected-error {{}}
  }
};

// DECISION NEEDED: noexcept on cloned declarations (the paper's own open question).
// Open: (a) a conditional noexcept(expr) - stripped like the plain form, and
// make_noexcept then makes it unconditionally noexcept, losing the condition;
// (b) a dependent noexcept on a template, where the operand names the
// source's template parameters; (c) whether make_noexcept is allowed on
// templates (make_override is not).  Assumed for (a) and (b): stripped;
// for (c): allowed.
struct Clone2 {
  consteval {
    auto c = declaration_of(^^Source::cond);
    queue_injection(^^{ \(c) { return p0; } });
    auto t = declaration_of(^^Source::dependent);
    queue_injection(^^{ \(t) { return p0; } });
    auto tn = make_noexcept(declaration_of(^^Source::dependent, {.name = ^^{ dependent_nx }}));
    queue_injection(^^{ \(tn) { return p0; } });
  }
};
static_assert(noexcept(Source().cond(1)));
static_assert(!noexcept(Clone2().cond(1)));
static_assert(noexcept(Source().dependent(1)));
static_assert(!noexcept(Clone2().dependent(1)));
static_assert(noexcept(Clone2().dependent_nx(1)));
