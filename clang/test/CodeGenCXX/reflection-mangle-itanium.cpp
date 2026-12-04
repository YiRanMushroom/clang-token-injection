// RUN: %clang_cc1 -std=c++26 -freflection -triple x86_64-unknown-linux-gnu -fblocks \
// RUN:   -emit-llvm -o - %s | FileCheck %s --check-prefixes=CHECK,GCC
// RUN: %if cir-enabled %{ %clang_cc1 -fclangir -std=c++26 -freflection -triple x86_64-unknown-linux-gnu -fblocks -emit-llvm -o - %s | FileCheck %s --check-prefixes=CHECK,GCC %}
// RUN: %clang_cc1 -std=c++26 -freflection -triple x86_64-unknown-linux-gnu -fblocks \
// RUN:   -fexperimental-new-constant-interpreter -emit-llvm -o - %s | FileCheck %s --check-prefixes=CHECK,GCC
// RUN: %clang_cc1 -std=c++26 -freflection -triple x86_64-unknown-linux-gnu -fblocks \
// RUN:   -fexperimental-new-constant-interpreter -freflection-alias-mangling=abi-proposal \
// RUN:   -emit-llvm -o - %s | FileCheck %s --check-prefixes=CHECK,ABI

// Reflections of type aliases (ta): GCC's form by default,
//   ta [<prefix>] <source-name> [<template-args>] _ <type>
// (the template arguments of an alias template specialization included, as
// the GCC fork now writes them), and the ABI proposal's 'ta <name>' with
// -freflection-alias-mangling=abi-proposal.

using info = decltype(^^int);
using Type = int;

template <auto A>
void foo () {}

int main() {
  foo <info {}> ();
  // CHECK: @_Z3fooITnDaLDmnuEEvv
  foo <^^void> ();
  // CHECK: @_Z3fooITnDaLDmtyvEEvv
  foo <^^bool> ();
  // CHECK: @_Z3fooITnDaLDmtybEEvv
  foo <^^char> ();
  // CHECK: @_Z3fooITnDaLDmtycEEvv
  foo <^^signed char> ();
  // CHECK: @_Z3fooITnDaLDmtyaEEvv
  foo <^^unsigned char> ();
  // CHECK: @_Z3fooITnDaLDmtyhEEvv
  foo <^^short> ();
  // CHECK: @_Z3fooITnDaLDmtysEEvv
  foo <^^unsigned short> ();
  // CHECK: @_Z3fooITnDaLDmtytEEvv
  foo <^^int> ();
  // CHECK: @_Z3fooITnDaLDmtyiEEvv
  foo <^^unsigned int> ();
  // CHECK: @_Z3fooITnDaLDmtyjEEvv
  foo <^^long> ();
  // CHECK: @_Z3fooITnDaLDmtylEEvv
  foo <^^unsigned long> ();
  // CHECK: @_Z3fooITnDaLDmtymEEvv
  foo <^^long long> ();
  // CHECK: @_Z3fooITnDaLDmtyxEEvv
  foo <^^unsigned long long> ();
  // CHECK: @_Z3fooITnDaLDmtyyEEvv
  foo <^^float> ();
  // CHECK: @_Z3fooITnDaLDmtyfEEvv
  foo <^^double> ();
  // CHECK: @_Z3fooITnDaLDmtydEEvv
  foo <^^long double> ();
  // CHECK: @_Z3fooITnDaLDmtyeEEvv
  foo <^^__int128> ();
  // CHECK: @_Z3fooITnDaLDmtynEEvv
  foo <^^unsigned __int128> ();
  // CHECK: @_Z3fooITnDaLDmtyoEEvv
  foo <^^Type> ();
  // GCC: @_Z3fooITnDaLDmta4Type_iEEvv
  // ABI: @_Z3fooITnDaLDmta4TypeEEvv
  return 0;
}

struct Record {};
struct WithType { using type = int; };
using Alias = Record;
using Pointer = int *;
Pointer pointer;
template <auto R> void reflect() {}

template <auto R> struct Reflected {};
template <class T> Reflected<^^T *> dependent() { return {}; }

void test() {
  // CHECK: call void @_Z7reflectITnDaLDmtyP6RecordEEvv()
  reflect<^^Record *>();
  // CHECK: call void @_Z7reflectITnDaLDmtyA3_iEEvv()
  reflect<^^int[3]>();
  // CHECK: call void @_Z7reflectITnDaLDmtyFviEEEvv()
  reflect<^^void(int)>();
  // CHECK: call void @_Z7reflectITnDaLDmtyM6RecordiEEvv()
  reflect<^^int Record::*>();
  // GCC: call void @_Z7reflectITnDaLDmta5Alias_6RecordEEvv()
  // ABI: call void @_Z7reflectITnDaLDmta5AliasEEvv()
  reflect<^^Alias>();
  // CHECK: call void @_Z7reflectITnDaLDmtyDv4_iEEvv()
  reflect<^^int __attribute__((ext_vector_type(4)))>();
  // CHECK: call void @_Z7reflectITnDaLDmtyU13block_pointerFviEEEvv()
  reflect<^^void (^)(int)>();
  // CHECK: call void @_Z7reflectITnDaLDmtyDB17_EEvv()
  reflect<^^_BitInt(17)>();
  // CHECK: call {{.*}} @_Z9dependentIiE9ReflectedILDmtyPT_EEv()
  dependent<int>();
  // CHECK: call void @_Z7reflectITnDaLDmtyPiEEvv()
  reflect<^^decltype(pointer)>();
  // GCC: call void @_Z7reflectITnDaLDmta7Pointer_PiEEvv()
  // ABI: call void @_Z7reflectITnDaLDmta7PointerEEvv()
  reflect<^^Pointer>();
  // CHECK: call void @_Z7reflectITnDaLDmtyiEEvv()
  reflect<^^typename WithType::type>();
}

namespace AliasTemplates {
template <class T = int> using A = T;
template <class T> using B = T;
template <unsigned N, unsigned M = N + 1> using Numbers = int;
template <class... Ts> using Pack = int;
template <class T, class... Ts> using MixedPack = int;
template <template <class> class... TTs> using Templates = int;
template <class T> using Ignored = int;
template <info R> using Reflection = int;
namespace Nested { template <class T> using Alias = T; }
template <class T> struct Owner { template <class U> using Alias = int; };
template <class T> Reflected<^^A<T>> dependent_alias() { return {}; }
// CHECK-LABEL: define {{.*}} @_ZN14AliasTemplates5callsEv()
void calls() {
  // GCC: call void @_Z7reflectITnDaLDmta14AliasTemplates1AIiE_iEEvv()
  // ABI: call void @_Z7reflectITnDaLDmtaN14AliasTemplates1AIiEEEEvv()
  reflect<^^A<>>();
  // GCC: call void @_Z7reflectITnDaLDmta14AliasTemplates1BIiE_iEEvv()
  // ABI: call void @_Z7reflectITnDaLDmtaN14AliasTemplates1BIiEEEEvv()
  reflect<^^B<int>>();
  // GCC: call void @_Z7reflectITnDaLDmta14AliasTemplates7NumbersILj2ELj3EE_iEEvv()
  // ABI: call void @_Z7reflectITnDaLDmtaN14AliasTemplates7NumbersILj2ELj3EEEEEvv()
  reflect<^^Numbers<1 + 1>>();
  // GCC: call void @_Z7reflectITnDaLDmta14AliasTemplates4PackIJifEE_iEEvv()
  // ABI: call void @_Z7reflectITnDaLDmtaN14AliasTemplates4PackIJifEEEEEvv()
  reflect<^^Pack<int, float>>();
  // GCC: call void @_Z7reflectITnDaLDmta14AliasTemplates9MixedPackIiJfdEE_iEEvv()
  // ABI: call void @_Z7reflectITnDaLDmtaN14AliasTemplates9MixedPackIiJfdEEEEEvv()
  reflect<^^MixedPack<int, float, double>>();
  // GCC: call void @_Z7reflect{{.*}}9TemplatesIJ{{.*}}EE_iEEvv()
  // ABI: call void @_Z7reflect{{.*}}9TemplatesIJ{{.*}}EEEEEvv()
  reflect<^^Templates<A, B>>();
  // GCC: call void @_Z7reflectITnDaLDmta14AliasTemplates6Nested5AliasIiE_iEEvv()
  // ABI: call void @_Z7reflectITnDaLDmtaN14AliasTemplates6Nested5AliasIiEEEEvv()
  reflect<^^Nested::Alias<int>>();
  // GCC: call void @_Z7reflectITnDaLDmta14AliasTemplates5OwnerIiE5AliasIfE_iEEvv()
  // ABI: call void @_Z7reflectITnDaLDmtaN14AliasTemplates5OwnerIiE5AliasIfEEEEvv()
  reflect<^^Owner<int>::Alias<float>>();
  // GCC: call void @_Z7reflectITnDaLDmta14AliasTemplates7IgnoredIiE_iEEvv()
  // ABI: call void @_Z7reflectITnDaLDmtaN14AliasTemplates7IgnoredIiEEEEvv()
  reflect<^^Ignored<int>>();
  // GCC: call void @_Z7reflectITnDaLDmta14AliasTemplates7IgnoredIfE_iEEvv()
  // ABI: call void @_Z7reflectITnDaLDmtaN14AliasTemplates7IgnoredIfEEEEvv()
  reflect<^^Ignored<float>>();
  // GCC: call void @_Z7reflectITnDaLDmta14AliasTemplates10ReflectionILDmtaS0_1AIiE_iEE_iEEvv()
  // ABI: call void @_Z7reflectITnDaLDmtaN14AliasTemplates10ReflectionILDmtaNS0_1AIiEEEEEEEvv()
  reflect<^^Reflection<^^A<int>>>();
  // The aliased type T_ repeats a template parameter, a substitution candidate.
  // GCC: call {{.*}} @_ZN14AliasTemplates15dependent_aliasIiEE9ReflectedILDmtaS_1AIT_E_S2_EEv()
  // ABI: call {{.*}} @_ZN14AliasTemplates15dependent_aliasIiEE9ReflectedILDmtaNS_1AIT_EEEEv()
  dependent_alias<int>();
}
}

namespace Substituted {
template <info R> struct Owner {
  template <int N> static void f(int (&)[R == ^^int ? N : N + 1]) {}
};
// CHECK-LABEL: define {{.*}} @_ZN11Substituted5callsEv()
void calls() {
  int a[2];
  // CHECK: call void @_ZN11Substituted5Owner{{.*}}eqLDmtyiELDmtyiE
  Owner<^^int>::f<2>(a);
  // CHECK: call void @_ZN11Substituted5Owner{{.*}}eqLDmnuELDmtyiE
  Owner<info{}>::f<1>(a);
  // GCC: call void @_ZN11Substituted5Owner{{.*}}eqLDmta4Type_iELDmtyiE
  // ABI: call void @_ZN11Substituted5Owner{{.*}}eqLDmta4TypeELDmtyiE
  Owner<^^Type>::f<1>(a);
  // GCC: call void @_ZN11Substituted5Owner{{.*}}eqLDmta{{S[0-9]*_}}7IgnoredIiE_iELDmtyiE
  // ABI: call void @_ZN11Substituted5Owner{{.*}}eqLDmtaNS2_IiEEELDmtyiE
  Owner<^^AliasTemplates::Ignored<int>>::f<1>(a);
}
}

// Reflections of every operand kind (itanium-cxx-abi#208 as GCC implements
// it; members of local classes use a <local-name> scope).
namespace Kinds {
namespace N {
int v;
struct C {
  int m;
  static int s;
  void mf();
  C();
  ~C();
  union { int um; };
  template <class T> void mt();
};
int f(int a, int b);
enum E { e1, e2 };
enum class EC { x };
template <class T> struct CT {};
template <class T> void ft(T);
template <class T> int vt;
template <class T> using AT = T;
template <class T> concept Co = true;
namespace Inner {}
namespace NA = Inner;
inline namespace In2 { int iv; }
}
int arr[2];
auto [sb1, sb2] = arr;
// CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmvrZN5Kinds1gEiE1pEEvv()
void g(int p) { reflect<^^p>(); }
// CHECK-DAG: define internal void @_Z7reflectITnDaLDmdmZN5Kinds3locEvE1L2lmEEvv()
// CHECK-DAG: define internal void @_Z7reflectITnDaLDmenZN5Kinds3locEvE2LE2leEEvv()
void loc() {
  struct L { int lm; };
  enum LE { le };
  reflect<^^L::lm>();
  reflect<^^le>();
}
// CHECK-DAG: define internal void @_Z7reflectITnDaLDmdmZN5Kinds4loc2EvE1L2lmEEvv()
void loc2() {
  struct L { int lm; };
  reflect<^^L::lm>();
}
struct HasX { static int x; };
template <template <class> class TT> void ttp() { reflect<^^TT>(); }
template <template <class> class TT> void ttsig(Reflected<^^TT>) {}
template <class T> void dep(Reflected<^^T::x>) {}

void test() {
  // CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmgsEEvv()
  reflect<^^::>();
  // CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmns5Kinds1NEEvv()
  reflect<^^N>();
  // CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmns5Kinds1N5InnerEEvv()
  reflect<^^N::Inner>();
  // CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmna5Kinds1N2NAEEvv()
  reflect<^^N::NA>();
  // CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmns5Kinds1N3In2EEvv()
  reflect<^^N::In2>();
  // CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmvrN5Kinds1N1vEEEvv()
  reflect<^^N::v>();
  // CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmvrN5Kinds1N3In22ivEEEvv()
  reflect<^^N::iv>();
  // CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmdm5Kinds1N1C1mEEvv()
  reflect<^^N::C::m>();
  // CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmdm5Kinds1N1C2umEEvv()
  reflect<^^N::C::um>();
  // CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmvrN5Kinds1N1C1sEEEvv()
  reflect<^^N::C::s>();
  // CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmfnN5Kinds1N1C2mfEvEEvv()
  reflect<^^N::C::mf>();
  // CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmfnN5Kinds1N1CD4EvEEvv()
  reflect<^^N::C::~C>();
  // CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmft5Kinds1N1C2mtEEvv()
  reflect<^^N::C::mt>();
  // CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmfnN5Kinds1N1fEiiEEvv()
  reflect<^^N::f>();
  // CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmen5Kinds1N1E2e1EEvv()
  reflect<^^N::e1>();
  // CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmen5Kinds1N2EC1xEEvv()
  reflect<^^N::EC::x>();
  // CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmct5Kinds1N2CTEEvv()
  reflect<^^N::CT>();
  // CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmft5Kinds1N2ftEEvv()
  reflect<^^N::ft>();
  // CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmvt5Kinds1N2vtEEvv()
  reflect<^^N::vt>();
  // CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmvrN5Kinds1N2vtIiEEEEvv()
  reflect<^^N::vt<int>>();
  // CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmat5Kinds1N2ATEEvv()
  reflect<^^N::AT>();
  // CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmco5Kinds1N2CoEEvv()
  reflect<^^N::Co>();
  // CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmsbN5Kinds3sb1EEEvv()
  reflect<^^sb1>();
  // CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmvrN5Kinds3arrEEEvv()
  reflect<^^arr>();
  // CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmfnN5Kinds1gEiEEvv()
  reflect<^^g>();
  // After substitution, ^^TT is the class template.
  // CHECK-DAG: define linkonce_odr void @_ZN5Kinds3ttpINS_1N2CTEEEvv()
  ttp<N::CT>();
  // CHECK-DAG: define linkonce_odr void @_ZN5Kinds5ttsigINS_1N2CTEEEv9ReflectedILDmttT_EE(
  ttsig<N::CT>({});
  // CHECK-DAG: define linkonce_odr void @_ZN5Kinds3depINS_4HasXEEEv9ReflectedILDmdesrT_1xEE(
  dep<HasX>({});
}
}

// A reflection of a TU-local entity makes the specialization TU-local.
namespace Linkage {
namespace { int hidden; struct Hidden {}; namespace Anon {} }
static int internal_var;
int external_var;
using HiddenAlias = Hidden;
void test() {
  // CHECK-DAG: define internal void @_Z7reflectITnDaLDmvrN7Linkage12_GLOBAL__N_16hiddenEEEvv()
  reflect<^^hidden>();
  // CHECK-DAG: define internal void @_Z7reflectITnDaLDmtyN7Linkage12_GLOBAL__N_16HiddenEEEvv()
  reflect<^^Hidden>();
  // CHECK-DAG: define internal void @_Z7reflectITnDaLDmns7Linkage12_GLOBAL__N_14AnonEEvv()
  reflect<^^Anon>();
  // CHECK-DAG: define internal void @_Z7reflectITnDaLDmvrN7LinkageL12internal_varEEEvv()
  reflect<^^internal_var>();
  // GCC-DAG: define internal void @_Z7reflectITnDaLDmta7Linkage11HiddenAlias_NS0_12_GLOBAL__N_16HiddenEEEvv()
  // ABI-DAG: define internal void @_Z7reflectITnDaLDmtaN7Linkage11HiddenAliasEEEvv()
  reflect<^^HiddenAlias>();
  // CHECK-DAG: define linkonce_odr void @_Z7reflectITnDaLDmvrN7Linkage12external_varEEEvv()
  reflect<^^external_var>();
}
}
