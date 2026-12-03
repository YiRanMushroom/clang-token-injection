// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter \
// RUN:   -x c++-header %t/pch.h -o %t/pch.h.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter \
// RUN:   -include-pch %t/pch.h.pch -fsyntax-only -Xclang -verify %t/use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter \
// RUN:   --precompile %t/M.cppm -o %t/M.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter \
// RUN:   -fmodule-file=M=%t/M.pcm -fsyntax-only -Xclang -verify %t/use-module.cpp

// Annotations (P3394) and data member descriptions with annotations (P3795)
// through a precompiled header and a named module: the underlying constants
// (kept as the result of the annotation's argument) and the annotations of
// data_member_spec values are serialized, so the reader neither loses nor
// recomputes them.

//--- decls.h
struct Tag { int v; };
struct [[=1, =Tag{2}]] S { [[=3]] int m; };
[[=4]] void f();
template <int N> struct [[=N, =N * 10]] T {};
inline T<5> t5; // instantiated in the writer
constexpr std::meta::info a_of_S0 = std::meta::annotations_of(^^S)[0];
constexpr std::meta::info dms = std::meta::data_member_spec(
    ^^int, {.name = "q", .annotations = {std::meta::reflect_constant(7)}});

//--- pch.h
#include <meta>
#include "decls.h"

//--- M.cppm
module;
#include <meta>
export module M;
export {
#include "decls.h"
}

//--- checks.h
using namespace std::meta;
static_assert(annotations_of(^^S).size() == 2);
static_assert(extract<int>(annotations_of(^^S)[0]) == 1);
static_assert(extract<Tag>(annotations_of(^^S)[1]).v == 2);
static_assert(type_of(annotations_of(^^S)[1]) == ^^const Tag);
static_assert(extract<int>(annotations_of(^^S::m)[0]) == 3);
static_assert(extract<int>(annotations_of(^^f)[0]) == 4);
static_assert(extract<int>(annotations_of(^^T<5>)[1]) == 50);
static_assert(extract<int>(annotations_of(^^T<6>)[1]) == 60); // in the reader
static_assert(a_of_S0 == annotations_of(^^S)[0]);
static_assert(extract<int>(a_of_S0) == 1);
static_assert(source_location_of(a_of_S0).line() == 2);

struct Agg;
consteval { define_aggregate(^^Agg, {dms}); }
static_assert(extract<int>(annotations_of(^^Agg::q)[0]) == 7);

//--- use.cpp
// expected-no-diagnostics
#include "checks.h"

//--- use-module.cpp
// expected-no-diagnostics
#include <meta>
import M;
#include "checks.h"
