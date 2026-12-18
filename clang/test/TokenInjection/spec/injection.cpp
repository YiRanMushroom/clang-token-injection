// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// recon/spec/behavior.md chapter 2: consteval blocks and queue_injection.

#include <meta>
using namespace std::meta;

// 2.1: the tokens go where the block stands, in the order of the calls.
consteval {
  queue_injection(^^{ constexpr int first = 1; });
  queue_injection(^^{ constexpr int second = first + 1; });
}
static_assert(second == 2);

consteval {
  queue_injection(^^{ constexpr int q = 1; });
  constexpr int r = q;               // expected-error {{use of undeclared identifier 'q'}}
}

struct P {
  consteval { queue_injection(^^{ int a; }); }
  int b;
};
static_assert(nonstatic_data_members_of(^^P, access_context::unchecked())[0] ==
              ^^P::a);

constexpr int g() {
  int r = 1;
  consteval { queue_injection(^^{ r = 7; }); }
  return r;
}
static_assert(g() == 7);

// The tokens need not be complete: what follows the block continues them.
consteval { queue_injection(^^{ int fine }); };
consteval { queue_injection(^^{ int oops }); }   // expected-error {{expected ';' after top level declarator}}

consteval void helper() { queue_injection(^^{ int from_helper; }); }
consteval { helper(); }
int use_helper = from_helper;

consteval {
  try { throw 1; } catch (int) { }
  queue_injection(^^{ int still_injected; });
}
int use_still = still_injected;

// A block inside injected tokens runs when the parser reaches it.
consteval {
  queue_injection(^^{ consteval { queue_injection(^^{ int nested_one; }); } });
}
int use_nested = nested_one;

// 2.3: an access-specifier among injected members stays in effect.
class K {
  consteval { queue_injection(^^{ int a; }); }
public:
  consteval { queue_injection(^^{ int b; }); }
  consteval { queue_injection(^^{ private: int c; }); }
  int after;
};
int k1 = K{}.b;
int k2 = K{}.after;                  // expected-error {{'after' is a private member of 'K'}}

struct C {
  int body() { return f() + T{}; }
  consteval { queue_injection(^^{ using T = int;  int f() { return 1; }  int data; }); }
  T late;
};

// 2.5: the bracket rule. Two introduced braces pair with each other.
int ok() {
  consteval { queue_injection(tokenize("{")); }
  int z = 0;
  consteval { queue_injection(tokenize("}")); }
  return 1;
}
void bad1() {
  consteval { queue_injection(tokenize("}")); } // expected-error {{this '}' cannot pair with a '{' written in the source}}
} // expected-error {{extraneous closing brace}}

// 2.6: (consteval { }) anywhere; the construct is replaced by the tokens.
int x = 1 + (consteval { queue_injection(^^{ 2 * 3 }); });
constexpr int cx = 1 + (consteval { queue_injection(^^{ 2 * 3 }); });
static_assert(cx == 7);
(consteval { queue_injection(^^{ unsigned }); }) long y;
static_assert(__is_same(decltype(y), unsigned long));
constexpr int empty = (consteval { }) 5;
static_assert(empty == 5);
struct M {
  (consteval { queue_injection(^^{ int m; }); })
  int n;
};
static_assert(nonstatic_data_members_of(^^M, access_context::unchecked()).size() == 2);
constexpr int stmt() {
  int v = 0;
  (consteval { queue_injection(^^{ v = 4; }); })
  return v;
}
static_assert(stmt() == 4);
constexpr int two = (consteval { queue_injection(^^{ 1 + }); queue_injection(^^{ 1 }); });
static_assert(two == 2);

// In a template the block runs at each instantiation.
template <class T> constexpr int tsize() {
  int s = (consteval { queue_injection(^^{ sizeof(T) }); });
  return s;
}
static_assert(tsize<long>() == sizeof(long));
template <class T> struct TBox {
  static constexpr int v = (consteval { queue_injection(^^{ sizeof(T) * 2 }); });
};
static_assert(TBox<int>::v == 2 * sizeof(int));

// immediate_injection is not part of the design.
consteval { immediate_injection(^^{ int i; }); } // expected-error {{use of undeclared identifier 'immediate_injection'}} // expected-error {{could not evaluate consteval block}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
