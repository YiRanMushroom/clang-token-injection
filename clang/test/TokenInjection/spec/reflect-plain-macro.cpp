// Spec 3.10 (both modes): right after '^^' a macro declared without '!' is no
// call: '^^X' is the reflection of the macro's declaration, the one
// members_of gives. A qualified name works; elsewhere a qualified name is
// still a call. (P: a template is checked where it is instantiated.)
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
#include <meta>
using seq = std::meta::token_sequence;
consteval seq one(seq, seq) { return ^^{ 1 }; }
consteval GL_Y(...) = one;
namespace gl { consteval GL_Z(...) = one; }
constexpr auto rr = ^^GL_Y;
constexpr auto rz = ^^gl::GL_Z;
constexpr int q = gl::GL_Z;            // a call
static_assert(q == 1);
static_assert(rz == std::meta::members_of(^^gl, std::meta::access_context::unchecked())[0]);
static_assert(std::meta::identifier_of(rz) == "GL_Z" && rr != rz);
template <class T> constexpr auto rt = ^^GL_Y;
static_assert(rt<int> == rr);
consteval {
  auto m = std::meta::members_of(^^gl, std::meta::access_context::unchecked());
  if (m.size() != 1) throw 0;
}
