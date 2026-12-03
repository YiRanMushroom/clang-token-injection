// RUN: %clang -### -std=c++26 -freflection -freflection-alias-mangling=abi-proposal -c %s 2>&1 | FileCheck %s
// RUN: %clang -### -std=c++26 -freflection -c %s 2>&1 | FileCheck %s --check-prefix=DEFAULT

// -freflection-alias-mangling= is forwarded to cc1; the default (gcc) is
// left implicit.

// CHECK: "-freflection-alias-mangling=abi-proposal"
// DEFAULT-NOT: -freflection-alias-mangling
