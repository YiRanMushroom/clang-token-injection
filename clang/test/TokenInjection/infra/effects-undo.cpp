// What the undo of added members must also undo: the late-parsed parts of
// the members, friend declarations, and the invalid state of the class.

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

#define ADD(C, S) __builtin_ti_test_add_member((C *)0, S)

template <int> struct Tag {};

// The member function body, default argument and default member initializer
// of undone members are not parsed at the end of the class.
template <class C> consteval int add_bodies_then_fail() {
  ADD(C, "int f() { return undeclared_in_undone_body; }"
         "void g(int = undeclared_in_undone_default_argument);"
         "int m = undeclared_in_undone_initializer;");
  int *p = nullptr;
  return *p; // #fail1
}
struct U1 {
  static constexpr int v = add_bodies_then_fail<U1>();
  // expected-error@-1 {{call to consteval function 'add_bodies_then_fail<U1>' is not a constant expression}}
  // expected-error@-2 {{constexpr variable 'v' must be initialized by a constant expression}}
  // expected-note@#fail1 2 {{dereferencing a null pointer}}
  // expected-note@-4 2 {{in call to}}
  int keep;
};
static_assert(sizeof(U1) == sizeof(int));

// An undone friend declaration grants no access.
struct Spy;
template <class C> consteval int add_friend_then_fail() {
  ADD(C, "friend struct Spy;");
  int *p = nullptr;
  return *p; // #fail2
}
class Guarded {
  int secret = 1; // expected-note {{implicitly declared private here}}
  static constexpr int v = add_friend_then_fail<Guarded>();
  // expected-error@-1 {{call to consteval function 'add_friend_then_fail<Guarded>' is not a constant expression}}
  // expected-error@-2 {{constexpr variable 'v' must be initialized by a constant expression}}
  // expected-note@#fail2 2 {{dereferencing a null pointer}}
  // expected-note@-4 2 {{in call to}}
};
struct Spy {
  int peek(Guarded &g) { return g.secret; } // expected-error {{'secret' is a private member of 'Guarded'}}
};

// The function an undone friend declaration declared is not found, and its
// body is not parsed.
template <class C> consteval int add_friend_function_then_fail() {
  ADD(C, "friend int hidden_friend(Befriending) {"
         "  return undeclared_in_friend_body; }");
  int *p = nullptr;
  return *p; // #fail3
}
struct Befriending {
  static constexpr int v = add_friend_function_then_fail<Befriending>();
  // expected-error@-1 {{call to consteval function 'add_friend_function_then_fail<Befriending>' is not a constant expression}}
  // expected-error@-2 {{constexpr variable 'v' must be initialized by a constant expression}}
  // expected-note@#fail3 2 {{dereferencing a null pointer}}
  // expected-note@-4 2 {{in call to}}
};
int use_hidden = hidden_friend(Befriending{}); // expected-error {{use of undeclared identifier 'hidden_friend'}}

// A field of an incomplete type makes its class invalid at once; the undo
// (here in a SFINAE context, without a diagnostic) makes it valid again.
struct Incomplete;
template <class C, class T> consteval int add_incomplete() {
  return ADD(C, "Incomplete i;");
}
struct U4 {
  template <class T>
  static constexpr bool adds = requires { typename Tag<add_incomplete<U4, T>()>; };
  static_assert(!adds<int>);
  int keep;
};
static_assert(sizeof(U4) == sizeof(int));
