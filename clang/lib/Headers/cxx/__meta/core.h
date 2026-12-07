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

using info = decltype(^^int);

// Not defined; specialized per type whose values can be template arguments
// through it (recon/spec/behavior.md chapter 16; <__meta/structural.h>).
template <class _Tp> struct structural_interface;

} // namespace meta
} // namespace std

#endif // __CLANG_META_CORE_H
