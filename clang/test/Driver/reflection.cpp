// The driver forwards -freflection to cc1 for C++ inputs; the last of
// -freflection / -fno-reflection wins.

// RUN: %clang -### -std=c++26 -freflection -c %s 2>&1 | FileCheck %s --check-prefix=ON
// RUN: %clang -### -std=c++26 -fno-reflection -freflection -c %s 2>&1 | FileCheck %s --check-prefix=ON
// ON-NOT: argument unused
// ON: "-cc1"
// ON-SAME: "-freflection"

// RUN: %clang -### -std=c++26 -c %s 2>&1 | FileCheck %s --check-prefix=OFF
// RUN: %clang -### -std=c++26 -freflection -fno-reflection -c %s 2>&1 | FileCheck %s --check-prefix=OFF
// OFF: "-cc1"
// OFF-NOT: "-freflection"

// Not forwarded for C inputs.
// RUN: %clang -### -x c -freflection -c %s 2>&1 | FileCheck %s --check-prefix=OFF

// Outside C++26, cc1 rejects the forwarded option.
// RUN: not %clang -fsyntax-only -std=c++23 -freflection %s 2>&1 | FileCheck %s --check-prefix=CXX23
// CXX23: error: option '-freflection' is only supported when compiling in C++26 mode
