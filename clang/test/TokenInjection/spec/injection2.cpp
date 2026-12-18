// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// recon/spec/behavior.md chapter 2, the examples spec/injection.cpp leaves out.
#include <meta>
using namespace std::meta;

// 2.1
consteval void helper() { queue_injection(^^{ int from_helper; }); }
constexpr int bad = (helper(), 0);                 // expected-error {{}}
consteval { throw 1; }                             // expected-error {{}}
consteval { queue_injection(^^{ int x = "no"; }); }   // expected-error {{cannot initialize}}

// 2.2
namespace A { }
struct Host {
  static constexpr int hm = 1;
  consteval { queue_injection(^^A, ^^{ struct Made { int v = 1; }; }); }
  A::Made made;
  consteval { queue_injection(^^A, ^^{ int k = hm; }); }   // expected-error {{undeclared identifier 'hm'}}
};
static_assert(Host{}.made.v == 1);
namespace AA = A;
consteval { queue_injection(^^AA, ^^{ int via_alias = 2; }); }
consteval { queue_injection(^^::, ^^{ int in_global = 3; }); }
int use_alias = A::via_alias + in_global;
consteval {
  queue_injection(^^{ int order_1 = 1; });
  queue_injection(^^A, ^^{ int order_2 = 2; });
}
consteval { queue_injection(^^int, ^^{ int x1; }); }   // expected-error {{}}
struct Done { };
consteval { queue_injection(^^Done, ^^{ int x2; }); }  // expected-error {{}}

// 2.3
class K2 {
public:
  consteval {
    auto saved = current_access();
    queue_injection(^^{ private: int hidden; \(access_specifier(saved)) });
  }
  int shown;
};
int k2_shown = K2{}.shown;
int k2_hidden = K2{}.hidden;                         // expected-error {{private member}}
static_assert(access_specifier(access_kind::protected_) == ^^{ protected: });
static_assert(access_specifier(access_kind::private_) == ^^{ private: });
consteval { auto a = current_access(); }             // expected-error {{}}

class Priv {
  static constexpr int secret = 4;
  consteval { queue_injection(^^{ public: int get() { return secret; } }); }
  consteval { queue_injection(^^::, ^^{ constexpr int peek = Priv::secret; }); }  // expected-error {{private member}}
};

// 2.4
template <class T>
struct Box {
  consteval { queue_injection(^^{ T value; }); }
};
Box<int> b;
static_assert(__is_same(decltype(b.value), int));

template <class T>
struct Never {
  consteval { queue_injection(^^{ this is not C++ }); }
};

template <class T>
struct V {
  consteval { queue_injection(^^{ int f() { return later(); } }); }   // expected-error {{}}
};
int later();
int rv = V<int>{}.f();
template <class T> int ft() {
  consteval { queue_injection(^^{ return later2(); }); }   // expected-error {{}}
}
int later2();
int rf = ft<int>();
struct Arg { };
template <class T> int adl() {
  consteval { queue_injection(^^{ return found_by_adl(T{}); }); }
}
int found_by_adl(Arg);
int ra = adl<Arg>();           // argument-dependent lookup is not limited

// Names in the tokens are looked up as if written in the template (archive
// behavior-restrictive.md 3a.1 by default): an unqualified name does not
// find a member of a base that depends on a template parameter, this-> does;
// a base add_base adds with an argument that does not depend on one is an
// ordinary base (dependent-base-standard.cpp; macro names:
// macros-templates.cpp, dep_base_macro).
template <class T> struct DepB { int base_v = 1; };
template <class T>
struct DepD : DepB<T> {
  consteval { queue_injection(^^{ constexpr int get() const { return this->base_v; } }); }
};
static_assert(DepD<int>{}.get() == 1);
struct AddedB { int added_v = 2; };
template <class T>
struct DepA {
  consteval { add_base(^^DepA, ^^AddedB); }
  consteval { queue_injection(^^{ constexpr int get() const { return added_v; } }); }
};
static_assert(DepA<int>{}.get() == 2);

template <class T>
struct Reg {
  consteval { queue_injection(^^::, ^^{ void reg(\(^^T)); }); }
};
Reg<long> *p;
Reg<int> r;
void use_reg() { reg(1); }

// 2.5
void bad2() {
  consteval { queue_injection(tokenize("{")); }
  } // expected-error {{this '}' cannot pair with a '{' introduced by a consteval block or a macro}}
}
consteval { queue_injection(^^{ import std; }); }      // expected-error {{}}
