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
- `target_native_link_libraries`, `target_native_link_options`, `target_native_compile_options`,
  `target_native_compile_definitions` and `target_native_include_directories`
  (`PRIVATE|PUBLIC|INTERFACE`): usage requirements of the native build only;
- the target property `GCPP_NATIVE_TARGET` (from the variable of the same name): the target of
  native builds. When it is set, the native builds are made by a sub-build of the same project
  for that target (`<build>/gcpp/host-<target>`: the same compiler with
  `CMAKE_CXX_COMPILER_TARGET`, `GCPP_NATIVE_ONLY=ON`; more CMake arguments for it in the list
  `GCPP_NATIVE_CMAKE_ARGS`), which the main build builds first. With Ninja the main build
  runs the sub-build only when a file it depends on changed (a source, a header, a CMake file).

Every target that uses gcpp gets a native build, the target `<t>.gcpp-native` (a shared library;
an INTERFACE library for an INTERFACE target), made at the end of the configuration. It has the
target's sources and options; the scanner tells each of its compiles which native versions are
needed, and a unit nobody needs natively is compiled empty. It links what the `target_native_*`
commands name and the native builds of the targets `t` links; the target's other link libraries
are not native code. The compiles of `t` load it. So an INTERFACE library can configure the
native builds of everything that links it:

    cmake_minimum_required(VERSION 3.28)
    project(app CXX)
    find_package(gcpp REQUIRED)

    add_library(native_cfg INTERFACE)
    target_native_compile_definitions(native_cfg INTERFACE SQLITE_THREADSAFE=1)
    target_native_link_libraries(native_cfg INTERFACE SQLite::SQLite3)

    add_executable(app src/main.cpp)
    target_sources(app PRIVATE FILE_SET CXX_MODULES FILES src/sql.cppm src/sql_impl.cpp)
    target_link_libraries(app PRIVATE gcpp::gcpp native_cfg)

The package turns on `CMAKE_EXPORT_COMPILE_COMMANDS` (the scanner reads the commands of the whole
project to know which versions each unit is needed in) and uses CMake's gcc module-map format
(one compile may produce several versions of a unit). In `compile_commands.json` the native
builds' entries are those of `<t>.gcpp-native`; clangd takes a file's first entry, the target
version's.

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
