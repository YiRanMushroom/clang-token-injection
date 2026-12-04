// Converted from gcc/testsuite/g++.dg/token-injection/immediate-block-scope.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// project extension (milestones-r1.md M4) — std::meta::immediate_injection(ts) in a consteval block at block scope: statements and local declarations
// PROJECT DESIGN (milestones-r1.md M4).

#include <meta>

int counter = 0;

int locals() {
  int a = 1;
  consteval {
    std::meta::immediate_injection(^^{ int b = a + 1; });
    std::meta::immediate_injection(^^{ int c = b + 1; ++counter; });
  }
  return a + b + c;             // 1 + 2 + 3; b and c are locals of this function
}

// Control flow: the injected statements are statements of the enclosing
// function.
int early_return(int x) {
  consteval {
    std::meta::immediate_injection(^^{ if (x < 0) return -1; });
    std::meta::immediate_injection(^^{ for (int i = 0; i < 3; ++i) x += i; });
  }
  return x;
}

// Injected statement by statement in a loop.
int unrolled() {
  int sum = 0;
  consteval {
    for (int i = 1; i <= 4; ++i)
      std::meta::immediate_injection(^^{ sum += \(std::meta::reflect_constant(i)); });
  }
  return sum;
}

// A nested block of the function.
int nested(bool flag) {
  int r = 0;
  if (flag) {
    consteval { std::meta::immediate_injection(^^{ int local = 5; r = local; }); }
    r += local;
  }
  return r;
}

// DECISION NEEDED: a consteval block cannot name the enclosing function's locals in its own code, but the injected tokens can.
// Same as queued injection (m3 block-scope tests); stated here because
// "later code in the same evaluation sees the declarations" cannot mean the
// block's own C++ code naming `b`: that code was parsed before the block ran.
int own_code() {
  consteval {
    std::meta::immediate_injection(^^{ int b = 1; });
    // int c = b;               // would be an error: `b` did not exist when this block was parsed
    std::meta::immediate_injection(^^{ int c = b; });
  }
  return c;
}

int main() {
  if (locals() != 6 or counter != 1) __builtin_abort();
  if (early_return(-5) != -1 or early_return(1) != 4) __builtin_abort();
  if (unrolled() != 10) __builtin_abort();
  if (nested(true) != 10 or nested(false) != 0) __builtin_abort();
  if (own_code() != 1) __builtin_abort();
}
