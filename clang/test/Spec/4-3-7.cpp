// recon/spec/behavior.md 4.3, examples 7 and 8: a decorator may be given a
// qualified name, the name this function is known under. The function's own
// name declares nothing more; another name is declared as another name for
// the function. A leading :: changes nothing.

// REQUIRES: cxx-stdlib, plugins
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %{cc} -fmodule-version=native -fnative-machine -c fast.cppm -o fast.n.o -fmodule-output=fast.n.pcm
// RUN: %clangxx %{cxx-stdlib} -fnative-machine -shared fast.n.o -o libfast%pluginext
// RUN: %{cc} -fnative-module-file=fast.n.pcm -fnative-macro-lib=./libfast%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
//--- fast.cppm
native module;
#include <meta>
export native module fast;
using namespace std::meta;
export namespace geo {
  @wire struct shape { double w, h; };
  @native_consteval_implementation(geo::perimeter)  // the same as @native_consteval_implementation:
  double perimeter(shape s) { return 2 * (s.w + s.h); }   //   geo::perimeter is not declared a second time
}
export namespace fast {
  @native_consteval_implementation(geo::area)       // this function is known as geo::area;
  double area_impl(geo::shape s) { return s.w * s.h; }    //   geo::area(s) is a call of it
}
export double via_name(geo::shape s) { return geo::area(s); }

//--- main.cpp
// expected-no-diagnostics
#include <meta>
using namespace std::meta;
namespace geo {
  @wire struct shape { double w, h; };
  @native_consteval(::geo::perimeter) consteval double perimeter(shape);   // its own name: the same as no name
}
namespace app {
  @native_consteval(geo::area)                      // this one too: calling app::a runs fast::area_impl
  consteval double a(geo::shape);
}
static_assert(app::a(geo::shape{3, 4}) == 12);
static_assert(geo::area(geo::shape{3, 4}) == 12);   // another name for app::a
static_assert(geo::perimeter(geo::shape{3, 4}) == 14);
