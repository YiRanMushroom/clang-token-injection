// <gtl/wire> is installed with the compiler: found with no -I.
// Mirrors the GCC fork's g++.dg/token-injection/gtl-wire.C.
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Wall -Werror %s

#include <meta>
#include <type_traits>
#include <gtl/wire>

static_assert (std::is_same_v<gtl::native::wire::info, std::meta::info>);
