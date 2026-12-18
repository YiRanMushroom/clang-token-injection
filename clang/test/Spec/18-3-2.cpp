// recon/spec/behavior.md 18.3 (GEN-VIEW-TOKEN-SEQ-LAYOUT): a token sequence
// printed as a value in the generated view is laid out like the code it
// holds: "^^{" ends its line, the tokens follow over several lines in the
// file's clang-format layout, "}" closes on a line of its own. Here the body
// of a members table (as the JNI study's generator writes them) with two
// member functions.

// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && mkdir -p %t
// RUN: cp %s %t/a.cpp && echo "BasedOnStyle: LLVM" > %t/.clang-format
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -fprint-generated=%t/a.cpp.gen.cpp %t/a.cpp
// RUN: FileCheck %s --match-full-lines --strict-whitespace < %t/a.cpp.gen.cpp

#include <meta>

template <class Tag> struct members;
struct circle;
consteval {
  queue_injection(^^{
    template <> struct members<circle> {
      static constexpr std::meta::token_sequence body = ^^{ double area() const { return 2.0 * 3.0; } int radius() const { static const int r = 3; return r; } };
    };
  });
}

//      CHECK:template <> struct members<::circle> {
// CHECK-NEXT:  static constexpr ::std::meta::token_sequence body = ^^{
// CHECK-NEXT:    double area() const { return 2.0 * 3.0; }
// CHECK-NEXT:    int radius() const {
// CHECK-NEXT:      static const int r = 3;
// CHECK-NEXT:      return r;
// CHECK-NEXT:    }
// CHECK-NEXT:  };
// CHECK-NEXT:};
