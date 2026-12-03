/*===---- __meta/predicates.h - <meta>: predicates on reflections ---===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 */

#ifndef __CLANG_META_PREDICATES_H
#define __CLANG_META_PREDICATES_H

#include <__meta/core.h>

namespace std {
namespace meta {

/// \return \c true if \p __r represents an entity whose underlying entity is a type; \c false otherwise.
consteval bool is_type(info __r) {
    return __builtin_meta_is_type(__r);
}

} // namespace meta
} // namespace std

#endif // __CLANG_META_PREDICATES_H
