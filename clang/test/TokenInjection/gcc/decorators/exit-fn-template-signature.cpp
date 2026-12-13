// Converted from gcc/testsuite/g++.dg/decorators/exit-fn-template-signature.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// REQUIRES: token-injection-open-entity
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections %s -o %t
// RUN: %t
// X2 decorators round 2 exit — a decorator that changes the signature of a function template's specializations (T -> const T&, an added defaulted parameter): calls resolved with the template as written still work, since the transformed function accepts the same arguments; taking its address is an error (neg-templates.C)

#include <meta>
#include <gtl/tokens>
#include <string_view>
#include <string>
#include <type_traits>

// The name of a function or of the template a specialization comes from
// (P2996: a specialization has template arguments, hence no identifier).
consteval std::string_view name_of(std::meta::info f) {
  return has_template_arguments(f) ? identifier_of(template_of(f)) : identifier_of(f);
}

consteval auto by_ref(std::meta::info f) -> std::meta::token_sequence {
  auto params = gtl::list_builder(^^{ , });
  for (auto p : parameters_of(f))
    params += ^^{ const \(remove_cvref(type_of(p)))& \(std::meta::id(identifier_of(p))) };
  return ^^{
    \(return_type_of(f)) \(std::meta::id(name_of(f)))(\(params), int scale = 1)
    {
      auto r = [&] \(body_tokens_of(function_body_of(f))) ();
      for (int i = 1; i < scale; ++i) r = r + r;
      return r;
    }
  };
}

template <class T>
@by_ref T join(T a, T b) { return a + b; }

int copies = 0;
struct Counted {
  int v = 0;
  Counted(int x) : v(x) {}
  Counted(const Counted& o) : v(o.v) { ++copies; }
  Counted operator+(const Counted& o) const { return Counted(v + o.v); }
};

int main() {
  if (join(1, 2) != 3) __builtin_abort();
  if (join(std::string("a"), std::string("b")) != "ab") __builtin_abort();
  // Arguments are taken by reference now: no copies for the parameters.
  Counted a(1), b(2);
  copies = 0;
  if (join(a, b).v != 3) __builtin_abort();
  if (copies != 0) __builtin_abort();
  // The defaulted parameter the decorator added cannot be used: overload
  // resolution uses the template as written (two parameters).
}
