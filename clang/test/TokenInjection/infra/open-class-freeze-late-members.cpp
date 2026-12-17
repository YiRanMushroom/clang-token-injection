// The freeze of completed classes (SemaOpenEntity.h) against what upstream
// Clang adds to a class after its completion, with every class open
// (-ftoken-injection):
// - a block literal in a default member initializer of a nested class (parsed
//   with the outermost class) or of a class template specialization
//   (instantiated on first use) adds its BlockDecl to the completed class; it
//   is no member, so isCLike() (HasOnlyCMembers) does not change;
// - an explicit specialization of a member class after the member class was
//   instantiated is a new definition (error recovery); the freeze of the old
//   definition ends with it.

// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fblocks -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

struct Outer {
  struct Inner {
    int i = ^{ return 1; }();
  };
};
Outer::Inner OI;

template <class T> struct WithBlocks {
  int (^p)() = ^{ return 0; };
  T s = ^{ return T{}; }();
};
WithBlocks<int> WB;

namespace member_specialization_after_instantiation {
template <typename T> struct S {
  struct U { static const int n = 5; };
  enum E { e = U::n }; // expected-note {{implicit instantiation first required here}}
};
template <> struct S<int>::U { static const int n = sizeof(int); }; // expected-error {{explicit specialization of 'U' after instantiation}}
}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fexperimental-macro-support -fblocks -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
