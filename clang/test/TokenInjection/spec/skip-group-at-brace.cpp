// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection
// RUN: %{cc} %t/more.cpp -o %t/more && %t/more
// RUN: %{cc} -fexperimental-macro-support %t/more.cpp -o %t/more2 && %t/more2
// RUN: %{cc} -fsyntax-only -Xclang -verify %t/tail.cpp
// RUN: %{cc} --precompile %t/sk.cppm -o %t/sk.pcm
// RUN: %{cc} --precompile %t/sk2.cppm -o %t/sk2.pcm
// RUN: %{cc} -fsyntax-only -Xclang -verify -fmodule-file=sk=%t/sk.pcm -fmodule-file=sk2=%t/sk2.pcm %t/usemod.cpp
//
// SWEEP-STUDY-BUGS (siblings of FIX-SKIP-TO-EOF, spec 2.9): a group a macro
// skips (queue_resume_at) just before the closing brace of a namespace, a
// linkage specification, an export block, a class or a function body; at
// the end of the file and of a header; and at the end of a header in a
// global module fragment, before the module declaration. A namespace's and
// an export block's closing brace were "extraneous", and the module
// declaration "not at the top level".

//--- d3_lib.h
#include <meta>
using seq = std::meta::token_sequence;
consteval seq eat_impl(seq, seq) {
  auto p = std::meta::current_input();
  std::meta::queue_resume_at(std::meta::skip_group(p));
  return {};
}
consteval eat!(...) = eat_impl;
//--- tail.h
#include "d3_lib.h"
eat!() { at the end of a header }
//--- more.cpp
#include "d3_lib.h"
namespace n { eat!() { x } }
namespace n2 { int before; eat!() { x } }
extern "C++" { eat!() { z } }
struct S { int a; eat!() { y } };
int f() { eat!() { w } return 1; }
int main() { return S{}.a + n2::before + f() - 1; }
eat!() { last }
//--- tail.cpp
// expected-no-diagnostics
#include "tail.h"
int after = 1;
//--- sk.cppm
module;
#include "d3_lib.h"
export module sk;
export { int exported = 1; eat!() { q } }
export namespace en { eat!() { r } }
//--- sk2.cppm
module;
#include "tail.h"
export module sk2;
export int e2 = 2;
//--- usemod.cpp
// expected-no-diagnostics
import sk;
import sk2;
static_assert(sizeof(exported) == sizeof(int) && sizeof(e2) == sizeof(int));
