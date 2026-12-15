// REQUIRES: cxx-stdlib
// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support --precompile %t/m.cppm -o %t/m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note -fmodule-file=m=%t/m.pcm %t/use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -x c++-header %t/h.h -o %t/h.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note -include-pch %t/h.pch %t/use-pch.cpp
//
// Spec 3a.2 (-fexperimental-macro-support): a class template whose member
// list is read late, imported from a module or a PCH and specialized in the
// importer. A macro call in a constructor declaration ran once, where the
// template is defined; the importer's reads use its expansion. A second run
// would give a different type (Second, as it sees the counter::ran the first
// run defined), so a constructor taking First shows that only the defining
// unit's run is used. The check that each specialization reads
// a guide's constructor as found applies in the importer too.

//--- defs.h
#include <meta>
using namespace std::meta;
using seq = token_sequence;
namespace counter {}
struct First {};
struct Second {};
// The first run defines counter::ran and gives First; a later run, which
// sees ran, gives Second.
consteval seq once_impl(seq, seq) {
  bool again = !members_of(^^counter, access_context::unchecked()).empty();
  if (!again)
    queue_injection(^^counter, ^^{ int ran = 1; });
  return again ? ^^{ Second } : ^^{ First };
}
consteval once!(...) = once_impl;
consteval seq field_impl(seq, seq a) { return ^^{ int \(a) = 7; }; }
consteval field!(...) = field_impl;
consteval seq skip_impl(seq, seq) {
  info p = current_input();
  while (!token_at(p).is(";"))
    p = token_at(p).is("(") ? skip_group(p) : next_input(p);
  queue_resume_at(next_input(p));
  return ^^{};
}
consteval skip_next!(...) = skip_impl;
template <class T> struct Once {
  field!(n)
  constexpr Once(T, once!()) {}
};
template <class T> struct Skip {
  skip_next!()
  Skip(T);
};

//--- m.cppm
module;
#include "defs.h"
export module m;
export using ::Once;
export using ::First;
export using ::Skip;
export using ::counter::ran;

//--- use.cpp
import m;
constexpr Once o1{1, First{}};
constexpr Once o2{1L, First{}};
static_assert(o1.n == 7 && o2.n == 7);
int *rp = &ran;
int s = sizeof(Skip<int>); // expected-error {{the constructor 'Skip(T)', which a deduction guide was made from, is not read as declared when the member list is read for 'Skip<int>'}}

//--- h.h
#include "defs.h"

//--- use-pch.cpp
constexpr Once o1{1, First{}};
constexpr Once o2{1L, First{}};
static_assert(o1.n == 7 && o2.n == 7);
int *rp = &counter::ran;
int s = sizeof(Skip<int>); // expected-error {{the constructor 'Skip(T)', which a deduction guide was made from, is not read as declared when the member list is read for 'Skip<int>'}}
