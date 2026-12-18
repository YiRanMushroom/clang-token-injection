// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify -DSTD -I %S/Inputs/exception-stdlib %s -fexperimental-new-constant-interpreter

// __builtin_constexpr_diag (P2758, R12) and std::constexpr_print_str,
// constexpr_warning_str, consteval_error_str of the resource <meta>, with no
// standard library and with a minimal one (STD). Kind 0 = print (note),
// 1 = warning, 2 = error that ends the evaluation, 3 = error that returns;
// | 16 = at the caller's call. Two forms: GCC's
// (kind, tag, msg) with string literals or objects with data() and size(),
// and (kind, tag, tag_len, msg, msg_len).
//
// Adapted in part from brevzin/llvm-project@f5231523
// (clang/test/SemaCXX/constexpr-diag.cpp); that test itself is
// SemaCXX/constexpr-diag.cpp.

#include <meta>

using size_t = decltype(sizeof 0);

constexpr bool say() {
  __builtin_constexpr_diag(0, "", 0, "hello from constant evaluation", 30); // expected-note {{constexpr message: hello from constant evaluation}}
  return true;
}
static_assert(say());

constexpr bool warn_odd(int a) {
  if (a % 2 == 1)
    __builtin_constexpr_diag(1, "odd-argument", 12, "argument is odd", 15); // expected-warning {{constexpr message with tag 'odd-argument': argument is odd}}
  return true;
}
static_assert(warn_odd(2));
static_assert(warn_odd(3));

// At run time the call has no effect.
bool runtime(int i) { return warn_odd(i); }

// char8_t messages.
constexpr bool u8msg() {
  const char8_t *m = u8"utf-8 é";
  __builtin_constexpr_diag(0, "", 0, m, 8); // expected-note {{constexpr message: utf-8 é}}
  return true;
}
static_assert(u8msg());

// GCC's form: string literals, or objects with data() and size().
struct View {
  const char *p;
  size_t n;
  constexpr const char *data() const { return p; }
  constexpr size_t size() const { return n; }
};
struct View8 {
  const char8_t *p;
  constexpr const char8_t *data() const { return p; }
  constexpr int size() const { return 3; }
};
constexpr bool gcc_form() {
  __builtin_constexpr_diag(1, "gcc_tag", "literal message"); // expected-warning {{constexpr message with tag 'gcc_tag': literal message}}
  __builtin_constexpr_diag(0, View{"tagged", 3}, View{"from a view, cut", 11}); // expected-note {{constexpr message with tag 'tag': from a view}}
  View v{"lvalue view", 11};
  __builtin_constexpr_diag(0, "", v); // expected-note {{constexpr message: lvalue view}}
  __builtin_constexpr_diag(0, "", View8{u8"u8!"}); // expected-note {{constexpr message: u8!}}
  return true;
}
static_assert(gcc_form());

// | 16: the message is reported at the call of the function calling the
// builtin.
constexpr void report(const char *what) {
  __builtin_constexpr_diag(17, "", View{what, 9});
}
constexpr bool at_caller() {
  report("at caller"); // expected-warning {{constexpr message: at caller}}
  return true;
}
static_assert(at_caller());

// Misuse is not a constant expression: a bad tag, a bad kind.
constexpr bool bad_tag() {
  __builtin_constexpr_diag(1, "no spaces", 9, "x", 1); // expected-note {{tag of a constexpr message may only contain letters, digits, '_', '-', and '='}}
  return true;
}
static_assert(bad_tag()); // expected-error {{static assertion expression is not an integral constant expression}} \
                          // expected-note {{in call to 'bad_tag()'}}
constexpr bool bad_kind() {
  __builtin_constexpr_diag(4, "", "x"); // expected-note {{kind of a constexpr message must be 0, 1, 2 or 3, plus 16 and 32 or not, not 4}}
  return true;
}
static_assert(bad_kind()); // expected-error {{static assertion expression is not an integral constant expression}} \
                           // expected-note {{in call to 'bad_kind()'}}

// An error ends the evaluation: nothing after it is reported. The evaluation
// is constexpr-erroneous: the variable is invalid, not diagnosed again as
// non-constant, and neither are its uses.
constexpr int stops(int a) {
  __builtin_constexpr_diag(0, "", 0, "before", 6); // expected-note {{constexpr message: before}}
  if (a == 0) {
    __builtin_constexpr_diag(2, "first", 5, "first error", 11); // expected-error {{constexpr message with tag 'first': first error}}
    __builtin_constexpr_diag(2, "second", 6, "second error", 12);
    __builtin_constexpr_diag(0, "", 0, "after", 5);
  }
  return a;
}
constexpr int bad = stops(0);
static_assert(bad == 0);

// The library's error, from an immediate invocation: reported once per
// evaluation, at the call in user code; for a constexpr variable not again by
// the immediate invocation in its initializer.
consteval int lib_error(int a) {
  if (a < 0)
    std::consteval_error_str("lib-err", "negative"); // expected-error 2 {{constexpr message with tag 'lib-err': negative}}
  return a;
}
static_assert(lib_error(1) == 1);
static_assert(lib_error(-1) == -1);
constexpr int lib_bad = lib_error(-1);

// Arity and argument types are checked.
void check_args(int i) {
  __builtin_constexpr_diag(2, "", 0, "x");        // expected-error {{'__builtin_constexpr_diag' takes 3 or 5 arguments, not 4}}
  __builtin_constexpr_diag(2, 1, 0, "x", 1);      // expected-error {{argument 2 of '__builtin_constexpr_diag' must be a pointer to 'char'}}
  __builtin_constexpr_diag(2, "", 0, 1, 1);       // expected-error {{argument 4 of '__builtin_constexpr_diag' must be a pointer to 'char' or 'char8_t'}}
  __builtin_constexpr_diag("", "", 0, "x", 1);    // expected-error {{argument 1 of '__builtin_constexpr_diag' must be an integer}}
  __builtin_constexpr_diag(0, u8"", "x");         // expected-error {{argument 2 of '__builtin_constexpr_diag' must be a string literal or an object with data() returning a pointer to 'char' and size()}}
  __builtin_constexpr_diag(0, "", i);             // expected-error {{argument 3 of '__builtin_constexpr_diag' must be a string literal or an object with data() returning a pointer to 'char' or 'char8_t' and size()}}
}

// The library: messages are reported at the call in user code.
constexpr bool lib() {
  std::constexpr_print_str("printed"); // expected-note {{constexpr message: printed}}
  std::constexpr_print_str(u8"printed u8"); // expected-note {{constexpr message: printed u8}}
  std::constexpr_print_str("lib-tag", "tagged"); // expected-note {{constexpr message with tag 'lib-tag': tagged}}
  std::constexpr_warning_str("w", "careful"); // expected-warning {{constexpr message with tag 'w': careful}}
  return true;
}
static_assert(lib());

// constexpr_error_str reports and returns: every error of a loop is reported,
// and so is what follows them.
constexpr bool all_errors() {
  const char *bad[] = {"line 1", "line 3"};
  for (const char *b : bad)
    std::constexpr_error_str("schema", b); // expected-error {{constexpr message with tag 'schema': line 1}} \
                                           // expected-error {{constexpr message with tag 'schema': line 3}}
  std::constexpr_print_str("after the errors"); // expected-note {{constexpr message: after the errors}}
  return true;
}
static_assert(all_errors());
consteval {
  std::constexpr_error_str("blk", "one"); // expected-error {{constexpr message with tag 'blk': one}}
  std::constexpr_error_str("blk", "two"); // expected-error {{constexpr message with tag 'blk': two}}
}
