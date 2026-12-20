// The view's line map gives the place of the names written in template
// arguments too: a declaration named in a non-type argument (&ns::f) and a
// type named in a type argument (ns::T), each at its own column.

// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && mkdir -p %t
// RUN: cp %s %t/a.cpp && echo "BasedOnStyle: LLVM" > %t/.clang-format
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection \
// RUN:   -fsyntax-only -fprint-generated=%t/a.cpp.gen.cpp %t/a.cpp
// RUN: FileCheck %s --check-prefix=VIEW --match-full-lines < %t/a.cpp.gen.cpp
// RUN: FileCheck %s --match-full-lines --strict-whitespace < %t/a.cpp.gen.cpp.lines

#include <meta>
namespace ns {
int f(int i) { return i; }
struct T {};
template <auto F, class U> int call(int i) { return F(i); }
} // namespace ns
consteval { queue_injection(^^{ int use() { return ns::call<&ns::f, ns::T>(1); } }); }

// VIEW:      int use() { return ::ns::call<&::ns::f, ::ns::T>(1); }
//      CHECK:[[L:[0-9]+]]	use int (void)
// CHECK-NEXT:[[L]]	22	=ns
// CHECK-NEXT:[[L]]	26	=ns::call<&ns::f, ns::T> int (int)
// CHECK-NEXT:[[L]]	34	=ns
// CHECK-NEXT:[[L]]	38	=ns::f int (int)
// CHECK-NEXT:[[L]]	43	=ns
// CHECK-NEXT:[[L]]	47	=ns::T
