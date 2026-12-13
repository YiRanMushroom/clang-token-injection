// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec 3.7, 2.6: in a class template a macro call or a '(consteval { })'
// block is read where the template is defined; what it gives is ordinary
// template code and nothing waits.
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

consteval seq typ_of(seq, seq args) { return args; }
consteval typ!(...) = typ_of;
consteval seq field_of(seq, seq args) { return ^^{ \(args) f_field; }; }
consteval field!(...) = field_of;

template <class T> struct S {
  int a;                                   // ordinary template code
  static typ!(T) x;                        // expanded here
  (consteval { queue_injection(^^{ T }); }) y;
  field!(T)
  typ!(long)
  z;
  int get() { return a + y + z; }
public:
  int pub;
};
S<int> s;
static_assert(__is_same(decltype(S<int>::x), int));
static_assert(__is_same(decltype(s.y), int) && __is_same(decltype(s.f_field), int));
static_assert(__is_same(decltype(s.z), long));
int sp = s.pub;

// The access in effect where the call stands.
template <class T> class P {
  typ!(T) priv;
public:
  int open;
};
int po = P<int>{}.open;
int pp = P<int>{}.priv;                    // expected-error {{private member}}

// A member that a call declares further down is known in a function body.
template <class T> struct U {
  int use() { return this->later + U::later + later; }
  typ!(int) later;
};
int ul = U<char>{}.use();

// Not instantiated: the code after a call is read all the same.
template <class T> struct Never {
  field!(T)
  this is not C++                          // expected-error {{}}
};

// A member declared after a call can be defined outside the class.
template <class T> struct OutOfClass {
  int a;
  static typ!(T) x;
  int f();
};
template <class T> typ!(T) OutOfClass<T>::x = T(9);
template <class T> int OutOfClass<T>::f() { return 1; }
int out_of_class = OutOfClass<int>::x + OutOfClass<int>{}.f();
