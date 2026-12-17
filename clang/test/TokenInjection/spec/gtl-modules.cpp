// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fprebuilt-module-path=. -Werror=include-angled-in-module-purview --precompile %S/../../../lib/Headers/gtl/modules/gtl.tokens.cppm -o gtl.tokens.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fprebuilt-module-path=. -Werror=include-angled-in-module-purview --precompile %S/../../../lib/Headers/gtl/modules/gtl.reflect.cppm -o gtl.reflect.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fprebuilt-module-path=. -Werror=include-angled-in-module-purview --precompile %S/../../../lib/Headers/gtl/modules/gtl.text.cppm -o gtl.text.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fprebuilt-module-path=. -Werror=include-angled-in-module-purview --precompile %S/../../../lib/Headers/gtl/modules/gtl.string.cppm -o gtl.string.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fprebuilt-module-path=. -Werror=include-angled-in-module-purview --precompile %S/../../../lib/Headers/gtl/modules/gtl.vector.cppm -o gtl.vector.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fprebuilt-module-path=. -Werror=include-angled-in-module-purview --precompile %S/../../../lib/Headers/gtl/modules/gtl.map.cppm -o gtl.map.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fprebuilt-module-path=. -Werror=include-angled-in-module-purview --precompile %S/../../../lib/Headers/gtl/modules/gtl.hash_map.cppm -o gtl.hash_map.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fprebuilt-module-path=. -Werror=include-angled-in-module-purview --precompile %S/../../../lib/Headers/gtl/modules/gtl.wire.cppm -o gtl.wire.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fprebuilt-module-path=. -Werror=include-angled-in-module-purview --precompile %S/../../../lib/Headers/gtl/modules/gtl.preprocessor.cppm -o gtl.preprocessor.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fprebuilt-module-path=. -Werror=include-angled-in-module-purview --precompile %S/../../../lib/Headers/gtl/modules/gtl.macros.cppm -o gtl.macros.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fprebuilt-module-path=. -Werror=include-angled-in-module-purview --precompile %S/../../../lib/Headers/gtl/modules/gtl.syntax.cppm -o gtl.syntax.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fprebuilt-module-path=. -Werror=include-angled-in-module-purview --precompile %S/../../../lib/Headers/gtl/modules/gtl.native.cppm -o gtl.native.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fprebuilt-module-path=. -Werror=include-angled-in-module-purview --precompile %S/../../../lib/Headers/gtl/modules/gtl.cppm -o gtl.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fprebuilt-module-path=. -fsyntax-only -Xclang -verify syntax.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fprebuilt-module-path=. -fsyntax-only -Xclang -verify all.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fprebuilt-module-path=. -fsyntax-only -Xclang -verify native.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fprebuilt-module-path=. -fsyntax-only -Xclang -verify native.cpp -DALL
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fprebuilt-module-path=. -fsyntax-only -Xclang -verify include-first.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fprebuilt-module-path=. -fsyntax-only -Xclang -verify import-first.cpp

// The gtl modules (recon/spec/behavior.md 17): each exports what its header
// declares, macros included; gtl exports all of them. Headers that their
// global module fragments include can be included too, before or after the
// import (FIX-R13-STORED-VALUES-MULTIMOD).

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
// gtl.map, gtl.hash_map, gtl.wire and gtl.preprocessor come with gtl.
static_assert([] consteval {
  gtl::map<int, int> m{{1, 2}};
  gtl::hash_map<int, int> h{{3, 4}};
  return m.at(1) + h.at(3);
}() == 6);
gtl::conditional_compile!{ if (gtl::declared!(gtl::import_macro)) { constexpr bool pp = true; } }
static_assert(pp);

//--- native.cpp
// expected-no-diagnostics
// gtl.native (4.5): the decorators of <gtl/native>, and gtl.tokens with it.
#include <meta>
#ifdef ALL
import gtl;
#else
import gtl.native;
#endif
@gtl::target_only constexpr int here() { return 1; }
@gtl::native_only int not_here() { this is never parsed }
static_assert(here() == 1 && std::meta::lookup(^^::, "not_here") == std::meta::info{});
static_assert(gtl::find_top_level(^^{ (a => b) }, "=>") == 6);

//--- include-first.cpp
// expected-no-diagnostics
#include <meta>
import gtl;
#define ANSWER 42
constexpr auto defs = std::meta::macro_definitions_of(std::meta::current_preprocessor_context());
#undef ANSWER
namespace c {
consteval {
  gtl::import_c_macros(defs, [](std::string_view n, std::string_view) { return n == "ANSWER"; });
}
}
static_assert(c::ANSWER == 42);

//--- import-first.cpp
// expected-no-diagnostics
import gtl;
#include <meta>
#define ANSWER 42
constexpr auto defs = std::meta::macro_definitions_of(std::meta::current_preprocessor_context());
#undef ANSWER
namespace c {
consteval {
  gtl::import_c_macros(defs, [](std::string_view n, std::string_view) { return n == "ANSWER"; });
}
}
static_assert(c::ANSWER == 42);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fprebuilt-module-path=. -Werror=include-angled-in-module-purview --precompile %S/../../../lib/Headers/gtl/modules/gtl.tokens.cppm -o gtl.tokens.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fprebuilt-module-path=. -Werror=include-angled-in-module-purview --precompile %S/../../../lib/Headers/gtl/modules/gtl.reflect.cppm -o gtl.reflect.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fprebuilt-module-path=. -Werror=include-angled-in-module-purview --precompile %S/../../../lib/Headers/gtl/modules/gtl.text.cppm -o gtl.text.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fprebuilt-module-path=. -Werror=include-angled-in-module-purview --precompile %S/../../../lib/Headers/gtl/modules/gtl.string.cppm -o gtl.string.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fprebuilt-module-path=. -Werror=include-angled-in-module-purview --precompile %S/../../../lib/Headers/gtl/modules/gtl.vector.cppm -o gtl.vector.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fprebuilt-module-path=. -Werror=include-angled-in-module-purview --precompile %S/../../../lib/Headers/gtl/modules/gtl.map.cppm -o gtl.map.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fprebuilt-module-path=. -Werror=include-angled-in-module-purview --precompile %S/../../../lib/Headers/gtl/modules/gtl.hash_map.cppm -o gtl.hash_map.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fprebuilt-module-path=. -Werror=include-angled-in-module-purview --precompile %S/../../../lib/Headers/gtl/modules/gtl.wire.cppm -o gtl.wire.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fprebuilt-module-path=. -Werror=include-angled-in-module-purview --precompile %S/../../../lib/Headers/gtl/modules/gtl.preprocessor.cppm -o gtl.preprocessor.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fprebuilt-module-path=. -Werror=include-angled-in-module-purview --precompile %S/../../../lib/Headers/gtl/modules/gtl.macros.cppm -o gtl.macros.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fprebuilt-module-path=. -Werror=include-angled-in-module-purview --precompile %S/../../../lib/Headers/gtl/modules/gtl.syntax.cppm -o gtl.syntax.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fprebuilt-module-path=. -Werror=include-angled-in-module-purview --precompile %S/../../../lib/Headers/gtl/modules/gtl.native.cppm -o gtl.native.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fprebuilt-module-path=. -Werror=include-angled-in-module-purview --precompile %S/../../../lib/Headers/gtl/modules/gtl.cppm -o gtl.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fprebuilt-module-path=. -fsyntax-only -Xclang -verify syntax.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fprebuilt-module-path=. -fsyntax-only -Xclang -verify all.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fprebuilt-module-path=. -fsyntax-only -Xclang -verify native.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fprebuilt-module-path=. -fsyntax-only -Xclang -verify native.cpp -DALL
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fprebuilt-module-path=. -fsyntax-only -Xclang -verify include-first.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fprebuilt-module-path=. -fsyntax-only -Xclang -verify import-first.cpp
