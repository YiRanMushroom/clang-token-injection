// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
//
// SWEEP-STUDY-BUGS (siblings of FIX-IS-CLASS-TYPE-PATTERN): type queries on
// a template's own pattern, its injected-class-name in its body:
// is_class_type, is_union_type, is_enum_type, is_scoped_enum_type,
// has_template_arguments; for a class template and a union template.
#include <meta>
using namespace std::meta;
template <class T> struct C {
  static constexpr bool cls = is_class_type(^^C);
  static constexpr bool uni = is_union_type(^^C);
  static constexpr bool enm = is_enum_type(^^C);
  static constexpr bool scoped = is_scoped_enum_type(^^C);
  static constexpr bool targs = has_template_arguments(^^C);
};
template <class T> union U { static constexpr bool uni = is_union_type(^^U) && is_class_type(^^U) == false; };
static_assert(C<int>::cls && !C<int>::uni && !C<int>::enm && !C<int>::scoped && C<int>::targs);
static_assert(U<int>::uni);
