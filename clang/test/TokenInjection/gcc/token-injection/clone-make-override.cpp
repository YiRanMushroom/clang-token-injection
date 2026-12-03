// Converted from gcc/testsuite/g++.dg/token-injection/clone-make-override.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §2.8 — make_override(d): a new declaration description that is declared `override`; not available for templates
// §4.1: "Transformations: description in, new description out (composable)";
// "clone declared 'override' (not for templates)".
// dg2lit: was { dg-prune-output "in token sequence injected here" }

#include <meta>

struct Base {
  virtual ~Base() = default;
  virtual int f(int x) const { return x; }
  virtual void g() { }
  int not_virtual(int x) { return x; }
  template <class T> T tmpl(T t) { return t; }
};

struct Derived : Base {
  consteval {
    auto d = make_override(declaration_of(^^Base::f));
    queue_injection(^^{ public: \(d) { return p0 + 100; } });
  }
};

static_assert(is_override(^^Derived::f));
static_assert(is_virtual(^^Derived::f));
static_assert(is_const(type_of(^^Derived::f)));   // the cv-qualifier was cloned

// The input description is unchanged: make_override returns a new one.
struct Derived2 : Base {
  consteval {
    auto plain = declaration_of(^^Base::g);
    auto over = make_override(plain);
    if (plain == over) throw "make_override must return a new description";
    if (!is_declaration_spec(over)) throw "result must be a declaration description";
    queue_injection(^^{ public: \(over) { } });
  }
};
static_assert(is_override(^^Derived2::g));

// `override` on a clone of a non-virtual function is an ordinary error at
// injection: nothing in the base is overridden.
struct Derived3 : Base {
  consteval {
    auto d = make_override(declaration_of(^^Base::not_virtual));
    queue_injection(^^{ public: \(d) { return p0; } });   // expected-error {{}}
  }
};

// Renaming and override together: the renamed function overrides nothing.
struct Derived4 : Base {
  consteval {
    // (reported at the name's token)
    auto d = make_override(declaration_of(^^Base::f, {.name = ^^{ f_renamed }}));   // expected-error {{}}
    queue_injection(^^{ public: \(d) { return p0; } });
  }
};

// "not for templates": refused when make_override is evaluated.
// DECIDED: the paper does not say how the refusal is reported; here every
// misuse of the cloning functions is an error at the call (the evaluation is
// not a constant expression), not a std::meta::exception.
constexpr auto bad1 = make_override(declaration_of(^^Base::tmpl));   // expected-error {{}}

// Only declaration descriptions are accepted.
constexpr auto bad2 = make_override(^^Base::f);   // expected-error {{}}

// DECISION NEEDED: make_override applied twice, or to a clone of a function that is already `override` or `final`.
// Assumed: idempotent; `final` on the source is not carried over (a clone of
// a final function with override would otherwise be uninjectable anyway).
struct Mid : Base { int f(int x) const override { return x * 2; } };
struct Leaf : Mid {
  consteval {
    auto d = make_override(make_override(declaration_of(^^Mid::f)));
    queue_injection(^^{ public: \(d) { return p0 * 3; } });
  }
};
static_assert(is_override(^^Leaf::f));
