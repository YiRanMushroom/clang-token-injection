// Converted from gcc/testsuite/g++.dg/token-injection/macro-exit-assert-text.C by dg2lit.py
//
// P4380R1 §3.2, project form (raw-token macro) — M5 exit: an assertion macro that, on failure, reports source_text_of and source_location_of of its argument
// PROJECT DESIGN (milestones-r1.md M4/M5): a raw-token macro is an ordinary
// consteval function `(token_sequence receiver, token_sequence args)`;
// `assert_that!(e)` passes the raw tokens of `e` as `args`.  M5 adds the queries that work on such an argument:
// `source_text_of`, `source_location_of`, and `macro_expansion_context()`.
// The paper's `check` (§3.2) also decomposes the comparison through
// expression queries, which the project does not provide (不做); a raw-token
// variant that finds the comparison by walking tokens is check-token-walk.C.
// Adapted: the report goes to globals the test inspects, not to std::println;
// statement form `do { } while (false)`, completed by the `;` after the
// invocation.

#include <meta>
#include <optional>
#include <source_location>
#include <string_view>
#include <utility>

int failures = 0;
std::string_view last_text;
std::string_view last_function;
unsigned last_line = 0;

void assert_fail(char const* text, char const* file, unsigned line, char const* function) {
  ++failures;
  last_text = text;
  last_line = line;
  (void) file;
  last_function = function;
}

consteval auto assert_that(std::meta::token_sequence, std::meta::token_sequence cond) -> std::meta::token_sequence {
  // TODO(api): source_text_of(token_sequence) -> string_view and
  // source_location_of(token_sequence) -> source_location, valid for a
  // sequence that is a macro argument (query-source-text.C,
  // query-source-location.C).
  auto const text = std::meta::str_lit(source_text_of(cond));
  auto const sloc = source_location_of(cond);
  // The enclosing function's name, from the expansion context
  // (macro-expansion-context.C).
  std::meta::info ctx = std::meta::macro_expansion_context();
  auto const where = std::meta::str_lit(has_identifier(ctx) ? identifier_of(ctx) : "?");

  // Raw tokens: the argument is parenthesized and written once.
  return ^^{
    do {
      if (!static_cast<bool>((\(cond)))) {
        ::assert_fail(\(text), \(std::meta::str_lit(sloc.file_name())), \(std::meta::reflect_constant(sloc.line())), \(where));
      }
    } while (false)
  };
}

int calls = 0;
int f() { ++calls; return 1; }
int g() { ++calls; return 2; }

void in_helper() {
  assert_that!(1 + 1 == 3);
}

int main() {
  // Passing: nothing recorded, the argument evaluated once.
  assert_that!(f() == 1);
  if (failures != 0 || calls != 1) __builtin_abort();

  // Failing: the text is the argument as written.
  assert_that!(f() == g()); unsigned line1 = __LINE__;
  if (failures != 1 || calls != 3) __builtin_abort();
  if (last_text != "f() == g()") __builtin_abort();
  if (last_line != line1) __builtin_abort();
  if (last_function != "main") __builtin_abort();

  // Whitespace and comments: the text as written between the first and the
  // last token (macro-query-source-text.C).
  assert_that!( f()   ==   g() /* never */ );
  if (failures != 2 || last_text != "f()   ==   g()") __builtin_abort();

  // The expansion context is the function the invocation is in.
  in_helper();
  if (failures != 3 || last_function != "in_helper" || last_text != "1 + 1 == 3") __builtin_abort();

  // Explicit conversion to bool.
  std::optional<int> none;
  assert_that!(none);
  if (failures != 4 || last_text != "none") __builtin_abort();

  // Low-precedence operators in the argument: the macro parenthesizes.
  bool flag = true;
  assert_that!(flag or f() == 2);
  if (failures != 4) __builtin_abort();

  // The whole bracket contents are the condition; a comma (here inside
  // < >) needs no wrapping, because the compiler does not split.
  assert_that!(std::pair<int, int>{1, 2}.second == 3);
  if (failures != 5) __builtin_abort();
  if (last_text != "std::pair<int, int>{1, 2}.second == 3") __builtin_abort();

  // One statement: usable as the body of an if/else.
  if (flag) assert_that!(flag); else assert_that!(false);
  if (failures != 5) __builtin_abort();
}

// RUN lines at the end: the test depends on its line numbers
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
