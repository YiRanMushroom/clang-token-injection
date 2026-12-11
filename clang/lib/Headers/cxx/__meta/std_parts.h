/*===---- __meta/std_parts.h - the library parts <meta> declares with ------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * The range concepts and accessors (ranges::input_range, range_value_t,
 * range_reference_t, contiguous_range, sized_range, ranges::data,
 * ranges::size) and iterator_traits with the iterator tags, from the
 * library's own internal headers where it has them: <ranges> and <iterator>
 * are about 45k lines more than <string> and <vector>, and <meta>'s
 * declarations need none of the rest. Other libraries get <ranges> and
 * <iterator>.
 */

#ifndef __CLANG_META_STD_PARTS_H
#define __CLANG_META_STD_PARTS_H

#include <version>

#if defined(__GLIBCXX__) && __has_include(<bits/ranges_base.h>) &&            \
    __has_include(<bits/stl_iterator_base_types.h>)
#include <bits/ranges_base.h>
#include <bits/stl_iterator_base_types.h>
#elif defined(_LIBCPP_VERSION) && __has_include(<__ranges/concepts.h>) &&      \
    __has_include(<__iterator/iterator_traits.h>)
#include <__iterator/iterator_traits.h>
#include <__ranges/access.h>
#include <__ranges/concepts.h>
#include <__ranges/data.h>
#include <__ranges/size.h>
#else
#include <iterator>
#include <ranges>
#endif

#endif // __CLANG_META_STD_PARTS_H
