// <gtl/native.h> is installed with the compiler: found with no -I.
// Mirrors the GCC fork's g++.dg/token-injection/gtl-native-h.C.
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Wall -Werror %s

#include <gtl/native.h>

static_assert (sizeof (tin_seq) == sizeof (uint32_t));
