// recon/spec/behavior.md 4.3, examples 1 and 2: a consteval function declared
// without a body with @native_consteval; calling it at compile time runs the
// function of the same name in the native code.

// REQUIRES: cxx-stdlib, plugins
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %{cc} -fmodule-version=native -fnative-machine -c geo.cppm -o geo.n.o -fmodule-output=geo.n.pcm
// RUN: %clangxx %{cxx-stdlib} -fnative-machine -shared geo.n.o -o libgeo%pluginext
// RUN: %{cc} -fnative-module-file=geo.n.pcm -fnative-macro-lib=./libgeo%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
//--- geo.cppm
native module;
#include <meta>
#include <vector>
export native module geo;
using namespace std::meta;
export namespace geo {
  @wire struct point { double x, y; };
  @wire struct shape { std::vector<point> pts; };
}
export namespace geo {
  @native_consteval_implementation double area(shape s) { /* ordinary code */
    double a = 0;
    for (std::size_t i = 0, n = s.pts.size(); i != n; ++i) {
      const point &p = s.pts[i], &q = s.pts[(i + 1) % n];
      a += p.x * q.y - q.x * p.y;
    }
    return a < 0 ? -a / 2 : a / 2;
  }
}

//--- main.cpp
// expected-no-diagnostics
#include <meta>
#include <vector>
using namespace std::meta;
namespace geo {
  @wire struct point { double x, y; };
  @wire struct shape { std::vector<point> pts; };
}
using geo::shape;
constexpr geo::point tri_pts[] = {{0, 0}, {4, 0}, {0, 3}};
#define tri (shape{{tri_pts[0], tri_pts[1], tri_pts[2]}})

namespace geo {
  @native_consteval consteval double area(shape);
}

static_assert(geo::area(tri) == 6.0);       // runs the native geo::area
