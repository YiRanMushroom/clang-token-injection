// recon/spec/behavior.md 18.3: the view's line map gives the place of each
// name the view writes that refers to a declaration, "<line>\t<column>\t=<key>"
// (1-based byte column in the formatted view), so clangd tells apart names
// such as the two x of x.x. A name written inside a function's declarator
// (here the parameter's type) has none.

// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && mkdir -p %t
// RUN: cp %s %t/a.cpp && echo "BasedOnStyle: LLVM" > %t/.clang-format
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -fprint-generated=%t/a.cpp.gen.cpp %t/a.cpp
// RUN: FileCheck %s --check-prefix=VIEW --match-full-lines < %t/a.cpp.gen.cpp
// RUN: FileCheck %s --match-full-lines --strict-whitespace < %t/a.cpp.gen.cpp.lines

#include <meta>
namespace demo {
struct S { int x; };
inline int count = 2;
} // namespace demo
consteval { queue_injection(^^{ int pick(demo::S x) { return x.x + demo::count; } }); }

// VIEW:      int pick(::demo::S x) { return x.x + ::demo::count; }
//      CHECK:[[L:[0-9]+]]	pick int (struct demo::S)
// CHECK-NEXT:[[L]]	32	=x
// CHECK-NEXT:[[L]]	34	=demo::S::x
// CHECK-NEXT:[[L]]	40	=demo
// CHECK-NEXT:[[L]]	46	=demo::count
