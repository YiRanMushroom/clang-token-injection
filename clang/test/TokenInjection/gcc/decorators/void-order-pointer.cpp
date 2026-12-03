// Converted from gcc/testsuite/g++.dg/decorators/void-order-pointer.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -fdecorator-eager-instantiation -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// Instantiation order for void decorators: a declaration that names a specialization only under a pointer or a reference, outside template arguments, does not complete it; a template argument that mentions it in any form (Box<long>*) does

#include <meta>
#include <vector>
#include <utility>

constexpr int marked(...) { return 0; }

consteval void mark_fin(std::meta::info cls) {
  std::meta::queue_injection(^^{ constexpr int marked(\(cls)*) { return 1; } });
}
consteval std::meta::decorator_result mark(std::meta::info) { return std::meta::on_finalize(^^mark_fin); }

// Ill-formed for long: completing Bad<long> would be an error.
template <class T> @mark struct Bad { static_assert(sizeof(T) == 1); T v; };

Bad<long>* p = nullptr;
const Bad<long>& f();
Bad<long>& (*g)(Bad<long>*);
void h(Bad<long>&&);
using R = Bad<long>&&;
// (marked): no ADL, which would complete Bad<long>.
static_assert((marked)(static_cast<Bad<long>*>(nullptr)) == 0);

template <class T> @mark struct Box { T v; };

Box<long>* q = nullptr;
static_assert((marked)(static_cast<Box<long>*>(nullptr)) == 0);
std::vector<Box<long>*> qs;      // mentioned in a template argument
static_assert((marked)(static_cast<Box<long>*>(nullptr)) == 1);

static_assert((marked)(static_cast<Box<int>*>(nullptr)) == 0);
using P = std::pair<const Box<int>&, int>;   // nested, cv, reference
static_assert((marked)(static_cast<Box<int>*>(nullptr)) == 1);

static_assert((marked)(static_cast<Box<short>*>(nullptr)) == 0);
using B = Box<short>;            // the type itself
static_assert((marked)(static_cast<Box<short>*>(nullptr)) == 1);

static_assert((marked)(static_cast<Box<char>*>(nullptr)) == 0);
template <class T> void take(T) { }
void use(Box<char>* b) { take(b); }   // deduced T = Box<char>*
static_assert((marked)(static_cast<Box<char>*>(nullptr)) == 1);
