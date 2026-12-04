// <gtl/native> is installed with the compiler: found with no -I.
// Mirrors the GCC fork's g++.dg/token-injection/gtl-native.C.
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Wall -Werror %s
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Wall -Werror %s -DOLD_NAME
// With -DOLD_NAME through the old name, a forwarding header.

#ifdef OLD_NAME
#include <token_injection_native.hpp>
#else
#include <gtl/native>
#endif

gtl::native::token_sequence *p = nullptr;
