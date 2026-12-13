// recon/spec/behavior.md 17.4, examples 1 and 2: <gtl/macros>: the
// declarations of the synopsis, and a module that gives importers the GL_*
// macros of a header as constants.

// REQUIRES: cxx-stdlib
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -I%t/inc
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %{cc} -fsyntax-only -Xclang -verify synopsis.cpp
// RUN: %{cc} --precompile gl.cppm -o gl.pcm
// RUN: %{cc} -fsyntax-only -Xclang -verify -fmodule-file=gl=gl.pcm importer.cpp

//--- inc/GL/gl.h
#define GL_TRIANGLES 0x0004
#define GL_COLOR_BUFFER_BIT 0x00004000
#define GL_VERSION_STRING "4.6"
#define NOT_GL 1
void glBegin(unsigned mode);
#define GL_BEGIN_TRIANGLES glBegin(GL_TRIANGLES)

//--- synopsis.cpp
// expected-no-diagnostics
#include <gtl/macros>
#include <concepts>
#include <string>
#include <vector>
using enum gtl::macro_form;
static_assert(std::is_scoped_enum_v<gtl::macro_form>);
constexpr gtl::macro_form forms[] = {constant, reference, type, function, macro};
static_assert(std::same_as<decltype(gtl::imported_macro::macro), std::string>);   // the preprocessor macro's name
static_assert(std::same_as<decltype(gtl::imported_macro::name), std::string>);    // the name declared for it
static_assert(std::same_as<decltype(gtl::imported_macro::form), gtl::macro_form>);
static_assert(!gtl::import_options{}.exported && !gtl::import_options{}.classify);
static_assert(gtl::import_options{.exported = true, .classify = true}.classify);

#define ONE 1
#define TWO (ONE + ONE)
constexpr auto defs = std::meta::macro_definitions_of(std::meta::current_preprocessor_context());
namespace all {
  // Every parameter but the first has a default.
  consteval {
    std::vector<gtl::imported_macro> made = gtl::import_c_macros(
        defs, [](std::string_view n, std::string_view) { return n == "ONE" || n == "TWO"; });
    // One entry per selected macro; their order is that of preprocessor_definitions (unspecified).
    bool one = false, two = false;
    for (const gtl::imported_macro &m : made) {
      one = one || (m.macro == "ONE" && m.name == "ONE" && m.form == constant);
      two = two || (m.macro == "TWO" && m.name == "TWO" && m.form == macro);
    }
    if (made.size() != 2 || !one || !two)
      throw "import_c_macros";
  }
}
#undef ONE
#undef TWO
static_assert(all::ONE == 1);
// The defaults of Select and Rename.
static_assert(gtl::select_all{}("A", "1") && std::string(gtl::keep_name{}("A")) == "A");

//--- gl.cppm
module;
#include <GL/gl.h>
#include <gtl/macros>
export module gl;

constexpr auto gl_macros = std::meta::macro_definitions_of(std::meta::current_preprocessor_context());
namespace gl {
  consteval {
    gtl::import_c_macros(gl_macros,
                         [](std::string_view n, std::string_view) { return n.starts_with("GL_"); },
                         [](std::string_view n) { return std::string(n.substr(3)); },     // GL_TRIANGLES -> TRIANGLES
                         {.exported = true});
  }
}

//--- importer.cpp
// expected-no-diagnostics
// an importer:
import gl;
static_assert(gl::TRIANGLES == 0x0004);    // OK: a constant
static_assert(gl::COLOR_BUFFER_BIT == 0x4000 && gl::VERSION_STRING[0] == '4');
void draw() { gl::BEGIN_TRIANGLES; }       // a macro without '!': reads as glBegin(0x0004)
