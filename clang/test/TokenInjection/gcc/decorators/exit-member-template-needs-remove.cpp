// Converted from gcc/testsuite/g++.dg/decorators/exit-member-template-needs-remove.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// REQUIRES: token-injection-open-entity
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections %s -o %t
// RUN: %t | FileCheck %s
// (needs std::meta::remove and define_outside: integral_only changes the signature; set_initializer on a static data member template specialization is not supported; the set_body part is exit-member-template.C) X2 decorators round 3 exit — member function templates and static data member templates with the decorator after the template-head: each specialization is transformed once; the transformed members are added to the class under a reserved name, so they do not take part in overload resolution; a member whose transformed form does not accept the call is discarded and another overload chosen

#include <meta>
#include <gtl/tokens>
#include <string_view>
#include <cstdio>

using seq = std::meta::token_sequence;

consteval std::string_view name_of(std::meta::info f) {
  return has_template_arguments(f) ? identifier_of(template_of(f)) : identifier_of(f);
}

// Logs each call of the member; the body is the written one (a lambda that
// captures this).
consteval seq logged(std::meta::info f) {
  auto params = gtl::list_builder(^^{ , });
  for (auto p : parameters_of(f))
    params += ^^{ \(type_of(p)) \(std::meta::id(identifier_of(p))) };
  auto quals = is_const(f) ? ^^{ const } : ^^{ };
  auto ty = display_string_of(type_of(parameters_of(f)[0]));
  return ^^{
    \(return_type_of(f)) \(std::meta::id(name_of(f)))(\(params)) \(quals) {
      std::printf("call %s with %s\n", \(std::meta::str_lit(name_of(f))), \(std::meta::str_lit(ty)));
      return [&] \(body_tokens_of(function_body_of(f))) ();
    }
  };
}

// A static data member template: twice the written value.
consteval seq doubled(std::meta::info v) {
  return ^^{ static constexpr \(remove_const(type_of(v))) \(std::meta::id(name_of(v))) = 2 * \(v); };
}

// Integral specializations as written, the others unusable.
struct no_match { };
consteval seq integral_only(std::meta::info f) {
  if (is_integral_type(type_of(parameters_of(f)[0])))
    return declaration_tokens_of(f);
  return ^^{ void \(std::meta::id(name_of(f)))(no_match) const; };
}

struct Calc {
  int base = 10;

  template <class T>
  @logged T add(T x) const { return base + x; }

  template <class T>
  @doubled static constexpr T scale = T(2);

  template <class T>
  @integral_only T half(T x) const { return x / 2; }
  long double half(long double x) const { return x * 0.5L; }
};

// A member template of a class template.
template <class U>
struct Holder {
  U held;
  template <class T>
  @logged T plus(T x) const { return held + x; }
};

int main() {
  Calc c;
  int a = c.add(5);
  double b = c.add(2.5);
  int h = c.half(9);
  long double hf = c.half(3.0f);       // half<float> discarded -> half(long double)
  std::printf("add: %d %.1f; scale: %d %.1f; half: %d %.2Lf\n", a, b,
	      Calc::scale<int>, Calc::scale<double>, h, hf);
  if (a != 15 or b != 12.5 or Calc::scale<int> != 4 or h != 4 or hf != 1.5L)
    __builtin_abort();
  Holder<int> hold{1};
  if (hold.plus(2L) != 3L) __builtin_abort();
}
// dg2lit: dg-output, see the CHECK lines at the end
// dg2lit: dg-output, see the CHECK lines at the end
// dg2lit: dg-output, see the CHECK lines at the end
// dg2lit: dg-output, see the CHECK lines at the end

// dg-output of the original test:
// CHECK: call add with int{{.*}}
call add with double{{.*}}
add: 15 12{{.}}5; scale: 4 4{{.}}0; half: 4 1{{.}}50{{.*}}
call plus with long int
