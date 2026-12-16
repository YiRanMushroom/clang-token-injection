// RUN: rm -rf %t && split-file %s %t
// RUN: %clang_cc1 -triple i686-w64-mingw32 -std=c++26 -freflection -fsyntax-only -verify %t/main.cpp
// RUN: %clang_cc1 -triple x86_64-w64-mingw32 -std=c++26 -freflection -fsyntax-only -verify %t/main.cpp
// RUN: %clang_cc1 -triple x86_64-linux-gnu -std=c++26 -freflection -fsyntax-only -verify %t/main.cpp
// RUN: %clang_cc1 -triple aarch64-linux-gnu -std=c++26 -freflection -fsyntax-only -verify %t/main.cpp
// RUN: %clang_cc1 -triple i686-w64-mingw32 -std=c++26 -freflection -emit-module-interface %t/cc.cppm -o %t/cc.pcm
// RUN: %clang_cc1 -triple i686-w64-mingw32 -std=c++26 -freflection -fsyntax-only -verify -fmodule-file=cc=%t/cc.pcm %t/use.cpp
//
// FIX-DISPLAY-CALLCONV: display_string_of prints a function type's calling
// convention where it parses back as a type-id: at the start of the
// declarator, as its keyword where there is one, else as the attribute
// ("void (__stdcall *)(int)"), not as an attribute after the parameters.
// Each expected string, written as a type, is the same type. Diagnostics keep
// clang's spelling. The types also come from a module (i686 mingw).

//--- helpers.h
consteval bool eq(const char *a, const char *b) {
  while (*a && *a == *b)
    ++a, ++b;
  return *a == *b;
}
consteval bool display_is(decltype(^^int) r, const char *s) {
  return eq(__builtin_meta_display_string_of(__builtin_meta_dealias(r)), s);
}
#define SHOWS(T, S) static_assert(display_is(^^T, #S) && __is_same(T, S));
//--- main.cpp
#include "helpers.h"
#if defined(__i386__)
typedef void (__stdcall *PS)(int);              // written: an attributed type
typedef void (__attribute__((fastcall)) *PF)(int);
struct C { void n(int); };
using PT = void (__thiscall C::*)(int);
using PV = void (__vectorcall &)(int);
using PR = void (__regcall &&)(int);
using FS = void __stdcall(int);
using NE = void (__stdcall *(__fastcall *)(int))(long);
using AR = void (__stdcall *[2])(int);
using CP = void (__stdcall *const)(int);
void __stdcall f(int);
// Types with no attribute written: from a template argument and type_of.
template <class T> constexpr auto canon = __builtin_meta_dealias(^^T);
SHOWS(PS, void (__stdcall *)(int))
SHOWS(PF, void (__fastcall *)(int))
SHOWS(PT, void (__thiscall C::*)(int))
SHOWS(PV, void (__vectorcall &)(int))
SHOWS(PR, void (__regcall &&)(int))
SHOWS(FS, void __stdcall (int))
SHOWS(NE, void (__stdcall *(__fastcall *)(int))(long))
SHOWS(AR, void (__stdcall *[2])(int))
SHOWS(CP, void (__stdcall *const)(int))
static_assert(display_is(canon<decltype(&f)>, "void (__stdcall *)(int)") &&
              __is_same(decltype(&f), void (__stdcall *)(int)));
static_assert(display_is(canon<decltype(&C::n)>, "void (__thiscall C::*)(int)") &&
              __is_same(decltype(&C::n), void (__thiscall C::*)(int)));
static_assert(display_is(__builtin_meta_type_of(^^f), "void __stdcall (int)"));
static_assert(display_is(__builtin_meta_type_of(^^C::n), "void __thiscall (int)"));
// expected-error@+1 {{cannot initialize a variable of type 'PS' (aka 'void (*)(int) __attribute__((stdcall))') with an rvalue of type 'int'}}
PS ps = 1;
#elif defined(__x86_64__) && defined(_WIN32)
typedef void (__stdcall *PS)(int);              // ignored on x86-64: the C convention
using SV = void (__attribute__((sysv_abi)) *)(int);
using VC = void (__vectorcall *)(int);
SHOWS(PS, void (*)(int))
SHOWS(SV, void (__attribute__((sysv_abi)) *)(int))
SHOWS(VC, void (__vectorcall *)(int))
// expected-no-diagnostics
#elif defined(__x86_64__)
using MA = void (__attribute__((ms_abi)) *)(int);
using RC = void (__regcall *)(int);
using PM = void (__attribute__((preserve_most)) *)(int);
SHOWS(MA, void (__attribute__((ms_abi)) *)(int))
SHOWS(RC, void (__regcall *)(int))
SHOWS(PM, void (__attribute__((preserve_most)) *)(int))
// expected-no-diagnostics
#elif defined(__aarch64__)
using AV = void (__attribute__((aarch64_vector_pcs)) *)(int);
SHOWS(AV, void (__attribute__((aarch64_vector_pcs)) *)(int))
// expected-no-diagnostics
#endif
//--- cc.cppm
// The types in a module interface, displayed in an importer.
export module cc;
export typedef void (__stdcall *PS)(int);
export struct C { void n(int); };
export using NE = void (__stdcall *(__fastcall *)(int))(long);
//--- use.cpp
#include "helpers.h"
import cc;
SHOWS(PS, void (__stdcall *)(int))
SHOWS(NE, void (__stdcall *(__fastcall *)(int))(long))
template <class T> constexpr auto canon = __builtin_meta_dealias(^^T);
static_assert(display_is(canon<decltype(&C::n)>, "void (__thiscall C::*)(int)"));
// expected-no-diagnostics
