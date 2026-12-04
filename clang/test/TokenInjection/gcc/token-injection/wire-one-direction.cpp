// Converted from gcc/testsuite/g++.dg/token-injection/wire-one-direction.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// @wire generates both directions on either side, so a class that declares
// only one of to_wire / from_wire is an error: both or neither.

#include <gtl/native_eval>
#include <tuple>

// clang: an uncaught std::meta::exception in a decorator is the error "the
// call of the decorator is not a constant expression"; its message is a note.
namespace geo
{
  @wire struct only_to // expected-error {{the call of the decorator is not a constant expression}} expected-note@*:* {{geo::only_to declares to_wire but not from_wire; declare both or neither}}
  {
    int v;
    constexpr std::tuple<int> to_wire () const { return { v }; }
  };

  @wire struct only_from // expected-error {{the call of the decorator is not a constant expression}} expected-note@*:* {{geo::only_from declares from_wire but not to_wire}}
  {
    int v;
    static constexpr only_from from_wire (int v) { return { v }; }
  };

  @wire struct both { int v; };
}
