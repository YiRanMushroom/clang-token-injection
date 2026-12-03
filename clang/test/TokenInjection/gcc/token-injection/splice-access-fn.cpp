// Converted from gcc/testsuite/g++.dg/token-injection/splice-access-fn.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection %s -o %t
// RUN: %t
// A private member function designated by a splice-expression is not access-checked when it is called ([class.access.base]/5), like a spliced private data member; also in templates (non-dependent and dependent reflections)

#include <meta>

using namespace std::meta;

class S {
  int priv = 1;
  static int sfn() { return 2; }
  int mfn() const { return 3; }
  int over(int) const { return 4; }
  int over(long) const { return 5; }
};

consteval info get(std::string_view n) {
  for (info m : members_of(^^S, access_context::unchecked()))
    if (has_identifier(m) && identifier_of(m) == n) return m;
  return {};
}

template <class T> int in_template(const T& s) {
  return s.[: get("mfn") :]() + [: get("sfn") :]();
}

template <info R, class T> int dependent(const T& s) {
  return s.[: R :]();
}

int main() {
  S s;
  const S* ps = &s;
  int a = s.[: get("priv") :];
  int b = [: get("sfn") :]();
  int c = s.[: get("mfn") :]();
  int d = ps->[: get("mfn") :]();
  int e = in_template(s);
  int f = dependent<get("mfn")>(s);
  if (a + b + c + d + e + f != 1 + 2 + 3 + 3 + 5 + 3)
    __builtin_abort();
}
