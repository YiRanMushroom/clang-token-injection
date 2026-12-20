// A local variable named from another function through an injected token
// sequence. Reflecting it in a consteval block crosses the block, which names
// the block; the injected token of its reflection names it in the other
// function, ill-formed as in standard C++. The notes show where the token was
// written and where it was injected, not the buffer the token was made in.

// REQUIRES: cxx-stdlib
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection \
// RUN:   -fsyntax-only -fno-caret-diagnostics %s 2>&1 | FileCheck %s

#include <meta>
using namespace std::meta;

int in_block() {
  int loc = 5;
  consteval { queue_injection(^^::, ^^{ int steal() { return \(^^loc); } }); }
  return loc;
}
// CHECK: local-escape.cpp:[[@LINE-3]]:66: error: cannot take the reflection of a local entity for which there is an intervening consteval block

int made_token() {
  int loc = 5;
  static constexpr info r = ^^loc;
  consteval { queue_injection(^^::, ^^{ int steal2() { return \(r); } }); }
  return loc;
}
// CHECK: local-escape.cpp:[[@LINE-3]]:3: error: reference to local variable 'loc' declared in enclosing function 'made_token'
// CHECK-NEXT: local-escape.cpp:[[@LINE-4]]:63: note: expanded from here
// CHECK-NEXT: local-escape.cpp:[[@LINE-5]]:3: note: in token sequence injected here
// CHECK-NEXT: local-escape.cpp:[[@LINE-8]]:7: note: 'loc' declared here
// CHECK-NOT: scratch space
