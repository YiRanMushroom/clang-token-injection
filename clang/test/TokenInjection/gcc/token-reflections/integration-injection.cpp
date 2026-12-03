// Converted from gcc/testsuite/g++.dg/token-reflections/integration-injection.C by dg2lit.py
// XFAIL: *
// clang: needs raw-token macro calls name!(...) (T2-CALL).
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fproc-macro %s -o %t
// RUN: %t
// Integration (X1 with M3, M4 and M6): token reflections build injected code, also inside a class template and with a raw-token macro in the reflected body; declarations made from injected tokens have token reflections too (decorators-2)

#include <meta>

using seq = std::meta::token_sequence;

consteval auto twice_m(seq, seq a) -> seq { return ^^{ ((\(a)) * 2) }; }

int compute(int x, int y = 10) { int r = x * y; return r + 1; }
int uses_macro(int x) { return twice_m!(x) + 1; }

struct Orig {
  int a = 4;
  int twice() const { return a * 2; }
};

// A body, a default argument and a body containing a macro call (the
// reflected tokens are the ones written, so the call expands again).
struct Holder {
  consteval {
    std::meta::queue_injection(^^{
      static int compute2(int x, int y = \(default_argument_of(parameters_of(^^compute)[1])))
	\(body_tokens_of(function_body_of(^^compute)))
      static int uses_macro2(int x) \(body_tokens_of(function_body_of(^^uses_macro)))
    });
  }
};

// A member-specification copied into another class.
struct Copy {
  consteval {
    std::meta::queue_injection(member_specification_tokens_of(class_definition_of(^^Orig)));
  }
};

// The same inside a class template (parsed at instantiation, M6).
template <class T> struct TH {
  consteval {
    std::meta::queue_injection(^^{
      static T f(T x, T y) \(body_tokens_of(function_body_of(^^compute)))
    });
  }
};

// A function made from injected tokens has its body recorded (in the
// injected buffer; decorators-2): the tokens copied from compute.
consteval bool body_throws(std::meta::info f)
{
  try { (void) function_body_of(f); return false; }
  catch (std::meta::exception &) { return true; }
}
static_assert(!body_throws(^^Holder::compute2));
static_assert(!body_throws(^^compute));
static_assert(body_tokens_of(function_body_of(^^Holder::compute2))
	      == body_tokens_of(function_body_of(^^compute)));
static_assert(default_argument_of(parameters_of(^^Holder::compute2)[1])
	      == default_argument_of(parameters_of(^^compute)[1]));

int main()
{
  if (Holder::compute2(3) != 31 || Holder::compute2(2, 5) != 11) __builtin_abort();
  if (Holder::uses_macro2(4) != 9 || uses_macro(4) != 9) __builtin_abort();
  Copy c;
  if (c.a != 4 || c.twice() != 8) __builtin_abort();
  if (TH<int>::f(2, 3) != 7 || TH<long>::f(4, 5) != 21) __builtin_abort();
}
