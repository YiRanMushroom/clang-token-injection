// Converted from gcc/testsuite/g++.dg/decorators/dump-injection-decorator.C by dg2lit.py
// The dg-final scans are the LOG checks at the end (locations point at the
// decorator's name, after the '@'; a decorator macro is a macro:raw record).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -fdump-lang-injection=stdout %s | FileCheck %s --check-prefix=LOG --match-full-lines
// expected-no-diagnostics
// -fdump-lang-injection (IMPLEMENTATION_NOTES, "Dumps"): a record per
// decorator run and per metafunction run by the work queue (with its
// round) or as on_finalize / on_instantiation; one level deeper, what the
// evaluation did (annotate, remove, add_base, set_body,
// set_initializer, queue_injection) and the operations the result
// returned; decorator macros.

#include <meta>

using std::meta::info;
using namespace std::meta;

struct Base { };

consteval void fin (info) { }
consteval void check (info) { }
consteval void derived_hook (info) { }
consteval void inst_hook (info c) { queue_injection (c, ^^{ int from_hook; }); }

consteval decorator_result base_dec (info) { return on_derived (^^derived_hook); }
@base_dec struct B0 { };

consteval decorator_result change (info c)
{
  annotate (c, reflect_constant (7));
  ;
  add_base (c, ^^Base);
  /* A class decorator only adds (members are changed by their own
     decorators).  */
  ;
  queue_injection (c, ^^{ double q; });
  return add_members (^^{ int z = \(std::meta::reflect_constant(1 + 2)); })
	 .with_next (define_outside (^^{ int outside () { return 1; } }))
	 .with_next (on_finalize (^^fin))
	 .with_next (on_class_completing (^^check));
}

consteval decorator_result rebody (info f)
{
  set_body (f, ^^{ { return 7; } });
  return keep ();
}

consteval decorator_result reinit (info m)
{
  set_initializer (m, ^^{ = 99 });
  return keep ();
}

@std::meta::macro
consteval std::meta::token_sequence tagged (std::meta::token_sequence, std::meta::token_sequence)
{
  return ^^{ };
}

@change @tagged() struct [[=1]] D : B0 {
  int x;
  int y;
  @rebody int f () { return 1; }
  @reinit int m = 1;
};

consteval decorator_result on_inst (info) { return on_instantiation (^^inst_hook); }

@on_inst template<class T>
struct W { T t; };

W<int> w;

// Member decorators run first, in declaration order.
// dg2lit: was { dg-final { scan-lang-dump {\n#[0-9]+ decorator rebody -> D::f at [^\n]*:60:3\n  #[0-9]+ set_body rebody -> D::f at [^\n]*:42:12\n    \| \{\n    \|   return 7;\n    \| \}\n  #[0-9]+ op:keep rebody -> D::f at [^\n]*:60:3\n} "injection" } }
// dg2lit: was { dg-final { scan-lang-dump {\n#[0-9]+ decorator reinit -> D::m at [^\n]*:61:3\n  #[0-9]+ set_initializer reinit -> D::m at [^\n]*:48:19\n    \| = 99\n} "injection" } }
// dg2lit: was { dg-final { scan-lang-dump {\n#[0-9]+ macro:decorator tagged -> D at [^\n]*:57:10\n  \| \[\[maybe_unused\]\]\n} "injection" } }
// dg2lit: was { dg-final { scan-lang-dump {\n#[0-9]+ decorator change -> D at [^\n]*:57:1\n  #[0-9]+ annotate change -> D at [^\n]*:27:12\n    \| \[\[=7\]\]\n  #[0-9]+ add_base change -> D at [^\n]*:29:12\n    \| public Base\n  #[0-9]+ queue_injection change -> D at [^\n]*:33:19\n    \| double q;\n  #[0-9]+ op:add_members change -> D at [^\n]*:57:1\n    \| int z = std::meta::reflect_constant\(3\) /\*entity\*/;\n  #[0-9]+ op:define_outside change -> D at [^\n]*:57:1\n    \| int outside \(\) \{\n    \|   return 1;\n    \| \}\n  #[0-9]+ op:on_finalize fin -> D at [^\n]*:57:1\n  #[0-9]+ op:on_class_completing check -> D at [^\n]*:57:1\n} "injection" } }
// The work queue: on_class_completing, on_derived of the base, round 1.
// dg2lit: was { dg-final { scan-lang-dump {\n#[0-9]+ hook:on_class_completing check -> D at [^\n]*:57:1 round 1\n} "injection" } }
// dg2lit: was { dg-final { scan-lang-dump {\n#[0-9]+ hook:on_derived derived_hook -> D at [^\n]*:23:1 round 1\n} "injection" } }
// dg2lit: was { dg-final { scan-lang-dump {\n#[0-9]+ hook:on_finalize fin -> D at [^\n]*:57:1\n} "injection" } }
// dg2lit: was { dg-final { scan-lang-dump {\n#[0-9]+ decorator on_inst -> W at [^\n]*:66:1\n  #[0-9]+ op:on_instantiation inst_hook -> W at [^\n]*:66:1\n} "injection" } }
// dg2lit: was { dg-final { scan-lang-dump {\n#[0-9]+ hook:on_instantiation inst_hook -> W<int> at [^\n]*:66:1\n  #[0-9]+ queue_injection inst_hook -> W<int> at [^\n]*:20:53\n    \| int from_hook;\n} "injection" } }

// LOG:#{{[0-9]+}} decorator rebody -> D::f at {{.*}}:66:4
// LOG-NEXT:  #{{[0-9]+}} set_body rebody -> D::f at {{.*}}:47:3
// LOG-NEXT:    | {
// LOG-NEXT:    |   return 7;
// LOG-NEXT:    | }
// LOG-NEXT:  #{{[0-9]+}} op:keep rebody -> D::f at {{.*}}:66:4
// LOG-NEXT:#{{[0-9]+}} decorator reinit -> D::m at {{.*}}:67:4
// LOG-NEXT:  #{{[0-9]+}} set_initializer reinit -> D::m at {{.*}}:53:3
// LOG-NEXT:    | = 99
// LOG-NEXT:  #{{[0-9]+}} op:keep reinit -> D::m at {{.*}}:67:4
// LOG-NEXT:#{{[0-9]+}} decorator change -> D at {{.*}}:63:2
// LOG-NEXT:  #{{[0-9]+}} annotate change -> D at {{.*}}:32:3
// LOG-NEXT:    | {{\[\[=7\]\]}}
// LOG-NEXT:  #{{[0-9]+}} add_base change -> D at {{.*}}:34:3
// LOG-NEXT:    | public Base
// LOG-NEXT:  #{{[0-9]+}} queue_injection change -> D at {{.*}}:38:3
// LOG-NEXT:    | double q;
// LOG-NEXT:  #{{[0-9]+}} op:add_members change -> D at {{.*}}:63:2
// LOG-NEXT:    | int z = std::meta::reflect_constant(3) /*entity*/;
// LOG-NEXT:  #{{[0-9]+}} op:define_outside change -> D at {{.*}}:63:2
// LOG-NEXT:    | int outside () {
// LOG-NEXT:    |   return 1;
// LOG-NEXT:    | }
// LOG-NEXT:  #{{[0-9]+}} op:on_finalize fin -> D at {{.*}}:63:2
// LOG-NEXT:  #{{[0-9]+}} op:on_class_completing check -> D at {{.*}}:63:2
// LOG-NEXT:#{{[0-9]+}} hook:on_class_completing check -> D at {{.*}}:63:2 round 1
// An on_derived hook is at the base specifier of the derived class (spec 0.3a).
// LOG-NEXT:#{{[0-9]+}} hook:on_derived derived_hook -> D at {{.*}}:63:37 round 1
// LOG-NEXT:#{{[0-9]+}} hook:on_finalize fin -> D at {{.*}}:63:2
// LOG-NEXT:#{{[0-9]+}} decorator on_inst -> W at {{.*}}:72:2
// LOG-NEXT:  #{{[0-9]+}} op:on_instantiation inst_hook -> W at {{.*}}:72:2
// LOG-NEXT:#{{[0-9]+}} hook:on_instantiation inst_hook -> W<int> at {{.*}}:72:2
// LOG-NEXT:  #{{[0-9]+}} queue_injection inst_hook -> W<int> at {{.*}}:25:37
// LOG-NEXT:    | int from_hook;
