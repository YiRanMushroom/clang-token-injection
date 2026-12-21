/*===---- __meta/core.h - <meta>: core definitions -------------------------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 */

#ifndef __CLANG_META_CORE_H
#define __CLANG_META_CORE_H

namespace std {
namespace meta {

/// The type of a reflection, the value of ^^x; the type itself is built in.
using info = decltype(^^int);

// Not defined; specialized per type whose values can be template arguments
// through it (<__meta/structural.h>).
template <class _Tp> struct structural_interface;

} // namespace meta
} // namespace std

#endif // __CLANG_META_CORE_H
