// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

// Spec 3.10: the name a macro declaration consteval X(...) = impl; declares
// is not a call of a visible macro X declared without '!' (as #define X does
// not expand X): import_c_macros in a namespace where c's macros are visible
// declares its own.
#define CM_ADD(a, b) ((a) + (b))
#include <gtl/macros>
constexpr auto defs =
    std::meta::macro_definitions_of(std::meta::current_preprocessor_context());
#undef CM_ADD
namespace c {
consteval {
  gtl::import_c_macros(defs, [](std::string_view n, std::string_view) {
    return n.starts_with("CM_");
  });
}
} // namespace c
using namespace c;
namespace d {
consteval {
  gtl::import_c_macros(defs, [](std::string_view n, std::string_view) {
    return n.starts_with("CM_");
  });
}
} // namespace d
static_assert(d::CM_ADD(1, 2) == 3);
static_assert(c::CM_ADD(2, 2) == 4);

// Written by hand, and injected.
using seq = std::meta::token_sequence;
consteval seq inc(seq, seq a) { return ^^{ (\(a) + 1) }; }
namespace e { consteval INC(...) = inc; }
using namespace e;
namespace f { consteval INC(...) = inc; }
static_assert(f::INC(1) == 2);
namespace g {
consteval { std::meta::queue_injection(^^{ consteval INC(...) = inc; }); }
}
static_assert(g::INC(2) == 3);

// Only the declared name: a consteval function whose declaration begins with
// a macro declared without '!' still expands it.
consteval seq int_type(seq, seq) { return ^^{ int }; }
consteval RET(...) = int_type;
consteval RET ret_f() { return 4; }
static_assert(ret_f() == 4);
consteval RET(x) ret_g() { return 5; }
static_assert(ret_g() == 5);
