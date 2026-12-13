// recon/spec/behavior.md 16d, example 1: `static { }` in a class, at namespace scope, in a function and in a class template; when and how often each runs.

// REQUIRES: cxx-stdlib-run
// RUN: rm -rf %t && split-file %s %t
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   %t/main.cpp %t/other.cpp -o %t/prog
// RUN: %t/prog | FileCheck %s

// Two translation units. main.cpp is the example; other.cpp has the same class, the same class template with
// the same specialization, and a namespace-scope block of its own.
//   in a class:          once in the program (Plugin is defined in both translation units)
//   at namespace scope:  once in each translation unit that contains it (so twice here)
//   in a function:       the first time control reaches it
//   in a class template: once per Box<X> (Box<int> is instantiated in both translation units)

// CHECK:      this translation unit starts
// CHECK-NEXT: this translation unit starts
// CHECK-NEXT: main starts
// CHECK-NEXT: first call of f
// CHECK-NEXT: main ends
// CHECK-NOT:  {{.}}

//--- registry.h
#include <cstdio>
#include <cstring>
#include <meta>
using namespace std::meta;

struct Registry {
  const char *names[16];
  int size = 0;
  void add(const char *name) { names[size++] = name; }
  int count(const char *name) const {
    int n = 0;
    for (int i = 0; i < size; ++i)
      n += std::strcmp(names[i], name) == 0;
    return n;
  }
};
inline Registry &registry() {
  static Registry r;
  return r;
}

//--- main.cpp
#include "registry.h"

struct Plugin {
  static { registry().add("Plugin"); }        // runs once in the program, at dynamic initialization
};
static { std::puts("this translation unit starts"); }   // runs once in each translation unit that contains it
void f() {
  static { std::puts("first call of f"); }   // runs the first time control reaches it
}
template <class T> struct Box {
  static { registry().add(std::define_static_string(display_string_of(^^Box<T>))); }   // once per Box<X>
};
Box<int> b;                                   // Box<int> is registered at startup

int main() {
  // Everything but the block in f has run by now: at dynamic initialization.
  std::puts("main starts");
  int bad = 0;
  bad |= registry().count("Plugin") != 1;     // once in the program
  bad |= registry().count("Box<int>") != 1;   // once per Box<X>, registered at startup
  bad |= registry().size != 2;                // nothing else
  f();
  f();                                        // not again
  std::puts("main ends");
  return bad;
}

//--- other.cpp
#include "registry.h"

struct Plugin {
  static { registry().add("Plugin"); }        // runs once in the program, at dynamic initialization
};
static { std::puts("this translation unit starts"); }   // runs once in each translation unit that contains it
template <class T> struct Box {
  static { registry().add(std::define_static_string(display_string_of(^^Box<T>))); }   // once per Box<X>
};
Box<int> b2;
Box<long> *not_instantiated;
