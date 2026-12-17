// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify forms.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection --precompile -Xclang -verify gl.cppm -o gl.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -fmodule-file=gl=gl.pcm use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection --precompile -Xclang -verify cgl.cppm -o cgl.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -fmodule-file=cgl=cgl.pcm c-style.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection --precompile -Xclang -verify nsgl.cppm -o nsgl.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -fmodule-file=nsgl=nsgl.pcm ns-use.cpp

// Spec 17.4: gtl::import_c_macros declares, for each selected macro, a macro
// called without '!' (3.10) that forwards to the preprocessor, so the name is
// used as in C; a name declared already gives the name! form.

//--- c.h
// glad's patterns
#define GLAPI extern
#define APIENTRY
#define APIENTRYP APIENTRY *
#define GLchar char
#define GL_TRIANGLES 0x0004
#define GL_INVALID_INDEX 0xFFFFFFFFu
#define GL_VERSION_STRING "4.6"
#define GL_COLOR_BUFFER_BIT 0x00004000
#define GL_NEG (-1)
#define GL_CAST ((unsigned)0x8B31)
typedef void (APIENTRYP PFNGLCLEARPROC)(unsigned mask);
GLAPI PFNGLCLEARPROC glad_glClear;
#define glClear glad_glClear
void glBegin(unsigned mode);
// GLEW's patterns
typedef unsigned char GLboolean;
#define GLEW_GET_VAR(x) (*(const GLboolean*)&x)
#define GLEW_GET_FUN(x) x
extern GLboolean __GLEW_VERSION_1_1;
#define GLEW_VERSION_1_1 GLEW_GET_VAR(__GLEW_VERSION_1_1)
// once or more
#define TWICE_PLUS(a, b) ((a) + (b))
#define MAX_OF(a, b) ((a) > (b) ? (a) : (b))
#define PICK(c, a) ((c) ? (a) : 0)
#define AND_THEN(a, b) ((a) && (b))
#define FIRST_OR(a, b) ((a) ? 1 : (b))
#define CAT(a, b) a##b
#define STR(a) #a
#define LOG(fmt, ...) f(fmt __VA_OPT__(,) __VA_ARGS__)
#define CHECK(x) do { if (!(x)) return; } while (0)
#define SQUARE(x) ((x) * (x))
#define NEGATE(x) (-(x))
#define MAKE_VERSION(major, minor) (major * 10000 + minor)
#define SIZE_OF(x) sizeof(x)
#define IS_CONST(x) __builtin_constant_p(x)
#define ID(x) (x)
#define CALL1(f, x) f(x)
// evaluated at each use
long now_count();
#define NOW now_count()
#define HERE __LINE__
// a name declared where the block stands
#define taken 1

//--- forms.cpp
#include <meta>
#include <string>
#include "c.h"
constexpr auto defs = std::meta::macro_definitions_of(std::meta::current_preprocessor_context());
#include <gtl/macros>
#include <type_traits>
#undef taken
namespace d { int d_taken = 7; }

PFNGLCLEARPROC glad_glClear = nullptr;
GLboolean __GLEW_VERSION_1_1 = 0;
long now_count() { static long n; return ++n; }

consteval bool mine(std::string_view n, std::string_view) {
  for (std::string_view m : {"GLAPI", "APIENTRY", "APIENTRYP", "GLchar", "GL_TRIANGLES", "GL_INVALID_INDEX",
                             "GL_VERSION_STRING", "glClear", "GLEW_GET_VAR", "GLEW_GET_FUN",
                             "GLEW_VERSION_1_1", "TWICE_PLUS", "MAX_OF", "PICK", "AND_THEN", "FIRST_OR",
                             "CAT", "STR", "LOG", "CHECK", "SQUARE", "NEGATE", "NOW", "HERE", "taken",
                             "MAKE_VERSION", "SIZE_OF", "ID", "CALL1", "IS_CONST", "GL_NEG", "GL_CAST",
                             "GL_COLOR_BUFFER_BIT"})
    if (n == m)
      return true;
  return false;
}

// Every selected macro is a macro called without '!' that forwards to the
// preprocessor, unqualified inside the namespace.
namespace d {
consteval {
  // Prefixed: the header's macros are still defined here.
  auto r = gtl::import_c_macros(defs, [](std::string_view n, std::string_view v) { return mine(n, v); },
                                [](std::string_view n) { return "d_" + std::string(n); });
  static_assert(std::is_same_v<decltype(r), std::vector<gtl::imported_macro>>);
  if (r.size() != 33)
    throw "count";
  // The order of preprocessor_definitions.
  std::size_t i = 0;
  for (auto [n, v] : std::meta::preprocessor_definitions(defs))
    if (mine(n.substr(0, n.find('(')), v) && r[i++].macro != n.substr(0, n.find('(')))
      throw "order";
  for (auto &m : r)
    if (m.name != "d_" + m.macro)
      throw "name";
}
// Constants read as their tokens, usable in constant expressions, as in C.
static_assert(d_GL_TRIANGLES == 4 && d_GL_INVALID_INDEX == 0xFFFFFFFFu && d_GL_VERSION_STRING[0] == '4');
static_assert(d_GL_NEG == -1 && d_GL_CAST == 0x8B31u);
static_assert(std::is_same_v<decltype(d_GL_TRIANGLES), int>);
// glad's pointer, called through its current value.
static_assert(&d_glClear == &glad_glClear);
static_assert(&d_GLEW_VERSION_1_1 == &__GLEW_VERSION_1_1);
inline void clear() { d_glClear(d_GL_COLOR_BUFFER_BIT); }
// Types and attributes.
d_GLAPI int declared_extern;
d_GLchar letter = 'x';
static_assert(std::is_same_v<decltype(letter), char>);
// Function-like macros as in C: arguments as written, # and ##, statements.
static_assert(d_TWICE_PLUS(2, 3) == 5 && d_NEGATE(4) == -4 && d_SQUARE(3) == 9);
static_assert(d_MAX_OF(2, d_GL_TRIANGLES) == 4 && d_PICK(true, 9) == 9 && d_PICK(false, 9) == 0);
static_assert(&d_GLEW_GET_VAR(__GLEW_VERSION_1_1) == &__GLEW_VERSION_1_1);
static_assert(&d_ID(__GLEW_VERSION_1_1) == &__GLEW_VERSION_1_1);
constexpr int twice(int v) { return 2 * v; }
static_assert(d_CALL1(twice, 1 + 2) == 6);
// The macro's own precedence: 1 + 1 * 10000 + 2.
static_assert(d_MAKE_VERSION(1 + 1, 2) == 10003);
static_assert(d_SIZE_OF(int) == sizeof(int));
static_assert(std::string_view(d_STR(a + b)) == "a + b" && d_CAT(GL_, TRIANGLES) == 4);
static_assert(d_SQUARE!(3) == 9);
inline void check(int v) { d_CHECK(v > 0); }
// Evaluated at each use.
int at_each_use() { return d_NOW + d_NOW; }
static_assert(d_HERE == __LINE__);
// A name declared already: name!.
static_assert(d_taken!() == 1);
int still_taken() { return d_taken; }
}
static_assert(d::d_MAX_OF(1, 2) == 2);

// A name declared already gives only name!; the others are plain.
namespace e {
constexpr int e_GL_TRIANGLES = 0;
int e_SQUARE;
consteval {
  gtl::import_c_macros(defs, [](std::string_view n, std::string_view) {
                         return n == "GL_TRIANGLES" || n == "SQUARE" || n == "GL_NEG";
                       },
                       [](std::string_view n) { return "e_" + std::string(n); });
}
static_assert(e_GL_TRIANGLES!() == 4 && e_GL_TRIANGLES == 0);
static_assert(e_SQUARE!(3) == 9 && e_GL_NEG == -1);
}

// Importing again: the same macro of the same definitions is skipped, in
// both forms; the others are declared (two overlapping calls).
namespace f {
int f_SQUARE;
consteval {
  gtl::import_c_macros(defs, [](std::string_view n, std::string_view) {
                         return n == "GL_TRIANGLES" || n == "SQUARE";
                       },
                       [](std::string_view n) { return "f_" + std::string(n); });
}
consteval {
  if (gtl::import_c_macros(defs, [](std::string_view n, std::string_view) {
                             return n == "GL_TRIANGLES" || n == "SQUARE" ||
                                    n == "GL_NEG";
                           },
                           [](std::string_view n) { return "f_" + std::string(n); })
          .size() != 1)
    throw "only GL_NEG is new";
}
static_assert(f_GL_TRIANGLES == 4 && f_SQUARE!(3) == 9 && f_GL_NEG == -1);
}

// A name that is already another macro without '!' is an error naming both.
namespace g {
consteval std::meta::token_sequence four(std::meta::token_sequence,
                                         std::meta::token_sequence) {
  return ^^{ 4 };
}
consteval neg(...) = four;
// expected-error@+2 {{gtl::import_c_macros: 'neg' is already a different macro without '!', so the macro GL_NEG cannot be imported as neg}}
// expected-note@* 1 {{in call to}}
consteval {
  gtl::import_c_macros(defs, [](std::string_view n, std::string_view) { return n == "GL_NEG"; }, [](std::string_view) { return "neg"; });
}
}

//--- gl.cppm
module;
#include <meta>
#include <string>
#include "c.h"
#include <gtl/macros>
export module gl;

constexpr auto gl_macros = std::meta::macro_definitions_of(std::meta::current_preprocessor_context());
namespace gl {
  consteval {
    gtl::import_c_macros(gl_macros,
                         [](std::string_view n, std::string_view) { return n.starts_with("GL_") || n == "STR"; },
                         [](std::string_view n) { return std::string(n.starts_with("GL_") ? n.substr(3) : n); },
                         {.exported = true});
  }
}
// expected-no-diagnostics

//--- use.cpp
import gl;
static_assert(gl::TRIANGLES == 0x0004);
static_assert(gl::VERSION_STRING[0] == '4');
static_assert(gl::STR(x)[0] == 'x');
static_assert(gl::STR!(x)[0] == 'x');
#ifdef GL_TRIANGLES
#error the header's macros are not imported
#endif
// expected-no-diagnostics

//--- cgl.cppm
// The names as in C, at global scope.
module;
#include <meta>
#include <string>
#include "c.h"
// Uses no name of its own: its result qualifies nothing, though glClear's
// uses glad_glClear.
#define glPass(x) (x)
#include <gtl/macros>
export module cgl;
// glClear expands to glad_glClear, which import_c_macros exports; glBegin is
// no macro.
export using ::glBegin;

constexpr auto cgl_macros = std::meta::macro_definitions_of(std::meta::current_preprocessor_context());
consteval {
  gtl::import_c_macros(cgl_macros,
                       [](std::string_view n, std::string_view) { return n.starts_with("GL_") || n.starts_with("gl"); },
                       {}, {.exported = true});
}
// expected-no-diagnostics

//--- c-style.cpp
// C code, compiled unchanged against the module.
import cgl;
void draw() {
  glClear(GL_COLOR_BUFFER_BIT);
  glBegin(GL_TRIANGLES);
}
// Each macro's result qualifies only the names its own expansion uses: a
// name from the use's arguments stays the user's.
int local() {
  int glad_glClear = 3;
  return glPass(glad_glClear);
}
// expected-no-diagnostics

//--- nsgl.cppm
// In a namespace: glClear(m) reads as ::gl::glad_glClear(m), declared there by
// export using.
module;
#include <meta>
#include <string>
#include "c.h"
#include <gtl/macros>
export module nsgl;

constexpr auto nsgl_macros = std::meta::macro_definitions_of(std::meta::current_preprocessor_context());
namespace gl {
consteval {
  gtl::import_c_macros(nsgl_macros, [](std::string_view n, std::string_view) { return n == "glClear" || n == "GLEW_VERSION_1_1"; },
                       {}, {.exported = true});
}
}
// expected-no-diagnostics

//--- ns-use.cpp
import nsgl;
void clear() { gl::glClear(0x4000); }
static_assert(sizeof(gl::GLEW_VERSION_1_1) == 1);
using namespace gl;
void clear2() { glClear(1); }
// expected-no-diagnostics
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify forms.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support --precompile -Xclang -verify gl.cppm -o gl.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -fmodule-file=gl=gl.pcm use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support --precompile -Xclang -verify cgl.cppm -o cgl.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -fmodule-file=cgl=cgl.pcm c-style.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support --precompile -Xclang -verify nsgl.cppm -o nsgl.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -fmodule-file=nsgl=nsgl.pcm ns-use.cpp
