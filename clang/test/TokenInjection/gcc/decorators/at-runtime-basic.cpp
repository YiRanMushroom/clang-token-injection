// Converted from gcc/testsuite/g++.dg/decorators/at-runtime-basic.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t | FileCheck %s
// std::meta::at_runtime: statements queued from a consteval block, from a decorator and from a per-instantiation class decorator (once per specialization) run during dynamic initialization; names are looked up in the namespace of the code that queued them; the generated variable is not seen by members_of

#include <meta>
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

using namespace std::meta;

std::vector<std::string> &registry() {
  static std::vector<std::string> r;
  return r;
}

consteval { at_runtime(^^{ registry().push_back("block"); }); }

consteval void registered_fin(info cls) {
  at_runtime(^^{
    registry().push_back(std::string("registered ")
			 + \(str_lit(display_string_of(cls))));
  });
}
consteval std::meta::decorator_result registered(std::meta::info) { return std::meta::on_finalize(^^registered_fin); }

@registered struct Alpha { };
@registered struct Beta { };

template <class T> @registered struct Box { T v; };
Box<int> bi;
Box<long> bl;
Box<int> bi2;

namespace ns {
  int hits = 0;
  consteval { at_runtime(^^{ ++hits; }); }
}

consteval bool no_generated() {
  for (info m : members_of(^^::, access_context::unchecked()))
    if (is_variable(m) && has_identifier(m)
	&& identifier_of(m).starts_with("__at_runtime"))
      return false;
  return true;
}
// Parsed after the variables of the calls above.
consteval { at_runtime(^^{ static_assert(no_generated()); }); }

int main() {
  std::vector<std::string> r = registry();
  std::sort(r.begin(), r.end());
  for (const std::string &s : r)
    std::printf("%s\n", s.c_str());
  if (r.size() != 5 || ns::hits != 1)
    __builtin_abort();
}
// dg2lit: dg-output, see the CHECK lines at the end

// dg-output of the original test:
// CHECK: block
// CHECK-NEXT: registered Alpha
// CHECK-NEXT: registered Beta
// CHECK-NEXT: registered Box<int>
// CHECK-NEXT: registered Box<long{{( int)?}}>
