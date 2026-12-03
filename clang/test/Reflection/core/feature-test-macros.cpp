// The language feature-test macros of C++26 reflection and its companions, with
// the values of the GCC implementation, and the __builtin_is_structural trait
// (libstdc++ defines __cpp_lib_is_structural and std::is_structural with it).
//
// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only -verify -DREFL %s
// RUN: %clang_cc1 -std=c++26 -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++23 -fexperimental-new-constant-interpreter -fsyntax-only -verify -DCXX23 %s
// expected-no-diagnostics

#ifdef REFL
static_assert(__cpp_impl_reflection == 202603L);
#elif defined(__cpp_impl_reflection)
#error "__cpp_impl_reflection without -freflection"
#endif

#ifndef CXX23
static_assert(__cpp_expansion_statements == 202506L);
static_assert(__cpp_constexpr_exceptions == 202411L);
#else
#if defined(__cpp_expansion_statements) || defined(__cpp_constexpr_exceptions)
#error "C++26 macros in C++23"
#endif
#endif

#if !__has_builtin(__builtin_is_structural)
#error "no __builtin_is_structural"
#endif

struct Structural { int a; const int *p; };
class NotStructural { int private_member; };
static_assert(__builtin_is_structural(int));
static_assert(__builtin_is_structural(int &));
static_assert(__builtin_is_structural(Structural));
static_assert(__builtin_is_structural(const Structural));
static_assert(!__builtin_is_structural(NotStructural));
static_assert(!__builtin_is_structural(void));
