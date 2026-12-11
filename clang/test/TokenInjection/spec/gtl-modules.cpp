// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection --precompile %S/../../../lib/Headers/gtl/modules/gtl.tokens.cppm -o gtl.tokens.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection --precompile %S/../../../lib/Headers/gtl/modules/gtl.reflect.cppm -o gtl.reflect.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection --precompile %S/../../../lib/Headers/gtl/modules/gtl.text.cppm -o gtl.text.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection --precompile %S/../../../lib/Headers/gtl/modules/gtl.macros.cppm -o gtl.macros.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection --precompile %S/../../../lib/Headers/gtl/modules/gtl.syntax.cppm -o gtl.syntax.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fprebuilt-module-path=. --precompile %S/../../../lib/Headers/gtl/modules/gtl.cppm -o gtl.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fprebuilt-module-path=. -fsyntax-only -Xclang -verify syntax.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fprebuilt-module-path=. -fsyntax-only -Xclang -verify all.cpp

// The gtl modules (recon/spec/behavior.md 17): each exports what its header
// declares, macros included; gtl exports all of them. (A standard header
// included next to them is not tested: ticket FIX-BC-MODULE-INCLUDE-MERGE.)

//--- syntax.cpp
// expected-no-diagnostics
import gtl.syntax;
constexpr int version = 46;
void glGenBuffersARB();
gtl::conditional_compile!{
  if (version >= 46) { constexpr int path = 1; }
  else if (gtl::declared!(glGenBuffersARB)) { constexpr int path = 2; }
  else { constexpr int path = 3; }
}
static_assert(path == 1);
static_assert(gtl::declared!(glGenBuffersARB) && !gtl::declared!(glNothing));

//--- all.cpp
// expected-no-diagnostics
import gtl;
static_assert(gtl::find_top_level(^^{ (a => b) }, "=>") == 6);
gtl::conditional_compile!{ if (gtl::declared!(gtl::find_top_level)) { constexpr bool both = true; } }
static_assert(both);
