// B6 (spec 3a.1, 3a.7; both modes): the body of a member function a block
// injects into a class template specialization is read when the member is
// used; an error in it is reported then, not at the class instantiation.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify=none -Xclang -verify-ignore-unexpected=note %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify=none -Xclang -verify-ignore-unexpected=note %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify=expected,use -Xclang -verify-ignore-unexpected=note -DUSE %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify=expected,use -Xclang -verify-ignore-unexpected=note -DUSE %s
#include <meta>
using namespace std::meta;
template <class T> struct B { int base_v = 1; };
template <class T>
struct D : B<T> {
  consteval { queue_injection(^^{ int g() { return base_v; } }); }  // use-error-re {{{{explicit qualification required to use member 'base_v' from dependent base class|use of undeclared identifier 'base_v'}}}}
  consteval { queue_injection(^^{ int h() { return this->base_v; } }); }
};
D<int> d;
int ok = D<int>{}.h();
// none-no-diagnostics
#ifdef USE
int bad = D<int>{}.g();
#endif
