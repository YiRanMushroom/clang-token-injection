# Generative C++ (gcpp)

This is Clang with the Generative C++ extensions: reflection, token injection, macros,
decorators and native compile-time code (the behavior is specified in `recon/spec/behavior.md`
of the project). The packages are:

- `gcpp-clang-win64-ucrt.zip`: runs on Windows 10 or later with nothing else installed;
- `gcpp-clang-linux-x86_64.tar.xz`: runs on x86_64 Linux.

Unpack either anywhere and use `bin/clang++` (`bin\clang++.exe`). The extensions are switched on
with options:

    clang++ -std=c++26 -freflection -ftoken-injection -fdecorators hello.cpp -o hello

`<meta>` is Clang's own header (`lib/clang/<version>/include/cxx`). It works on top of the
standard library of the target.

## Windows

The default target is x86_64-w64-mingw32 with compiler-rt, libunwind, libc++ and lld, all in the
package, so no further flags are needed to compile, link and run. Programs linked against the
shared libc++ need `libc++.dll` and `libunwind.dll` (in `bin\` and `x86_64-w64-mingw32\bin\`).
They are found when `bin\` is on the PATH; `-static` links them in.

### The MSVC target

With Visual Studio (the MSVC tools and a Windows SDK) installed, the package also compiles for
the Microsoft ABI with the Microsoft STL: `clang++ --target=x86_64-pc-windows-msvc ...` or
`clang-cl ...`. Clang finds Visual Studio itself (or uses the environment of a Developer
Command Prompt); the Microsoft STL and the SDK are not part of the package. Linking uses
`lld-link` and the platform's runtime libraries (`bin\x86_64-pc-windows-msvc.cfg` and
`bin\clang-cl.cfg` select `--rtlib=platform`).

## Linux

The default target is x86_64-linux-gnu. The standard library is the system's libstdc++ (from
the installed GCC), as for any Clang; `--gcc-toolchain=<dir>` chooses another GCC installation.

## Native code

Native code (`@native_consteval_implementation`, `-fnative-module-file`, `-fnative-macro-lib`)
runs inside the compiler. It is built for the target recorded in its native module files (all of
them must agree), unless `-fnative-compile-arg=--target=...` names one; it may be any target
that runs on the machine that compiles. On Windows, a module compiled with
`--target=x86_64-pc-windows-msvc` gives native code for the Microsoft ABI with the Microsoft STL,
in an MSVC DLL, which can use MSVC-built C++ libraries (Qt's MSVC binaries, say); a module
compiled for mingw, mingw native code. The program's own target does not matter.

For the Microsoft ABI:

- Native code uses a DLL runtime, release (`/MD`) or debug (`/MDd`, for example with a debug
  Qt), as its module files are built; the library must use the same one. The compiler generates
  an entry for each native function in a DLL of its own, which passes C++ objects to the
  library: the two must share one C runtime heap. So the static runtime (`/MT`) is an error, and
  so is a library whose runtime differs from the module files'.
- An MSVC DLL exports only what it declares: `lld-link` and `link` have no "export all".
  The DLL must export the native functions the program calls (the CMake support below does it
  with `WINDOWS_EXPORT_ALL_SYMBOLS`; by hand, `__declspec(dllexport)` or a `.def` file).
- The library is linked with an MSVC import library (`.lib`).

## CMake: the gcpp package

`find_package(gcpp REQUIRED)` finds `<package>/lib/cmake/gcpp` when the package's `bin`
directory is on the PATH, or with `-DCMAKE_PREFIX_PATH=<package>` (or
`-Dgcpp_DIR=<package>/lib/cmake/gcpp`). It provides:

- `gcpp::gcpp`, an interface target with `-std=c++26 -freflection -ftoken-injection
  -fdecorators`: link it to every target that uses the extensions;
- `add_native_project` and `target_native_libraries`, for the program's project;
- `native_library`, for a native project.

The native code is a CMake project of its own. Its native libraries are shared libraries whose
modules are given in `FILE_SET CXX_MODULES`; `native_library(t)` marks `t` as native code:

    # native/CMakeLists.txt
    cmake_minimum_required(VERSION 3.28)
    project(geo_native CXX)
    find_package(gcpp REQUIRED)

    add_library(mathlib SHARED)
    target_sources(mathlib PUBLIC FILE_SET CXX_MODULES FILES mathlib.cppm)
    add_library(geo SHARED)
    target_sources(geo PUBLIC FILE_SET CXX_MODULES FILES geo.cppm)   # imports mathlib
    target_link_libraries(geo PRIVATE mathlib)
    native_library(geo)

How the native project is built (generator, compiler, target, toolchain file, flags) is said
only by its own `native/CMakePresets.json`, as for any CMake project, for example:

    {
      "version": 6,
      "configurePresets": [
        { "name": "base", "hidden": true, "generator": "Ninja",
          "cacheVariables": { "CMAKE_CXX_COMPILER": "clang++", "CMAKE_BUILD_TYPE": "Release" } },
        { "name": "default", "inherits": "base",
          "cacheVariables": { "CMAKE_CXX_COMPILER_TARGET": "x86_64-pc-windows-msvc" } },
        { "name": "mingw", "inherits": "base" }
      ]
    }

The program's project builds it with `add_native_project(name SOURCE_DIR dir [PRESET p])`, which
configures `dir` as `cmake --preset p` there would (`p` is `default` if not given) and builds it
at every build; `target_native_libraries` compiles a target with a native library and the
libraries it uses:

    # CMakeLists.txt
    cmake_minimum_required(VERSION 3.28)
    project(app CXX)
    find_package(gcpp REQUIRED)

    add_native_project(native_code SOURCE_DIR native)            # or PRESET mingw
    add_executable(app main.cpp)
    target_link_libraries(app PRIVATE gcpp::gcpp)
    target_native_libraries(app PRIVATE native_code::geo)

The program's own target is independent of the native project's. `add_native_project` passes
only the build directory, the install location and `gcpp_DIR`. Configured by hand
(`cmake --preset default` in `native/`), the native project finds gcpp as above: the package's
`bin` on the PATH or `CMAKE_PREFIX_PATH=<package>`.

The native project is installed into `<build>/native_code`: for each native library `t`, its
shared libraries and module files and `t.rsp`, the `-fnative-module-file=`/`-fnative-macro-lib=`
options that `target_native_libraries` passes as `@<build>/native_code/t.rsp` (clangd reads it
from `compile_commands.json` too). A change in the native project recompiles the targets that
use it.

With `CMAKE_EXPORT_COMPILE_COMMANDS` on in the program, the native project's compile commands
(it is configured with `CMAKE_EXPORT_COMPILE_COMMANDS=ON` in its environment) are merged into
`<build>/compile_commands.json` after each native build: clangd then knows the native sources
too.

Native calls run in a separate process, `clang-native-helper` next to the compiler
(`-fnative-calls=isolated`, the default, for the compiler and clangd alike): native code that
crashes ends that process, not the compiler. `-fnative-calls=in-process` runs them in the
compiler itself; `-fnative-calls=none` runs none.

The compiler and clangd load a copy of each native library, made in the native cache
(`%LOCALAPPDATA%\gtl-native\load` on Windows, `~/.cache/gtl-native/load` elsewhere) and named
by the hash of its content: the build can rewrite the libraries while clangd runs, and a
rebuilt library is loaded as a new copy. clangd watches the native libraries and module files
of the open files that ran native code and checks those files again when one changes, as it
does when a header changes.

CMake 3.28 or later is needed. A complete example is
`clang/utils/token-injection/example` in the source tree (its `native/CMakePresets.json` also has
a preset for Linux).
