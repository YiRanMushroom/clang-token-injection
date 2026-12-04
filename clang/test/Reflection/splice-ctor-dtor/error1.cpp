// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -fsplice-ctor-dtor -fexperimental-new-constant-interpreter -fsyntax-only -ferror-limit=0 \
// RUN:   -Xclang -verify %s
//
// Ported from GCC g++.dg/splice-ctor-dtor/error1.C (X5, T7-X5); the dg- directives are replaced by
// Clang's diagnostics, which are on the lines of GCC's.

// X5: what a constructor or destructor splice cannot be used for.

#include <meta>
using namespace std::meta;

struct S
{
  S (int); // expected-note {{candidate constructor not viable: requires 1 argument, but 0 were provided}} // expected-note {{candidate constructor not viable: requires 1 argument, but 2 were provided}} // expected-note {{candidate constructor not viable: no known conversion from 'const char[1]' to 'int' for 1st argument}}
  template <typename T> S (T, T); // expected-note {{candidate template ignored: deduced conflicting types for parameter 'T' ('int' vs. 'double')}}
  ~S (); // expected-note {{'~S' declared here}}
  void f ();
};
struct D : S { D (); ~D (); };
struct O { ~O (); };
struct Abs { Abs (); virtual void f () = 0; }; // expected-note {{unimplemented pure virtual method 'f' in 'Abs'}}

consteval info
first (info cls, bool (*pred) (info))
{
  for (info m : members_of (cls, access_context::unchecked ()))
    if (pred (m))
      return m;
  return info ();
}
constexpr info ctor = first (^^S, [] (info m) { return is_constructor (m) && !is_template (m) && is_user_provided (m); });
constexpr info ctmpl = first (^^S, is_constructor_template);
constexpr info dtor = ^^S::~S;
constexpr info actor = first (^^Abs, [] (info m) { return is_constructor (m) && is_user_provided (m); });

void
g (S &s, S *p, D &d, O &o, int i)
{
  [:ctor:]; // expected-error {{splice of constructor 'S' must be followed by an argument list}}
  auto a = [:ctor:]; // expected-error {{splice of constructor 'S' must be followed by an argument list}}
  auto b = &[:ctor:]; // expected-error {{cannot take the address of constructor 'S'}}
  auto c = ([:ctor:]) (1); // expected-error {{splice of constructor 'S' must be followed by an argument list}}
  template [:ctmpl:]<int>; // expected-error {{splice of constructor 'S' must be followed by an argument list}}
  s.[:ctor:](1); // expected-error {{cannot use constructor 'S' in a class member access}}
  p->[:ctor:](1); // expected-error {{cannot use constructor 'S' in a class member access}}

  [:dtor:](); // expected-error {{splice of destructor '~S' must be the member name of a class member access call}}
  [:dtor:]; // expected-error {{splice of destructor '~S' must be the member name of a class member access call}}
  auto e = &[:dtor:]; // expected-error {{splice of destructor '~S' must be the member name of a class member access call}}
  s.[:dtor:]; // expected-error {{splice of destructor '~S' must be followed by '()'}}
  auto h = &(p->[:dtor:]); // expected-error {{splice of destructor '~S' must be followed by '()'}}

  // Wrong class.
  o.[:dtor:](); // expected-error {{'~S' is not a member of 'O' or of one of its base classes}}
  s.[:^^D::~D:](); // expected-error {{'~D' is not a member of 'S' or of one of its base classes}}
  i.[:dtor:](); // expected-error {{member reference base type 'int' is not a structure or union}}
  d.[:dtor:]();			// OK, base class.

  // The usual rules of a call still apply.
  s.[:dtor:](1); // expected-error {{too many arguments to function call, expected 0, have 1}}
  S x = [:ctor:](); // expected-error {{no matching constructor for initialization of 'S'}}
  S y = [:ctor:](1, 2); // expected-error {{no matching constructor for initialization of 'S'}}
  S z = [:ctor:](""); // expected-error {{no matching constructor for initialization of 'S'}}
  S w = [:ctmpl:](1, 2.0); // expected-error {{no matching constructor for initialization of 'S'}}
  auto v = [:actor:](); // expected-error {{allocating an object of abstract class type 'Abs'}}
}

template <info R>
void
t1 ()
{
  [:R:]; // expected-error {{splice of constructor 'S' must be followed by an argument list}}
}
template <info R>
void
t2 (S *p)
{
  [:R:](); // expected-error {{splice of destructor '~S' must be the member name of a class member access call}}
}
template <info R>
void
t3 (S *p)
{
  p->[:R:]; // expected-error {{splice of destructor '~S' must be followed by '()'}}
}
template <info R>
void
t4 (O *p)
{
  p->[:R:](); // expected-error {{'~S' is not a member of 'O' or of one of its base classes}}
}

void
inst (S *p, O *o)
{
  t1<ctor> (); // expected-note {{in instantiation of function template specialization 't1<^^S::S>' requested here}}
  t2<dtor> (p); // expected-note {{in instantiation of function template specialization 't2<^^S::~S>' requested here}}
  t3<dtor> (p); // expected-note {{in instantiation of function template specialization 't3<^^S::~S>' requested here}}
  t4<dtor> (o); // expected-note {{in instantiation of function template specialization 't4<^^S::~S>' requested here}}
}
