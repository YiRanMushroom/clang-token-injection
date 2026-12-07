// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec 3.7: in a class template, the member-declaration with a macro call or a
// '(consteval { })' block, and the rest of the class body, wait for the
// instantiation.
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

consteval seq typ_of(seq, seq args) { return args; }
consteval typ!(...) = typ_of;
consteval seq field_of(seq, seq args) { return ^^{ \(args) f_field; }; }
consteval field!(...) = field_of;

template <class T> struct S {
  int a;                                   // ordinary template code
  static typ!(T) x;                        // from here ...
  (consteval { queue_injection(^^{ T }); }) y;
  field!(T)
  typ!(long)
  z;                                       // ... to the closing brace waits
  int get() { return a + y + z; }
public:
  int pub;
};
S<int> s;
static_assert(__is_same(decltype(S<int>::x), int));
static_assert(__is_same(decltype(s.y), int) && __is_same(decltype(s.f_field), int));
static_assert(__is_same(decltype(s.z), long));
int sp = s.pub;

// The access in effect where the waiting part begins stays in effect.
template <class T> class P {
  typ!(T) priv;
public:
  int open;
};
int po = P<int>{}.open;
int pp = P<int>{}.priv;                    // expected-error {{private member}}

// Until then the class may have members not known yet.
template <class T> struct U {
  int use() { return this->later + U::later; }
  typ!(int) later;
};
int ul = U<char>{}.use();

// Not instantiated: the waiting part is not read.
template <class T> struct Never {
  field!(T)
  this is not C++
};


// A member declared in the waiting part cannot be defined outside the class.
template <class T> struct OutOfClass {
  int a;
  static typ!(T) x;
  int f();
};
template <class T> int OutOfClass<T>::f() { return 1; }   // expected-error {{}}
