/*===---- __meta/modules.h - <meta>: modules (token injection) -------------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * Modules (recon/spec/behavior.md 5.2-5.4): module reflections,
 * add_module_export and is_exported; is_native_module (4.5); on __builtin_ti_module and
 * __builtin_ti_module_query (clang/include/clang/Basic/
 * BuiltinsTokenInjection.td; evaluated in clang/lib/AST/Meta/MetaModules.cpp).
 */

#ifndef __CLANG_META_MODULES_H
#define __CLANG_META_MODULES_H

#include <__meta/core.h>
#include <__meta/tokens.h>

#if defined(__cpp_impl_token_injection)

namespace std {
namespace meta {

/// The module this translation unit belongs to; the null reflection outside
/// a module unit.
consteval info current_module() { return __builtin_ti_module(0); }

/// The module whose name the tokens __name spell (a.b, a.b:p), which this
/// translation unit imports.
consteval info __reflect_module(token_sequence __name) {
  return __builtin_ti_module(1, __name.__info());
}

/// reflect_module!(a.b): the reflection of the imported module a.b. A macro,
/// because a module name is not an expression.
consteval token_sequence __reflect_module_macro(token_sequence,
                                                token_sequence __args) {
  info __m = __reflect_module(__args);
  return ^^{ \(::std::meta::reflect_constant(__m)) };
}
consteval reflect_module!(...) = __reflect_module_macro;

/// Exports the entity __r of the current module interface, as if it had been
/// declared with export; for the reflection of an imported module, exports
/// the module as `export import` does. Throws outside a module interface
/// unit, and where export could not be written.
consteval void add_module_export(info __r) { (void)__builtin_ti_module(2, __r); }

/// Whether the entity __r reflects is exported. Throws for a namespace or
/// namespace alias and for what is not an entity.
consteval bool is_exported(info __r) {
  return __builtin_ti_module_query(0, __r) != 0;
}

/// Whether the native version of the module is being compiled
/// (recon/spec/behavior.md 4.5): true in the native build, where
/// __GCPP_NATIVE__ is defined.
consteval bool is_native_module() {
  return __builtin_ti_module_query(1) != 0;
}

} // namespace meta
} // namespace std

#endif // defined(__cpp_impl_token_injection)

#endif // __CLANG_META_MODULES_H
