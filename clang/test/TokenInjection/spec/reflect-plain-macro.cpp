// Spec 3.3, 3.10 (B4; both modes): right after '^^' a macro declared without
// '!' is no call, and '^^X' is ill-formed: a macro is reflected only through
// members_of. A qualified name is still a call. (P: a template is checked
// where it is instantiated.)
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
#include <meta>
using seq = std::meta::token_sequence;
consteval seq one(seq, seq) { return ^^{ 1 }; }
consteval GL_Y(...) = one;
namespace gl { consteval GL_Z(...) = one; }
constexpr auto rr = ^^GL_Y;            // expected-error {{a macro is reflected only through members_of}}
constexpr int q = gl::GL_Z;            // a call
static_assert(q == 1);
template <class T> constexpr auto rt = ^^GL_Y;   // expected-error {{a macro is reflected only through members_of}}
constexpr auto rti = rt<int>;   // (P checks the template here)
consteval {
  auto m = std::meta::members_of(^^gl, std::meta::access_context::unchecked());
  if (m.size() != 1) throw 0;
}
