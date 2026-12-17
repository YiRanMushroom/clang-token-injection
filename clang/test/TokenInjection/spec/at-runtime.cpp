// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators %s -o %t
// RUN: %t | FileCheck %s
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -DERRORS -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// recon/spec/behavior.md chapter 14: at_runtime.

#include <meta>
#include <cstdio>
#include <string>
#include <vector>
using namespace std::meta;

#ifdef ERRORS
constexpr int bad = (at_runtime(^^{ }), 0);   // expected-error {{must be initialized by a constant expression}}
void f() {
  int local = 0;
  consteval { at_runtime(^^{ ++local; }); }   // expected-error {{use of undeclared identifier 'local'}}
}
#else

std::vector<std::string>& registry() { static std::vector<std::string> r; return r; }

consteval decorator_result reg(info d) {
  at_runtime(^^{ registry().push_back(\(str_lit(display_string_of(d)))); });
  return keep();
}

@reg struct Widget { };              // at program start: registry().push_back("Widget");

consteval { at_runtime(^^{ registry().push_back("block"); }); }

int n1 = 0, n2 = 0, n3 = 0, n4 = 0, members = 0;
consteval { at_runtime(^^{ ++n2; });        at_runtime(^^{ ++n2; }); }          // n2 == 2
consteval { at_runtime(^^{ ++n1; }, false); at_runtime(^^{ ++n1; }, false); }   // n1 == 1

// Names are looked up in the namespace of the decorated declaration.
namespace lib {
  void hook();
  consteval decorator_result r(info) { at_runtime(^^{ hook(); }); return keep(); }
}
namespace app {
  int hooked = 0;
  void hook() { ++hooked; }
  @lib::r struct X { };              // calls app::hook
}
void lib::hook() { std::puts("lib::hook"); }

int counted();
int f() {
  static int counter = 0;
  consteval { at_runtime(^^{ ++\(^^counter); }); }      // a reflection needs no lookup
  return counter;
}

// Templates: once for each specialization that runs the call.
template <class T> @reg struct Box { };
Box<int> a;  Box<long> b;  Box<int> c;       // two entries: Box<int> and Box<long>

template <class T> void g() { consteval { at_runtime(^^{ ++n3; }); } }
void h() { g<char>(); }                      // one entry, instantiated at the end of the TU
template <class T> struct S { void m() { consteval { at_runtime(^^{ ++n4; }); } } };
void k() { S<int>{}.m(); }

// Entries queued by members of a class that is then replaced are dropped with it.
consteval decorator_result mreg(info) { at_runtime(^^{ ++members; }); return keep(); }
consteval decorator_result rep(info c) { return replace(^^{ struct \(id(identifier_of(c))) { int y; }; }); }
@rep struct C { @mreg void m(); @mreg int z; };

int main() {
  for (auto &s : registry())
    std::printf("%s\n", s.c_str());
  std::printf("n1=%d n2=%d n3=%d n4=%d hooked=%d members=%d counter=%d\n", n1, n2,
              n3, n4, app::hooked, members, f());
}
// The order of the entries is not specified; sorted by FileCheck-DAG.
// CHECK-DAG: Widget
// CHECK-DAG: block
// CHECK-DAG: Box<int>
// CHECK-DAG: Box<long>
// CHECK-NOT: lib::hook
// CHECK: n1=1 n2=2 n3=1 n4=1 hooked=1 members=0 counter=1
#endif
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators %s -o %t
// RUN: %t | FileCheck %s
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -DERRORS -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
