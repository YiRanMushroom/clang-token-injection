// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify=refl %s \
// RUN:   -fexperimental-new-constant-interpreter
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify=limited %s \
// RUN:   -fexperimental-new-constant-interpreter
// RUN: %clang_cc1 -std=c++26 -freflection -fconstexpr-steps=1048576 \
// RUN:   -fsyntax-only -verify=limited %s -fexperimental-new-constant-interpreter

// With -freflection the default constexpr step limit is raised (as GCC's
// -fconstexpr-ops-limit default, 2^33; here 2^32 - 1, the widest value of the
// option): a metaprogram over reflections takes millions of steps. Without
// -freflection, or with an explicit -fconstexpr-steps=, the limit is as
// before.

// refl-no-diagnostics

consteval int spin(int n) {
  int s = 0;
  for (int i = 0; i < n; ++i) // #loop
    s += i & 1;
  return s;
}

// Just above the default limit of 1048576 steps.
static_assert(spin(1100000) == 550000); // limited-error {{static assertion expression is not an integral constant expression}} limited-note {{in call to}}
// limited-note@#loop {{constexpr evaluation hit maximum step limit of 1048576}}
// limited-note@#loop {{use -fconstexpr-steps= to increase this limit}}
