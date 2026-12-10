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

Native code is the native version of the program's modules (`export native target module m;`,
`__GCPP_NATIVE__` inside it): it runs inside the compiler. The build compiles each version a
module needs, as the dependency scanner reports (recon/spec/behavior.md 4.5); run directly on
files, the compiler is given the native module files (`-fnative-module-file=`) and the native
libraries (`-fnative-macro-lib=`). Code built by other compilers is used from a native module:
declare it (`extern "C"`) and link it.

For the Microsoft ABI:

- Native code uses a DLL runtime, release (`/MD`) or debug (`/MDd`), as its module files are
  built; the libraries it uses must use the same one. The compiler generates an entry for each
  native function in a DLL of its own, which passes C++ objects to the native library: the two
  must share one C runtime heap. So the static runtime (`/MT`) is an error.
- An MSVC DLL exports only what it declares; the CMake package exports everything from the
  native libraries it builds (`WINDOWS_EXPORT_ALL_SYMBOLS`).

## CMake: the gcpp package

`find_package(gcpp REQUIRED)` finds `<package>/lib/cmake/gcpp` when the package's `bin`
directory is on the PATH, or with `-DCMAKE_PREFIX_PATH=<package>` (or
`-Dgcpp_DIR=<package>/lib/cmake/gcpp`). It provides:

- `gcpp::gcpp`, an interface target with `-std=c++26 -freflection -ftoken-injection
  -fdecorators`: link it to every target that uses the extensions;
- `gcpp::gtl`, the gtl headers as named modules: a target that links it can write
  `import gtl.syntax;` (`gtl.tokens`, `gtl.reflect`, `gtl.text`, `gtl.macros`, `gtl.syntax`, and
  `gtl` for all of them). As for `import std;`, the package ships their sources
  (`<package>/share/gtl/*.cppm`) and CMake compiles them in your build with your options. It links
  `gcpp::gcpp`;
- `target_native_link_libraries`, `target_native_link_options`, `target_native_compile_options`,
  `target_native_compile_definitions` and `target_native_include_directories`
  (`PRIVATE|PUBLIC|INTERFACE`): usage requirements of the native code only;
- the target property `GCPP_NATIVE_TARGET` (from the variable of the same name): the target of
  native code (`-fnative-target=`).

A gcpp project is built with a Ninja generator (Ninja or Ninja Multi-Config): CMake builds C++
modules with Clang only there. Another generator is a configuration error.

The build uses the compiler's interface for build systems (recon/spec/behavior.md 4.6). Each
unit has four compiles: the target version for the program (the ordinary compile), the native
version for the native machine (`-fmodule-version=native -fnative-machine`), the target version
for the native machine (`-fnative-machine`, when native code imports it) and the native version
for the program (`-fmodule-version=native`, when a program unit writes `native import`). One
plan step, `clang-scan-deps -format=gcpp-plan` on `compile_commands.json`, says which of them
are needed; the others are empty compiles (`-fgcpp-plan=`) that cost about as much as a scan.
A change in the plan reruns exactly the compiles whose plan entries changed.

For every target `t` that uses gcpp the package makes, at the end of the configuration:

- `t.gcpp-native`, the native library: a shared library with `t`'s sources compiled as the
  native version for the native machine. It links what the `target_native_*` commands name, the
  native libraries of the targets `t` links, and `t.gcpp-for-native`;
- `t.gcpp-for-native`, an object library: `t`'s sources for the native machine;
- `t.gcpp-native-for-program`, an object library: the native version for the program, linked
  into `t`.

`t`'s compiles load its native library and those of its dependencies, after they are built,
and use the native module files in `<build>/gcpp/native-modules`. A compile that calls native
code depends on the libraries it loads: a change in native code reruns it. An INTERFACE library
can configure the native code of everything that links it:

    cmake_minimum_required(VERSION 3.28)
    project(app CXX)
    find_package(gcpp REQUIRED)

    add_library(native_cfg INTERFACE)
    target_native_compile_definitions(native_cfg INTERFACE SQLITE_THREADSAFE=1)
    target_native_link_libraries(native_cfg INTERFACE SQLite::SQLite3)

    add_executable(app src/main.cpp)
    target_sources(app PRIVATE FILE_SET CXX_MODULES FILES src/sql.cppm src/sql_impl.cpp)
    target_link_libraries(app PRIVATE gcpp::gcpp native_cfg)

Modules of imported targets (`gcpp::gtl` among them) are compiled for the native machine too,
when native code imports them.

A cross build needs no second toolchain: the native-machine compiles drop the program's target,
sysroot and code-generation options and compile for this machine (or for `GCPP_NATIVE_TARGET`).
In a cross build the package links each native library with the compiler (`-fnative-machine
-shared`) instead of CMake's rules for the program's platform, and compiles again for the native
machine every target of the project named in the native link requirements. Imported libraries
named there must be built for the native machine.

The package turns on `CMAKE_EXPORT_COMPILE_COMMANDS`: the plan step reads the program's ordinary
compiles there, and clangd uses them.

Native calls run in a separate process, `clang-native-helper` next to the compiler
(`-fnative-calls=isolated`, the default, for the compiler and clangd alike): native code that
crashes ends that process, not the compiler. `-fnative-calls=in-process` runs them in the
compiler itself; `-fnative-calls=none` runs none.

The compiler and clangd load a copy of each native library, made in the native cache
(`%LOCALAPPDATA%\gtl-native\load` on Windows, `~/.cache/gtl-native/load` elsewhere) and named
by the hash of its content: the build can rewrite the libraries while clangd runs, and a
rebuilt library is loaded as a new copy. The shared libraries a native library needs are found
by its run paths, on Windows in the directories the package passes (`-fnative-library-dir=`);
a library that does not load is named in the error with the library that needs it.

CMake 3.28 or later is needed. A
complete example is `clang/utils/token-injection/example` in the source tree.
