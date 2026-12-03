// Converted from gcc/testsuite/g++.dg/token-injection/added-hash-syms.C by dg2lit.py
// DG2LIT-MANUAL: dg-do selector "target { c++26 && x86_64-*-linux* }"
// DG2LIT-MANUAL: dg-final scan-assembler (dump/assembler scan)
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -O0 -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// Symbol names of added members: what carries the content tag ("inj" and
// 16 hex digits, an ABI tag) and what does not.  Tagged: non-virtual
// member functions (also static ones, operators, conversion functions),
// member function templates and their specializations, hidden friends
// defined in the added tokens, static data members, nested classes and
// enumerations (so their members, virtual tables and type information and
// the functions that have them in their signatures); a written
// [[gnu::abi_tag]] keeps its tag next to the content tag.  (Members added
// after the class is complete: added-hash-finalize.C.)  Not tagged: written members, virtual functions, a
// function that overrides a virtual function of a base without saying
// so, constructors, the members of an added nested class (it carries the
// tag), a friend declared before the class.

#include <meta>

struct Base { virtual int ov () const { return 0; } };

struct S;
int declared_friend (const S &);

struct S : Base {
  int x = 1;
  int written () const { return x; }
  consteval {
    std::meta::queue_injection (^^{
      int added_at_brace () const { return x + 1; }
      static int added_static () { return 5; }
      template <class T> T added_tmpl (T t) const { return t + x; }
      operator long () const { return x; }
      bool operator== (int i) const { return x == i; }
      friend int added_friend (const S &s) { return s.x * 3; }
      friend int declared_friend (const S &s) { return s.x * 4; }
      virtual int added_virtual () const { return 7; }
      int ov () const { return 8; }
      S (int a) : x (a) { }
      S () = default;
      static int added_sdm;
      static inline int added_inline_sdm = 6;
      struct Nested { virtual int nested_fn () const { return 9; } };
      enum class E { a, b };
      [[gnu::abi_tag ("user")]] int user_tagged () const { return 10; }
    });
  }
};

int S::added_sdm = 4;

int use_nested (S::Nested n) { return n.nested_fn (); }
S::E use_enum (S::E e) { return e; }

int
use ()
{
  S s;
  S::Nested n;
  return s.written () + s.added_at_brace () + S::added_static ()
	 + s.added_tmpl (1) + long (s) + (s == 1) + added_friend (s)
	 + declared_friend (s) + s.added_virtual () + s.ov () + S (3).x
	 + S::added_sdm + S::added_inline_sdm + n.nested_fn ()
	 + s.user_tagged () + use_nested (n)
	 + (int) use_enum (S::E::a);
}

// dg2lit: was { dg-final { scan-assembler "_ZNK1S14added_at_braceB19inj\[0-9a-f\]{16}Ev:" } }
// dg2lit: was { dg-final { scan-assembler "_ZN1S12added_staticB19inj\[0-9a-f\]{16}Ev:" } }
// dg2lit: was { dg-final { scan-assembler "_ZNK1S10added_tmplB19inj\[0-9a-f\]{16}IiEET_S1_:" } }
// dg2lit: was { dg-final { scan-assembler "_ZNK1ScvlB19inj\[0-9a-f\]{16}Ev:" } }
// dg2lit: was { dg-final { scan-assembler "_ZNK1SeqB19inj\[0-9a-f\]{16}Ei:" } }
// dg2lit: was { dg-final { scan-assembler "_Z12added_friendB19inj\[0-9a-f\]{16}RK1S:" } }
// dg2lit: was { dg-final { scan-assembler "_Z15declared_friendRK1S:" } }
// dg2lit: was { dg-final { scan-assembler "_ZN1S9added_sdmB19inj\[0-9a-f\]{16}E:" } }
// dg2lit: was { dg-final { scan-assembler "_ZN1S16added_inline_sdmB19inj\[0-9a-f\]{16}E:" } }
// dg2lit: was { dg-final { scan-assembler "_ZNK1S6NestedB19inj\[0-9a-f\]{16}9nested_fnEv:" } }
// dg2lit: was { dg-final { scan-assembler "_ZTVN1S6NestedB19inj\[0-9a-f\]{16}E:" } }
// dg2lit: was { dg-final { scan-assembler "_ZTIN1S6NestedB19inj\[0-9a-f\]{16}E:" } }
// dg2lit: was { dg-final { scan-assembler "_Z10use_nestedN1S6NestedB19inj\[0-9a-f\]{16}E:" } }
// dg2lit: was { dg-final { scan-assembler "_Z8use_enumN1S1EB19inj\[0-9a-f\]{16}E:" } }
// dg2lit: was { dg-final { scan-assembler "_ZNK1S11user_taggedB19inj\[0-9a-f\]{16}B4userEv:" } }
// dg2lit: was { dg-final { scan-assembler "_ZNK1S7writtenEv:" } }
// dg2lit: was { dg-final { scan-assembler "_ZNK1S13added_virtualEv:" } }
// dg2lit: was { dg-final { scan-assembler "_ZNK1S2ovEv:" } }
// dg2lit: was { dg-final { scan-assembler "_ZN1SC2Ei:" } }
// The members are external as before: COMDAT or global, never local.
// dg2lit: was { dg-final { scan-assembler "\\.weak\[ \t\]+_ZNK1S14added_at_braceB19inj" } }
// dg2lit: was { dg-final { scan-assembler "\\.globl\[ \t\]+_ZN1S9added_sdmB19inj" } }
