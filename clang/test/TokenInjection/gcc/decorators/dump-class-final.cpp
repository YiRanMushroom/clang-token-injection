// Converted from gcc/testsuite/g++.dg/decorators/dump-class-final.C by dg2lit.py
// DG2LIT-MANUAL: dg-final scan-lang-dump (dump/assembler scan)
// DG2LIT-MANUAL: dg-final scan-lang-dump-not (dump/assembler scan)
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note -fdump-lang-class-final=%t.class-final %s
// RUN: FileCheck %s --input-file=%t.class-final --strict-whitespace --match-full-lines
// expected-no-diagnostics
// -fdump-lang-class-final (IMPLEMENTATION_NOTES, "Dumps"): the definition
// of every class that metaprogramming changed, printed when it is
// complete: the final base clause, the members in their final order from
// their tokens (written members as written, added ones with "added by",
// removed ones as a comment), replaced bodies and initializers in their new
// form, annotations as [[=...]].  Classes nobody changed are not printed.
// (A member replaced by its own decorator would be printed as removed.)

#include <meta>

using std::meta::info;
using seq = std::meta::token_sequence;
using namespace std::meta;

struct Base { };

consteval decorator_result change (info c)
{
  annotate (c, reflect_constant (7));
  add_base (c, ^^Base);
  /* A class decorator only adds (members are changed by their own
     decorators: std::meta::replace, discard, set_body,
     set_initializer).  */
  queue_injection (c, ^^{ double q; });
  return add_members (^^{ private: int z = \(std::meta::reflect_constant(1 + 2)); using base_t = \(^^Base); });
}

consteval decorator_result rebody (info f)
{
  set_body (f, ^^{ { return 7; } });
  return keep ();
}

consteval decorator_result reinit (info m)
{
  annotate (m, reflect_constant (5));
  set_initializer (m, ^^{ = 99 });
  return keep ();
}

consteval seq make_getter (seq, seq args)
{
  return ^^{ int get () const { return \(args); } };
} consteval make_getter!(...) = make_getter;

@change struct D {
  int x;
  int y;
  make_getter!(x)
  @rebody int f () { return 1; }
  @reinit [[=2]] int m = 1;
  int n [[=3]] = 4;
};

// Not changed: not printed.
struct Plain { int a; };

// A class template specialization: an explicit one, and an implicit
// instantiation whose members come from the template.
template<class T>
struct Box { T v; };

consteval decorator_result extra (info) { return add_members (^^{ int extra = 5; }); }

template<> @extra struct Box<int> { int w; };

template<class T>
@extra struct Wrap { T t; void f () { } };

Wrap<long> wl;

// Members injected by a consteval block.
struct E {
  int a;
  consteval { queue_injection (^^{ int from_block; }); }
};

// dg2lit: was { dg-final { scan-lang-dump {^;; -fdump-lang-class-final, format 1\n} "class-final" } }
// dg2lit: was { dg-final { scan-lang-dump {\nstruct \[\[=7\]\] D : public Base \{  // base Base added by change at [^\n]*:22\n  int x;\n  int y;\n  int get \(\) const \{\n    return x;\n  \}  // added by make_getter at [^\n]*:51; tag inj[0-9a-f]{16}\n  int f \(\) \{\n    return 7;\n  \}  // body set by rebody at [^\n]*:32\n  \[\[=2\]\] \[\[=5\]\] int m = 99;  // initializer set by reinit at [^\n]*:39\n  int n \[\[= 3\]\] = 4;\nprivate:\n  int z = \[: std::meta::reflect_constant\(3\) /\*entity\*/ :\];  // added by change at [^\n]*:48\n  using base_t = Base /\*entity\*/;  // added by change at [^\n]*:48\n  double q;  // added by change at [^\n]*:48\n\};\n} "class-final" } }
// dg2lit: was { dg-final { scan-lang-dump-not {struct Plain} "class-final" } }
// dg2lit: was { dg-final { scan-lang-dump {\ntemplate<> struct Box<int> \{\n  int w;\n  int extra = 5;  // added by extra at [^\n]*:67\n\};\n} "class-final" } }
// dg2lit: was { dg-final { scan-lang-dump {\ntemplate<> struct Wrap<long int> \{\n  long int t;\n  void f\(\);\n  int extra = 5;  // added by extra at [^\n]*:70\n\};\n} "class-final" } }
// dg2lit: was { dg-final { scan-lang-dump {\nstruct E \{\n  int a;\n  int from_block;  // added by <consteval-block> at [^\n]*:77\n\};\n} "class-final" } }

// The dump (clang prints the type 'long int' as 'long').
// CHECK:;; -fdump-lang-class-final, format 1
// CHECK-NEXT:struct {{\[\[}}=7{{\]\]}} D : public Base {  // base Base added by change at {{.*}}dump-class-final.cpp:27
// CHECK-NEXT:  int x;
// CHECK-NEXT:  int y;
// CHECK-NEXT:  int get () const {
// CHECK-NEXT:    return x;
// CHECK-NEXT:  }  // added by make_getter at {{.*}}dump-class-final.cpp:56; tag inj108abf0c35a6c4e5
// CHECK-NEXT:  int f () {
// CHECK-NEXT:    return 7;
// CHECK-NEXT:  }  // body set by rebody at {{.*}}dump-class-final.cpp:37
// CHECK-NEXT:  {{\[\[}}=2{{\]\]}} {{\[\[}}=5{{\]\]}} int m = 99;  // initializer set by reinit at {{.*}}dump-class-final.cpp:44
// CHECK-NEXT:  int n {{\[\[}}= 3{{\]\]}} = 4;
// CHECK-NEXT:private:
// CHECK-NEXT:  int z = [: std::meta::reflect_constant(3) /*entity*/ :];  // added by change at {{.*}}dump-class-final.cpp:53
// CHECK-NEXT:  using base_t = Base /*entity*/;  // added by change at {{.*}}dump-class-final.cpp:53
// CHECK-NEXT:public:
// CHECK-NEXT:  double q;  // added by change at {{.*}}dump-class-final.cpp:53
// CHECK-NEXT:};
// CHECK-EMPTY:
// CHECK-NEXT:template<> struct Box<int> {
// CHECK-NEXT:  int w;
// CHECK-NEXT:  int extra = 5;  // added by extra at {{.*}}dump-class-final.cpp:72
// CHECK-NEXT:};
// CHECK-EMPTY:
// CHECK-NEXT:template<> struct Wrap<long> {
// CHECK-NEXT:  long t;
// CHECK-NEXT:  void f();
// CHECK-NEXT:  int extra = 5;  // added by extra at {{.*}}dump-class-final.cpp:75
// CHECK-NEXT:};
// CHECK-EMPTY:
// CHECK-NEXT:struct E {
// CHECK-NEXT:  int a;
// CHECK-NEXT:  int from_block;  // added by <consteval-block> at {{.*}}dump-class-final.cpp:82
// CHECK-NEXT:};
