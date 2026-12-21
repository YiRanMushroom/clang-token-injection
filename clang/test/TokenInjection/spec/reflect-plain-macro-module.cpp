// Spec 3.10: '^^X' of a macro declared without '!' is the reflection of the
// macro's declaration, also when read back from a module file: an importer
// compares it with what members_of gives.
// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection --precompile gl.cppm -o gl.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -fmodule-file=gl=gl.pcm use.cpp -Xclang -verify

//--- gl.cppm
module;
#include <meta>
export module gl;
using seq = std::meta::token_sequence;
consteval seq one(seq, seq) { return ^^{ 1 }; }
export namespace gl {
consteval GL_Z(...) = one;
inline constexpr std::meta::info z = ^^GL_Z;
template <class T> constexpr std::meta::info zt = ^^GL_Z;
}

//--- use.cpp
// expected-no-diagnostics
#include <meta>
import gl;
static_assert(gl::z == ^^gl::GL_Z && gl::zt<int> == gl::z);
static_assert(gl::z == std::meta::members_of(^^gl, std::meta::access_context::unchecked())[0]);
static_assert(gl::GL_Z == 1);
