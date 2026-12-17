// recon/spec/behavior.md 5.5: `import std.all;` is the whole standard library
// and everything the implementation adds, exported by a consteval block of the
// module's source (clang/lib/Headers/gcpp/std.all.cppm) in this build. It can
// be used with `import std;` in one translation unit.

// REQUIRES: cxx-stdlib-run, std-module
// DEFINE: %{cc} = %clangxx %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators
// RUN: rm -rf %t && split-file %s %t && cd %t
// The module compiles without a diagnostic (its name is a reserved one).
// RUN: %{cc} --precompile %S/../../lib/Headers/gcpp/std.all.cppm -o std.all.pcm 2>&1 | count 0
// RUN: %{cc} -fmodule-file=std.all=std.all.pcm -fsyntax-only -Xclang -verify example.cpp
// RUN: %{cc} %{cxx-stdlib-run} -fmodule-file=std.all=std.all.pcm uses.cpp std.all.pcm -o uses
// RUN: ./uses | FileCheck uses.cpp
// RUN: %{cc} -fmodule-file=std.all=std.all.pcm -fsyntax-only -Xclang -verify chrono.cpp
// RUN: %{cc} -fmodule-file=std.all=std.all.pcm -fsyntax-only -Xclang -verify underscore.cpp
// RUN: %{cc} -Wno-reserved-module-identifier --precompile -x c++-module %{std-module} -o std.pcm
// RUN: %{cc} -fmodule-file=std=std.pcm -fmodule-file=std.all=std.all.pcm -fsyntax-only -Xclang -verify both.cpp
// A using-declaration in the entity's own namespace is transparent to ^^.
// RUN: %{cc} -fmodule-file=std.all=std.all.pcm -fsyntax-only -Xclang -verify reflect.cpp
// RUN: %{cc} -fmodule-file=std=std.pcm -fsyntax-only -Xclang -verify -DSTD reflect.cpp
// RUN: %{cc} -fsyntax-only -Xclang -verify using.cpp
// 17.4: `import std.all; import gtl.macros;` is enough for gtl::import_c_macros.
// gtl.macros imports the modules of the gtl headers its header includes.
// RUN: %{cc} -fprebuilt-module-path=. --precompile %S/../../lib/Headers/gtl/modules/gtl.tokens.cppm -o gtl.tokens.pcm
// RUN: %{cc} -fprebuilt-module-path=. --precompile %S/../../lib/Headers/gtl/modules/gtl.text.cppm -o gtl.text.pcm
// RUN: %{cc} -fprebuilt-module-path=. --precompile %S/../../lib/Headers/gtl/modules/gtl.preprocessor.cppm -o gtl.preprocessor.pcm
// RUN: %{cc} -fprebuilt-module-path=. --precompile %S/../../lib/Headers/gtl/modules/gtl.vector.cppm -o gtl.vector.pcm
// RUN: %{cc} -fprebuilt-module-path=. --precompile %S/../../lib/Headers/gtl/modules/gtl.hash_map.cppm -o gtl.hash_map.pcm
// RUN: %{cc} -fprebuilt-module-path=. --precompile %S/../../lib/Headers/gtl/modules/gtl.macros.cppm -o gtl.macros.pcm
// RUN: %{cc} -fmodule-file=std.all=std.all.pcm -fprebuilt-module-path=. -fsyntax-only -Xclang -verify gl.cppm

//--- example.cpp
// expected-no-diagnostics
import std.all;
@std::meta::wire struct point { double x, y; };          // an addition of this document (4.2)
std::vector<point> v;
using namespace std::chrono_literals;                    // a nested namespace: auto t = 5s;
void clear(point& p) { memset(&p, 0, sizeof p); }        // a C function in the global namespace

constexpr auto t = 5s;
static_assert(t.count() == 5);
// What a using enum of the library brings in (std::meta: using enum operators).
static_assert(std::meta::op_plus == std::meta::operators::op_plus);

//--- uses.cpp
#include <version>
import std.all;
using namespace std::string_literals;
// Additions of <meta>: a token literal with injection, a decorator.
consteval { std::meta::queue_injection(^^{ constexpr int injected = 41 + 1; }); }
consteval std::meta::decorator_result tagged(std::meta::info f) {
  std::meta::queue_injection(^^{ constexpr int \(std::meta::id(identifier_of(f), "_tag")) = 2; });
  return std::meta::keep();
}
@tagged void fn();
static_assert(injected == 42 && fn_tag == 2 && std::meta::tokenize("a + b").size() == 3);
int main() {
  // Containers, iostream, operators found by argument-dependent lookup.
  std::vector<int> v{3, 1, 2};
  std::sort(v.begin(), v.end());
  std::map<std::string, int> m{{"a", 1}, {"b", 2}};
  std::string s = "x"s + "y";
  for (auto it = v.begin(); it != v.end(); ++it) std::cout << *it << ' ';
  std::cout << s << ' ' << m["b"] << ' ' << (s == "xy") << std::endl;
  // CHECK: 1 2 3 xy 2 1
  // Ranges, a name of an inline namespace, a variable template.
  auto r = std::views::iota(1, 10) | std::views::filter([](int x) { return x % 2; }) |
           std::views::transform([](int x) { return x * x; });
  int sum = 0;
  for (int x : r) sum += x;
  std::complex<double> c = std::complex<double>(1, 2) * 2.0;
  std::println("{} {} {} {}", sum, std::ranges::max(std::array{1, 5, 3}), c.real(), std::numbers::pi > 3);
  // CHECK: 165 5 2 true
  // C functions and types: of the global namespace, and of std through its
  // using-declarations.
  char buf[4];
  ::memset(buf, 'a', 3); buf[3] = 0;
  std::size_t n = std::strlen(buf);
  std::int32_t i = std::abs(-4);
  printf("%s %zu %d\n", buf, n, i);
  // CHECK: aaa 3 4
  std::unique_ptr<FILE, int (*)(FILE *)> f(nullptr, fclose);
  // Entities first declared by a friend declaration; an enumerator.
  std::once_flag once;
  std::call_once(once, [] { std::puts("once"); });
  // CHECK: once
  std::thread th([] {});
  th.join();
  std::println("{}", std::numeric_limits<double>::round_style == std::round_to_nearest);
  // CHECK: true
#ifdef __cpp_lib_execution
  // A name a namespace has through a using-declaration is a name of it (libstdc++ declares these elsewhere).
  std::sort(std::execution::seq, v.begin(), v.end());
  static_assert(std::is_execution_policy_v<std::execution::parallel_policy>);
#endif
  // _Exit is exported although it looks reserved.
  std::cout.flush();
  if (v.empty()) { ::_Exit(1); std::_Exit(1); }
}

//--- reflect.cpp
#ifdef STD
#include <meta>
import std;
#else
import std.all;
#endif
using namespace std::meta;
constexpr info v = ^^std::vector;                  // the template, as after #include <vector>
static_assert(is_class_template(v) && identifier_of(v) == "vector");
static_assert(substitute(v, {^^int}) == ^^std::vector<int>);
constexpr info s = ^^std::string;                  // declared in an inline namespace of std in libstdc++
static_assert(is_type_alias(s) && dealias(s) == ^^std::basic_string<char>);
static_assert(is_variable(^^std::cout));
static_assert(is_function(^^std::terminate));
static_assert(is_concept(^^std::integral));
static_assert(is_variable_template(^^std::is_same_v));
static_assert(is_alias_template(^^std::remove_const_t));
static_assert(is_enumerator(^^std::round_to_nearest));
// A using-declaration that brings a name into another namespace is not transparent, as in C++26.
constexpr info e = ^^std::strlen;   // expected-error {{cannot reflect a name found through a using-declaration}}
// expected-note@*:* 0+ {{}}

//--- using.cpp
namespace N {
int x;
struct S {};
template <class T> struct V {};
void f();
namespace inner { int y; }
inline namespace il { struct I {}; }
} // namespace N
namespace N { using N::x; using N::S; using N::V; using N::f; using N::I; }   // in the entity's own namespace
namespace M { using N::x; using N::S; using N::V; }                           // expected-note 0+ {{}}
namespace N { using inner::y; }                                               // expected-note 0+ {{}}
constexpr auto a = ^^N::x, b = ^^N::S, c = ^^N::V, d = ^^N::f;
constexpr auto i = ^^N::I;
static_assert(i == ^^N::il::I);
constexpr auto e1 = ^^M::x;   // expected-error {{cannot reflect a name found through a using-declaration}}
constexpr auto e2 = ^^M::S;   // expected-error {{cannot reflect a name found through a using-declaration}}
constexpr auto e3 = ^^M::V;   // expected-error {{cannot reflect a name found through a using-declaration}}
constexpr auto e4 = ^^N::y;   // expected-error {{cannot reflect a name found through a using-declaration}}
struct B { int m; };
struct D : B { using B::m; }; // expected-note 0+ {{}}
constexpr auto e5 = ^^D::m;   // expected-error {{cannot reflect a name found through a using-declaration}}

//--- chrono.cpp
// expected-no-diagnostics
import std.all;
using namespace std::chrono;          // the using-directive the standard puts in std::chrono gives the literals
static_assert((5s).count() == 5);

//--- underscore.cpp
import std.all;
void f() { _exit(0); }   // expected-error {{'_exit' must be declared before it is used}} a name of the global namespace that starts with _ is not exported
// expected-note@*:* {{declaration here is not visible}}

//--- both.cpp
// expected-no-diagnostics
import std;
import std.all;
std::vector<std::string> v{"a", "b"};
static_assert(std::meta::tokenize("a b c").size() == 3);
std::size_t n = std::strlen("abc") + strlen("d");
using namespace std::chrono_literals;
static_assert((5s).count() == 5);

//--- gl.h
#define GL_TRIANGLES 0x0004
#define NOT_GL 1

//--- gl.cppm
// expected-no-diagnostics
module;
#include "gl.h"
export module gl;
import std.all;
import gtl.macros;
constexpr auto gl_macros = std::meta::macro_definitions_of(std::meta::current_preprocessor_context());
namespace gl {
  consteval {
    gtl::import_c_macros(gl_macros,
                         [](std::string_view n, std::string_view) { return n.starts_with("GL_"); },
                         [](std::string_view n) { return std::string(n.substr(3)); },     // GL_TRIANGLES -> TRIANGLES
                         {.exported = true});
  }
}
static_assert(gl::TRIANGLES == 0x0004);
