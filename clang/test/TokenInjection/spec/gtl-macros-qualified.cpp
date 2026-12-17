// Spec 3.10, 17.4 (FIX-IMPORT-C-MACROS-QUALIFIED): in the arguments of a
// macro gtl::import_c_macros declared, a qualified name of another macro it
// imported (c::CM_ONE in c::CM_ADD(2, c::CM_ONE)) is passed to preprocess as
// its plain name, so it expands as in C (it gave c::1). Both forms: the macro
// without '!' and, for a name taken already, name!.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
#define CM_ONE 1
#define CM_ADD(a, b) ((a) + (b))
#define CM_TWICE(x) CM_ADD(x, x)
#define CM_SUM(a, b) ((a) + (b))
#include <gtl/macros>

constexpr auto defs = std::meta::macro_definitions_of(std::meta::current_preprocessor_context());
#undef CM_ONE
#undef CM_ADD
#undef CM_TWICE
#undef CM_SUM
namespace c {
int CM_SUM; // taken: CM_SUM is imported as CM_SUM!
consteval {
  gtl::import_c_macros(defs, [](std::string_view n, std::string_view) { return n.starts_with("CM_"); });
}
} // namespace c

static_assert(c::CM_ADD(2, c::CM_ONE) == 3);
static_assert(c::CM_ADD(c::CM_ONE, ::c::CM_ONE) == 2);
static_assert(c::CM_TWICE(c::CM_ONE) == 2);
static_assert(c::CM_SUM!(4, c::CM_ONE) == 5);
using namespace c;
static_assert(CM_ADD(2, c::CM_ONE) == 3 && CM_ADD(2, CM_ONE) == 3);
