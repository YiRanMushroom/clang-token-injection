// recon/spec/behavior.md 19: -fconsteval-profile writes the report next to
// the output, also when one command compiles and links: next to the
// program, not next to the temporary object. Once, `clang++
// -fconsteval-profile p.cpp -o p` wrote it beside the temporary object
// (%TEMP%/p-<hash>.o.consteval-profile.txt).

// REQUIRES: cxx-stdlib-run
// RUN: rm -rf %t && mkdir -p %t && cd %t
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -fconsteval-profile %s -o %t/p
// RUN: FileCheck %s --input-file=%t/p.consteval-profile.txt
// CHECK: fib

// Several sources in one command: one report each, named after the program
// and the source (the link's -dumpdir).
// RUN: %clang -### -fconsteval-profile %s %s -o %t/q 2>&1 \
// RUN:   | FileCheck %s --check-prefix=TWO
// TWO: "-fconsteval-profile={{.*}}q-consteval-profile-link.consteval-profile.txt"
// With -c, beside the object as before; a file named is kept.
// RUN: %clang -### -c -fconsteval-profile %s -o %t/x.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=OBJ
// OBJ: "-fconsteval-profile"
// RUN: %clang -### -fconsteval-profile=%t/r.txt %s -o %t/p 2>&1 \
// RUN:   | FileCheck %s --check-prefix=NAMED
// NAMED: "-fconsteval-profile={{.*}}r.txt"

constexpr int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
static_assert(fib(10) == 55);
int main() {}
