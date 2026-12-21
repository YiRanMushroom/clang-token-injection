// An MSVC target uses the MSVC STL unless -stdlib= says otherwise: no libc++
// or libstdc++ manifest describes its modules, even when one is found on the
// search paths (the package's MinGW libc++, say).

// RUN: rm -rf %t && mkdir -p %t/lib
// RUN: touch %t/lib/libc++.a %t/lib/libc++.modules.json
// RUN: touch %t/lib/libstdc++.a %t/lib/libstdc++.modules.json
// RUN: %clang -print-library-module-manifest-path -B%t/lib \
// RUN:     --target=x86_64-pc-windows-msvc 2>&1 | FileCheck %s --check-prefix=STL
// RUN: %clang -print-library-module-manifest-path -B%t/lib -stdlib=libc++ \
// RUN:     --target=x86_64-pc-windows-msvc 2>&1 | FileCheck %s --check-prefix=LIBCXX

// STL: <NOT PRESENT>
// LIBCXX: {{.*}}lib{{/|\\}}libc++.modules.json
