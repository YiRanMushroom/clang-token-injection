// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
//
// P4101: a variable that is not constexpr initialized with a consteval-only
// value. Behaviour as the GCC fork: fine in an immediate function context
// (also with constant initialization, also a static local), escalates in an
// immediate-escalating function (a lambda), ill-formed in a constexpr
// function, which is not immediate-escalating.

using info = decltype(^^int);

constexpr info r = ^^int;

const info &gref = r; // expected-error {{'gref' is initialized with a consteval-only value but is not declared constexpr}} \
                      // expected-note {{a reference to the immediate object 'r' is a consteval-only value}}

consteval void in_consteval() {
  const info &ref = r;
  static const info &sref = r;
  info copy = ref;
  static_assert(ref == ^^int);
}

constexpr void in_constexpr() {
  const info &ref = r; // expected-error {{'ref' is initialized with a consteval-only value but is not declared constexpr}} \
                       // expected-note {{a reference to the immediate object 'r' is a consteval-only value}}
}

auto in_lambda = [] { const info &ref = r; return ref; };
static_assert(in_lambda() == ^^int);

void not_escalating() {
  (void)in_lambda(); // expected-error {{consteval-only value outside an immediate function context}} \
                     // expected-note {{a reflection is a consteval-only value}}
}
