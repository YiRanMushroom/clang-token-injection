// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s

// Spec 17.5: gtl::conditional_compile! and gtl::declared!.

#include <gtl/syntax>

constexpr int GL_VERSION = 46;
void glGenBuffersARB();
namespace ns { int member; }

gtl::conditional_compile!{
  if (GL_VERSION >= 46) {
    constexpr int path = 1;
  } else if (gtl::declared!(glGenBuffersARB)) {
    constexpr int path = 2;
  } else {
    constexpr int path = 3;
  }
}
static_assert(path == 1);

// The untaken blocks are never parsed: only their brackets pair.
gtl::conditional_compile!{
  if (GL_VERSION < 46) {
    this is not C++ ( [ ] ) ;
  } else if (gtl::declared!(glGenBuffersARB)) {
    constexpr int second = 2;
  }
}
static_assert(second == 2);

// No true condition and no else: nothing.
gtl::conditional_compile!{ if (false) { int nothing; } }

// declared!: qualified or not.
static_assert(gtl::declared!(glGenBuffersARB) && gtl::declared!(ns::member));
static_assert(!gtl::declared!(glNotDeclared) && !gtl::declared!(ns::other));

// In a class and in a function; nested in the chosen block.
struct S {
  gtl::conditional_compile!{
    if (sizeof(int) == 4) {
      int a;
      gtl::conditional_compile!{ if (true) { int b; } else { int c; } }
    } else {
      long a;
    }
  }
};
static_assert(sizeof(S) == 2 * sizeof(int));
constexpr int in_function() {
  int r = 0;
  gtl::conditional_compile!{ if (GL_VERSION == 46) { r = 46; } else { r = -1; } }
  return r;
}
static_assert(in_function() == 46);

// expected-no-diagnostics
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
