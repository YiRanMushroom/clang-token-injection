// recon/spec/behavior.md 17.5, examples 1 and 2: gtl::conditional_compile!
// and the same chain written with gtl::IF!.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -DV=46 %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -DV=30 -DARB %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -DV=30 %s
// expected-no-diagnostics

#include <gtl/syntax>
#include <meta>

constexpr int GL_VERSION = V;
#ifdef ARB
void glGenBuffersARB();
#endif

namespace one {
gtl::conditional_compile!{
  if (GL_VERSION >= 46) {
    void draw_modern();
  } else if (gtl::declared!(glGenBuffersARB)) {
    void draw_vbo();
  } else {
    void draw_legacy();
  }
}
// with GL_VERSION == 46 reads as:  void draw_modern();
}

namespace two {
using gtl::IF;                        // or gtl::IF!(...) in full

IF!(GL_VERSION >= 46) {
  void draw_modern();
} ELIF!(gtl::declared!(glGenBuffersARB)) {
  void draw_vbo();
} ELSE! {
  void draw_legacy();
}
}

#if V == 46
#define PICKED(ns) (gtl::declared!(ns::draw_modern) && !gtl::declared!(ns::draw_vbo) && !gtl::declared!(ns::draw_legacy))
#elif defined(ARB)
#define PICKED(ns) (!gtl::declared!(ns::draw_modern) && gtl::declared!(ns::draw_vbo) && !gtl::declared!(ns::draw_legacy))
#else
#define PICKED(ns) (!gtl::declared!(ns::draw_modern) && !gtl::declared!(ns::draw_vbo) && gtl::declared!(ns::draw_legacy))
#endif
static_assert(PICKED(one));
static_assert(PICKED(two));
static_assert(members_of(^^one, std::meta::access_context::unchecked()).size() == 1);
// two: the using-declaration (5.4a) and the chosen function.
static_assert(members_of(^^two, std::meta::access_context::unchecked()).size() == 2);
