// A class template with a preferred_name attribute, in a PCH and in the
// global module fragment of an imported module (clangd: a preamble and the
// modules the file imports). The specialization the typedef names is one
// type whichever file it is first loaded from: the PCH reads the attribute
// once the template is merged.
//
// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang_cc1 -std=c++20 -emit-module-interface %t/m.cppm -o %t/m.pcm
// RUN: %clang_cc1 -std=c++20 -x c++-header -emit-pch %t/h.h -o %t/h.pch
// RUN: %clang_cc1 -std=c++20 -include-pch %t/h.pch -fmodule-file=m=%t/m.pcm \
// RUN:   -fsyntax-only -verify %t/use.cpp

//--- h.h
#pragma once
namespace s {
template <class C> struct bsv;
using sv = bsv<char>;
template <class C> struct __attribute__((__preferred_name__(sv))) bsv {
  const C *p;
  unsigned long n;
  constexpr unsigned long size() const { return n; }
};
namespace inner {
using text = sv;
consteval text f() { return {"a", 1}; }
}
}

//--- m.cppm
module;
#include "h.h"
export module m;
export int one() { return 1; }

//--- use.cpp
import m;
static_assert(s::inner::f().size() == 1);
s::sv v;
int i = v; // expected-error {{no viable conversion from 's::sv' (aka 'bsv<char>') to 'int'}}
