// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s

// recon/spec/behavior.md 3.3a: the place of the expansion
// (access_context::current() as a default argument of the implementation),
// placeholder types, and types not deduced yet.
#include <concepts>
#include <gtl/tokens>
#include <meta>
#include <string>
using seq = std::meta::token_sequence;
using namespace std::meta;

/// The structure of a type: placeholders, references, pointers and const
/// spelled out, so that a test can name a type with a placeholder.
consteval std::string code(info t) {
  if (is_placeholder(t))
    return std::string(is_const(t) ? "const " : "") +
           (is_decltype_auto(t) ? "decltype(auto)" : "auto");
  if (is_rvalue_reference_type(t))
    return "&&" + code(remove_reference(t));
  if (is_lvalue_reference_type(t))
    return "&" + code(remove_reference(t));
  if (is_pointer_type(t))
    return "*" + code(remove_pointer(t));
  if (is_const(t))
    return "const " + code(remove_const(t));
  return std::string(display_string_of(t));
}

/// ret!("code", e): checks the return type of the function it is expanded in
/// (type_of and return_type_of), and expands to (e).
consteval seq ret_impl(seq, seq args,
                       access_context ctx = access_context::current()) {
  auto parts = gtl::split_top_level(args, ",");
  std::string want = gtl::literal_value<std::string>(parts[0][0]);
  info f = ctx.scope();
  std::string got = code(return_type_of(f));
  if (got != want)
    throw std::meta::exception("return_type_of: " + got, ^^ret_impl);
  if (code(return_type_of(type_of(f))) != want)
    throw std::meta::exception("type_of", ^^ret_impl);
  return parts.size() > 1 ? ^^{ (\(parts[1])) } : ^^{ 0 };
}
consteval ret!(...) = ret_impl;

/// var!(v, "code"): checks the type of the variable v of the namespace it is
/// expanded in, and expands to 0.
consteval seq var_impl(seq, seq args,
                       access_context ctx = access_context::current()) {
  auto parts = gtl::split_top_level(args, ",");
  std::string name(gtl::spelling_of(parts[0][0]));
  std::string want = gtl::literal_value<std::string>(parts[1][0]);
  for (info m : members_of(ctx.scope(), access_context::unchecked()))
    if (is_variable(m) && has_identifier(m) && identifier_of(m) == name) {
      if (code(type_of(m)) != want)
        throw std::meta::exception("type_of: " + code(type_of(m)), ^^var_impl);
      return ^^{ 0 };
    }
  throw std::meta::exception("no such variable", ^^var_impl);
}
consteval var!(...) = var_impl;

static int x;

// Before deduction: the declared type, with its placeholder.
auto&& f1() { return ret!("&&auto", x); }
decltype(auto) f2() { return ret!("decltype(auto)", x); }
const auto& f3() { return ret!("&const auto", x); }
auto* f4() { return ret!("*auto", &x); }
auto&& f5() { static const char* s = ret!("&&auto", "s"); return s; }
// Deduced at the first return.
auto f6(bool b) { if (b) return 1L; return ret!("long", 2L); }
// A trailing return type: no placeholder.
auto f7() -> long { return ret!("long", 3L); }
// A constrained placeholder.
std::integral auto f8() { return ret!("auto", 4); }
// A lambda without a return type: its call operator.
auto l = [] { return ret!("auto", 5); };

// After deduction: the deduced type.
static_assert(return_type_of(^^f1) == ^^int&);
static_assert(return_type_of(^^f2) == ^^int&);   // ret! gives (x)
static_assert(return_type_of(^^f3) == ^^const int&);
static_assert(return_type_of(^^f4) == ^^int*);
static_assert(return_type_of(^^f5) == ^^const char*&);
static_assert(return_type_of(^^f6) == ^^long);
static_assert(type_of(^^f6) == ^^long(bool));
static_assert(return_type_of(^^f8) == ^^int);

// Declared, not defined: the placeholder stays.
auto g0();
std::integral auto g1();
decltype(auto) g2();
static_assert(code(return_type_of(^^g0)) == "auto");
static_assert(code(return_type_of(type_of(^^g0))) == "auto");
static_assert(is_placeholder(return_type_of(^^g1)) &&
              return_type_of(^^g1) != return_type_of(^^g0));
static_assert(is_decltype_auto(return_type_of(^^g2)) &&
              !is_decltype_auto(return_type_of(^^g0)) &&
              !is_decltype_auto(return_type_of(^^g1)));

// is_placeholder ignores cv; a reference or pointer to one is not one.
static_assert(!is_placeholder(^^int) && !is_placeholder(^^g0) &&
              !is_decltype_auto(^^int));
auto&& g3();
const auto g4();
auto* g5();
static_assert(!is_placeholder(return_type_of(^^g3)) &&
              is_placeholder(remove_cvref(return_type_of(^^g3))));
static_assert(is_placeholder(return_type_of(^^g4)));
static_assert(!is_placeholder(return_type_of(^^g5)) &&
              is_placeholder(remove_pointer(return_type_of(^^g5))));
static_assert(is_reference_type(return_type_of(^^g3)) &&
              is_pointer_type(return_type_of(^^g5)));

// Operations that need a concrete type throw.
consteval bool throws_size() {
  try {
    (void)size_of(return_type_of(^^g0));
  } catch (std::meta::exception &) {
    return true;
  }
  return false;
}
static_assert(throws_size());
consteval bool throws_alignment() {
  try {
    (void)alignment_of(return_type_of(^^g1));
  } catch (std::meta::exception &) {
    return true;
  }
  return false;
}
static_assert(throws_alignment());
// Traits that ask about the type itself throw; categories and cv do not.
template <class F> consteval int answer(F f) {
  try {
    return f() ? 1 : 0;
  } catch (std::meta::exception &) {
    return 2;
  }
}
constexpr info A = return_type_of(^^g0);
static_assert(answer([] { return is_trivially_copyable_type(A); }) == 2);
static_assert(answer([] { return is_constructible_type(A, {}); }) == 2);
static_assert(answer([] { return is_convertible_type(^^int, A); }) == 2);
static_assert(answer([] { return is_destructible_type(add_lvalue_reference(A)); }) == 2);
static_assert(answer([] { return is_class_type(A); }) == 0);
static_assert(answer([] { return is_const_type(add_const(A)); }) == 1);
static_assert(answer([] { return is_same_type(A, A); }) == 1);
static_assert(!is_complete_type(A));

// A variable in its own initializer, then deduced.
auto v = var!(v, "auto");
const auto& w = var!(w, "&const auto");
static_assert(type_of(^^v) == ^^int);
static_assert(type_of(^^w) == ^^const int&);

// expected-no-diagnostics
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
