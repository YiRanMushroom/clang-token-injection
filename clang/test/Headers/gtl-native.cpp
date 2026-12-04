// <gtl/native>, the C++ layer of the native interface, is a resource header:
// found with no -I, as are the old name and the C interface it builds on.
// RUN: %clang -fsyntax-only -std=c++17 -Wall -Wextra -pedantic -Werror %s
// RUN: %clang -fsyntax-only -std=c++17 -Wall -Wextra -pedantic -Werror -DOLD_NAME %s

#ifdef OLD_NAME
#include <token_injection_native.hpp>
#else
#include <gtl/native>
#endif

static_assert(sizeof(gtl::native::token_sequence) > 0, "");
static_assert(sizeof(tin_api) > 0, "");
