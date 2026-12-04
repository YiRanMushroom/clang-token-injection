// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Xclang -verify %s
//
// Ported from GCC g++.dg/splice-ctor-dtor/noflag1.C (X5, T7-X5); the dg- directives are replaced by
// Clang's diagnostics, which are on the lines of GCC's.

// X5: without -fsplice-ctor-dtor nothing changes.

#include <meta>
using namespace std::meta;

struct S
{
  S (int);
  ~S ();
};

consteval info
ctor (info cls)
{
  for (info m : members_of (cls, access_context::unchecked ()))
    if (is_constructor (m) && is_user_provided (m))
      return m;
  return info ();
}

void
g (S *p)
{
  S x = [:ctor (^^S):](1); // expected-error {{cannot use constructor or destructor 'S' in a splice expression}}
  [:ctor (^^S):]; // expected-error {{cannot use constructor or destructor 'S' in a splice expression}}
  p->[:^^S::~S:](); // expected-error {{cannot use constructor or destructor '~S' in a splice expression}}
  [:^^S::~S:](); // expected-error {{cannot use constructor or destructor '~S' in a splice expression}}
}

template <info R>
void
t (S *p)
{
  p->[:R:](); // expected-error {{cannot use constructor or destructor '~S' in a splice expression}}
}
template <info R>
auto
u ()
{
  return [:R:](1); // expected-error {{cannot use constructor or destructor 'S' in a splice expression}}
}

void
inst (S *p)
{
  t<^^S::~S> (p); // expected-note {{in instantiation of function template specialization 't<^^S::~S>' requested here}}
  u<ctor (^^S)> (); // expected-note {{in instantiation of function template specialization 'u<^^S::S>' requested here}}
}
