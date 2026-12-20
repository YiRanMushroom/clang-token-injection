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
- An MSVC DLL exports only what it declares.

## CMake: the gcpp package

The whole setup of a project is the package's toolchain file:

    cmake -G Ninja -S <src> -B <build> -DCMAKE_TOOLCHAIN_FILE=<package>/lib/cmake/gcpp/gcpp-toolchain.cmake

It makes the package's `clang`, `clang++` and `clang-scan-deps` the project's compilers (found from the
file's own location) and puts the package on `CMAKE_PREFIX_PATH`. It chooses no target: add
`-DCMAKE_CXX_COMPILER_TARGET=x86_64-pc-windows-msvc` for the Microsoft ABI, or a target and sysroot for a
cross build, as usual. Without it, set `CMAKE_CXX_COMPILER` to the package's `clang++` yourself.

CMake's `import std;` (`CXX_MODULE_STD`) works with the toolchain file on any CMake that has it; CMake 4.5 or
later is recommended. Before 4.5, CMake compiles the standard library's modules once, in a target of its own,
without the flags of the targets that import them, so the toolchain file then makes gcpp's language options
every target's (`-std=c++26 -freflection -ftoken-injection -fdecorators` in `CMAKE_CXX_FLAGS_INIT`,
`CMAKE_CXX_STANDARD` 26 and `CMAKE_CXX_EXTENSIONS` `OFF`; a `CMAKE_CXX_FLAGS` given on the command line
replaces `CMAKE_CXX_FLAGS_INIT`, so add them there too). Without the toolchain file, on CMake before 4.5, set
those yourself:

    -DCMAKE_CXX_FLAGS="-std=c++26 -freflection -ftoken-injection -fdecorators" -DCMAKE_CXX_STANDARD=26 -DCMAKE_CXX_EXTENSIONS=OFF

Native code can `import std;` with any of the three standard libraries, whether or not the program does: the build
compiles `std` for the native machine from the library's module sources (libc++'s or libstdc++'s module manifest,
or the `modules` directory of Visual Studio's MSVC tools for `x86_64-pc-windows-msvc`).

`find_package(gcpp REQUIRED)` finds `<package>/lib/cmake/gcpp` with the toolchain file, when the package's
`bin` directory is on the PATH, or with `-DCMAKE_PREFIX_PATH=<package>` (or
`-Dgcpp_DIR=<package>/lib/cmake/gcpp`). It provides:

- `gcpp::gcpp`, an interface target with `-std=c++26 -freflection -ftoken-injection
  -fdecorators`: link it to every target that uses the extensions;
- `gcpp::gtl`, the gtl headers as named modules: a target that links it can write
  `import gtl.syntax;` (`gtl.tokens`, `gtl.reflect`, `gtl.text`, `gtl.macros`, `gtl.syntax`, `gtl.native`, and
  `gtl` for all of them). As for `import std;`, the package ships their sources
  (`<package>/share/gtl/*.cppm`) and CMake compiles them in your build with your options. It links
  `gcpp::gcpp`;
- `gcpp::std_all`, the module `std.all`: a target that links it can write `import std.all;` and gets
  the whole standard library (the C functions too) and everything `<meta>` adds. Its source
  (`<package>/share/gcpp/std.all.cppm`) lists no names; it exports what the standard library of your
  build declares. It links `gcpp::gcpp`;
- `target_native_link_libraries`, `target_native_link_options`, `target_native_compile_options`,
  `target_native_compile_definitions` and `target_native_include_directories`
  (`PRIVATE|PUBLIC|INTERFACE`): usage requirements of the native code only;
- the target property `GCPP_NATIVE_TARGET` (from the variable of the same name): the target of
  native code (`-fnative-target=`);
- the cache variable `GCPP_EXPERIMENTAL_MACRO_SUPPORT` (`OFF` by default): `ON`, given on the command
  line (`-DGCPP_EXPERIMENTAL_MACRO_SUPPORT=ON`) or set before `find_package(gcpp)`, adds
  `-fexperimental-macro-support` (the permissive version of the language) to `gcpp::gcpp`, so every
  gcpp target, `gcpp::gtl`, `gcpp::std_all` and the native code get it. It is for the whole build: a
  module file built in one mode cannot be imported in the other, so there is no per-target setting;
- the cache variable `GCPP_PRINT_GENERATED` (`OFF` by default): `ON` makes every translation unit of a
  target that uses `gcpp::gcpp` write its generated view (what blocks, macros, decorators and `replace`
  produced, as C++ source; recon/spec/behavior.md 18.3) to
  `${CMAKE_BINARY_DIR}/gcpp/generated/<source path relative to the source directory>.gen.cpp`
  (`-fprint-generated=`; a `..` of a source outside the source directory is `__`). The package also
  writes `gcpp/generated/.clangd`, which turns clangd's diagnostics off there: the views are for
  reading, not compiled. The native compiles write no view.

A gcpp project is built with a Ninja generator (Ninja or Ninja Multi-Config): CMake builds C++
modules with Clang only there. Another generator is a configuration error.

The build uses the compiler's interface for build systems (recon/spec/behavior.md 4.6). Each
unit has up to three compiles: the target version for the program (the ordinary compile), the
native version for the native machine (`-fmodule-version=native -fnative-machine`) and the target
version for the native machine (`-fnative-machine`, when native code imports it). `import m;`
always gives the target version of `m`, compiled for the importer's machine; there is no
`native import`.

At the end of the configuration the package writes `<build>/gcpp/targets.json`, which describes
the project's targets (`<build>/gcpp/<config>/` in Ninja Multi-Config). The plan step,
`clang-scan-deps -format=gcpp-plan` on `compile_commands.json` and `targets.json`, writes
`plan.json`: which compiles are needed, the commands of the native side, the link of each native
library (`<build>/gcpp/native/lib<target>.native.so`) and what each target's compiles load. The
package's converter, `gcppNinja.cmake`, turns it into `native.ninja` and one response file per
target (`<build>/gcpp/load/<target>.rsp`). The custom target `gcpp-native` runs the nested Ninja
on every build (`-j<n>` with `-DGCPP_NATIVE_JOBS=<n>`); every target that uses gcpp compiles its C++ sources
with `@<build>/gcpp/load/<target>.rsp` and is built after it. The argument is an option of the
sources, not of the target, so that CMake (4.4 and later) does not compile a module interface
again for each target that imports it. Errors in native code appear in its
output as usual.

A target's native library holds its native versions and the units native code imports. It links
what the `target_native_*` commands name and the native libraries of the targets it links. The
native code of a target may call the `@native_consteval` functions of the targets it links in
constant evaluation: their native libraries are built first. A compile that calls native code
depends on the libraries it loads: a change in native code reruns it. An INTERFACE library can
configure the native code of everything that links it:

    cmake_minimum_required(VERSION 3.28)
    project(app CXX)
    find_package(gcpp REQUIRED)

    add_library(native_cfg INTERFACE)
    target_native_compile_definitions(native_cfg INTERFACE SQLITE_THREADSAFE=1)
    target_native_link_libraries(native_cfg INTERFACE SQLite::SQLite3)

    add_executable(app src/main.cpp)
    target_sources(app PRIVATE FILE_SET CXX_MODULES FILES src/sql.cppm src/sql_impl.cpp)
    target_link_libraries(app PRIVATE gcpp::gcpp native_cfg)

Modules of imported targets (`gcpp::gtl` among them) are precompiled for the native machine too,
when native code imports them.

Native code is compiled against the native machine's C++ runtime but runs inside the compiler.
When that runtime is not the one the compiler runs with (`--gcc-toolchain=` naming a newer GCC,
say), the compiles that load native code run with its directory first in the loader's search
path (`cmake -E env`, as the compiler launcher).

A cross build needs no second toolchain: the native-machine compiles drop the program's target,
sysroot and code-generation options and compile for this machine (or for `GCPP_NATIVE_TARGET`).
The project's targets named in the native link requirements are compiled again for the native
machine. Imported libraries named there must be built for the native machine.

Emscripten (WebAssembly) builds go through `emcmake`, with emsdk's clang replaced by the
package's: set `EM_LLVM_ROOT=<package>/bin`, and `EM_CACHE` to a directory of your own (such as
`<build>/emcache`, or one per user): emsdk's cache is not kept per compiler, so the system libraries
built with the package's clang would replace emsdk's own there, and the reverse. Then

    emcmake cmake -G Ninja -S <src> -B <build> -Dgcpp_DIR=<package>/lib/cmake/gcpp

The program is compiled by `em++`. The plan step and the native builds run the package's own
`clang-scan-deps` and `clang++` with the options `em++` adds (`em++ --cflags`), and native code is
compiled for this machine as in any cross build.

The package turns on `CMAKE_EXPORT_COMPILE_COMMANDS`: the plan step reads the program's ordinary
compiles there, and clangd uses them.

The compiler runs native calls in its own process (`-fnative-calls=in-process`, the default,
spec 4.1). `-fnative-calls=isolated` runs them in a separate process, `clang-native-helper` next
to the compiler, so native code that crashes ends that process, not the compiler; clangd uses
isolated by default (`--native-calls=` changes it). `-fnative-calls=none` runs none.

The compiler and clangd load a copy of each native library, made in the native cache
(`%LOCALAPPDATA%\gcpp-native\load` on Windows, `~/.cache/gcpp-native/load` elsewhere) and named
by the hash of its content: the build can rewrite the libraries while clangd runs, and a
rebuilt library is loaded as a new copy. The shared libraries a native library needs are found
by its run paths, on Windows in the directories the package passes (`-fnative-library-dir=`);
a library that does not load is named in the error with the library that needs it.

CMake 3.28 or later is needed (3.25 for the converter, when the runtime path is used). A
complete example is `clang/utils/token-injection/example` in the source tree.
