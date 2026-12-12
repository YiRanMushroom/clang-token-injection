// recon/spec/behavior.md 2.7, example 2: is_well_formed: the results for parts of declarations at namespace scope.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;
using seq = token_sequence;

using std::meta::is_well_formed;
consteval {
  bool a = is_well_formed(^^{ int n = 1 });              // true: a ; may follow
  bool b = is_well_formed(^^{ int n = 1; });             // true
  bool c = is_well_formed(^^{ });                        // true
  bool d = is_well_formed(^^{ 1 + 2 });                  // false: at namespace scope no declaration starts so
  bool e = is_well_formed(^^{ int n = ) });              // false
  bool f = is_well_formed(^^{ int n = "no"; });          // false: a const char * does not convert to int
  queue_injection(^^{ int m = 1; });
  bool g = is_well_formed(^^{ int m = 2; });             // false: m is already queued in this block
  bool h = is_well_formed(^^{ struct S { int v; }; });   // true, and S does not exist afterwards
  if (!a) throw 'a';
  if (!b) throw 'b';
  if (!c) throw 'c';
  if (d) throw 'd';
  if (e) throw 'e';
  if (f) throw 'f';
  if (g) throw 'g';
  if (!h) throw 'h';
  if (is_well_formed(^^{ S s; })) throw 'S';             // S does not exist afterwards
  if (is_well_formed(^^{ int k = n; })) throw 'n';       // nor does n
}
int *use_m = &m;                                         // what the block queued is there
struct S { };                                            // and S is free
