// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Wall -Wextra -Werror %s -o %t
// RUN: %t | FileCheck %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -DERRORS %s

// Spec 16d: static { ... } runs once: in a class, once in the program at
// dynamic initialization; at namespace scope, once in the translation unit;
// in a function, the first time control reaches it (again after an
// exception). A class template's block is instantiated with the
// specialization. It declares no name. Not in a local or an unnamed class.

#include <cstdio>
#include <meta>
#include <stdexcept>
#include <string_view>
#include <vector>

#ifdef ERRORS
void loc() {
  struct L { static { } };   // expected-error {{a static block is not allowed in a local class}}
}
// As in an unnamed class, or a class nested in one (review A7).
struct Outer { struct { static { } } m; };                // expected-error {{a static block is not allowed in an unnamed class}}
struct Outer2 { struct { struct In { static { } }; } m; }; // expected-error {{a static block is not allowed in an unnamed class}}
// A jump out of the block, or a coroutine keyword acting on the enclosing
// function, is ill-formed; in a function or lambda nested in the block it is
// that function's (review A8).
int ret() {
  static { return 1; }                  // expected-error {{'return' cannot be used in a static block}}
  static { auto l = [] { return 1; }; (void)l(); }
  for (;;) {
    static { break; }                   // expected-error {{'break' statement not in loop or switch statement}}
  }
  static { for (int i = 0; i < 2; ++i) { if (i) break; continue; } }
  return 0;
}
struct Ret { static { return; } };      // expected-error {{'return' cannot be used in a static block}}
static { return; }                      // expected-error {{'return' cannot be used in a static block}}
void co() {
  static { co_return; }                 // expected-error {{'co_return' cannot be used in a static block}}
}
#else

std::vector<std::string_view> &registry() {
  static std::vector<std::string_view> R;
  return R;
}

struct Plugin {
  static { registry().push_back("Plugin"); secret = 7; }
private:
  inline static int secret = 0;
public:
  static int get() { return secret; }
};

// It declares no name: only 'secret' is a variable member.
consteval int variables() {
  int N = 0;
  for (auto M : members_of(^^Plugin, std::meta::access_context::unchecked()))
    N += is_variable(M) || (is_function(M) && !is_special_member_function(M) &&
                            identifier_of(M) != "get");
  return N;
}
static_assert(variables() == 1);

static { std::puts("namespace block"); }
namespace N {
static { std::puts("N block 1"); }
static { std::puts("N block 2"); }
}

int Calls = 0;
void f() {
  static { ++Calls; }
}

int Tries = 0;
void g() {
  static {
    if (++Tries < 2)
      throw std::runtime_error("again");
  }
}

template <class T> struct Box {
  static { registry().push_back(std::define_static_string(display_string_of(^^Box<T>))); }
};
Box<int> B;                 // instantiated: registered
template struct Box<char>;  // instantiated: registered
Box<long> *Never;           // not instantiated: nothing runs
consteval int named(std::meta::info C) {
  int N = 0;
  for (auto M : members_of(C, std::meta::access_context::unchecked()))
    N += !is_special_member_function(M);
  return N;
}
static_assert(named(^^Box<int>) == 0);

struct I {
  consteval {
    std::meta::queue_injection(^^{ static { std::puts("injected member block"); } });
  }
};
consteval {
  std::meta::queue_injection(^^{ static { std::puts("injected namespace block"); } });
}

int main() {
  f();
  f();
  try {
    g();
  } catch (...) {
    std::puts("g threw");
  }
  g();
  g();
  for (std::string_view S : registry())
    std::printf("registered %.*s\n", int(S.size()), S.data());
  std::printf("secret %d calls %d tries %d\n", Plugin::get(), Calls, Tries);
}
#endif

// CHECK-DAG: namespace block
// CHECK-DAG: N block 1
// CHECK-DAG: N block 2
// CHECK-DAG: injected member block
// CHECK-DAG: injected namespace block
// CHECK: g threw
// CHECK-DAG: registered Plugin
// CHECK-DAG: registered Box<int>
// CHECK-DAG: registered Box<char>
// CHECK-NOT: Box<long>
// CHECK: secret 7 calls 1 tries 2
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -Wall -Wextra -Werror %s -o %t
// RUN: %t | FileCheck %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -DERRORS %s
