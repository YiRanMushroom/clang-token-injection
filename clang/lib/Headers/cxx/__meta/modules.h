/*===---- __meta/modules.h - <meta>: modules (token injection) -------------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * Modules (recon/spec/behavior.md 5.2-5.4): module reflections,
 * add_module_export and is_exported, on __builtin_ti_module and
 * __builtin_ti_module_query (clang/include/clang/Basic/
 * BuiltinsTokenInjection.td; evaluated in clang/lib/AST/Meta/MetaModules.cpp).
 */

#ifndef __CLANG_META_MODULES_H
#define __CLANG_META_MODULES_H

#include <__meta/core.h>

#if defined(__cpp_impl_token_injection)

namespace std {
namespace meta {

/// The module this translation unit belongs to; the null reflection outside
/// a module unit.
consteval info current_module() { return __builtin_ti_module(0); }

/// The module named __name[0, __n) (a.b, a.b:p), which this translation unit
/// imports: what reflect_module!(a.b) expands to.
consteval info __reflect_module(const char *__name, decltype(sizeof 0) __n) {
  return __builtin_ti_module(1, __name, __n);
}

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

} // namespace meta
} // namespace std

#endif // defined(__cpp_impl_token_injection)

#endif // __CLANG_META_MODULES_H
