// Converted from gcc/testsuite/g++.dg/token-injection/integration-clone-in-template.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// Integration (M10 with M6): declaration_of / forwarding_call_for used in a consteval block of a class template; the clones are parsed per specialization at instantiation

#include <meta>

struct Calc {
  int add(int a, int b) { return a + b; }
  int neg(int a) { return -a; }
};
struct Text {
  int len(const char *s) { int n = 0; while (s[n]) ++n; return n; }
};

template <class T> struct Logged {
  T impl;
  int calls = 0;
  consteval {
    for (std::meta::info m : members_of(^^T, std::meta::access_context::current()))
      if (is_function(m) && !is_special_member_function(m))
	{
	  auto d = std::meta::declaration_of(m);
	  std::meta::queue_injection(^^{
	    \(d) { ++calls; return \(std::meta::forwarding_call_for(d, ^^{ impl })); }
	  });
	}
  }
};

int main()
{
  Logged<Calc> c{};
  Logged<Text> t{};
  if (c.add(2, 3) != 5 || c.neg(4) != -4 || c.calls != 2) __builtin_abort();
  if (t.len("abcd") != 4 || t.calls != 1) __builtin_abort();
}
