# Windows build of the token-injection Clang

`build-win.sh` cross-compiles this Clang on Linux for Windows hosts (x86_64-w64-mingw32, UCRT).
The result is one zip that runs on Windows 10 or later with nothing else installed: clang, lld,
the mingw-w64 UCRT headers and import libraries, compiler-rt, libc++/libc++abi/libunwind, and
Clang's own `<meta>`.

## Prerequisites (Linux, x86_64)

- cmake (3.20 or later), ninja, python3, git, zip, curl, xz
- a native C++ compiler (clang or gcc) for the build's tablegens
- about 20 GB of disk

## One command

    clang/utils/token-injection/win/build-win.sh

By default (`RUNTIMES=llvm-mingw`) the script downloads the pinned llvm-mingw release
(`llvm-mingw-20261202-ucrt-ubuntu-22.04-x86_64`, sha256 checked). Its clang cross-compiles our
clang and lld, and its `x86_64-w64-mingw32` sysroot (mingw-w64 UCRT, libc++) and compiler-rt go
into the package next to our clang. On a machine without network access, give a local copy of
the release with `LLVM_MINGW_TARBALL=<path>`.

Output: `$W/clang-token-injection-<hash>-x86_64-w64-mingw32-ucrt.zip`. Logs are written to
`$W/logs/<step>.log`. Reruns are incremental.

Environment options: `W=<work dir>` (default `/opt/clang-ti/win`), `J=<jobs>` (default: ninja's),
`HOST_CC`/`HOST_CXX` or `NATIVE_CC`/`NATIVE_CXX` (the native compiler), `LLVM_MINGW_TARBALL`.

### Fallback: everything from source (`RUNTIMES=self`)

    RUNTIMES=self HOST_CLANG=/path/to/clang clang/utils/token-injection/win/build-win.sh

This builds the target side itself: mingw-w64 v14.0.0 (headers and CRT, UCRT by default; tarball
downloaded or given with `MINGW_TARBALL=<path>`, sha256 checked), compiler-rt builtins, libunwind,
libc++abi and libc++, and then our clang and lld. It needs the source tree's compiler-rt, libcxx,
libcxxabi, libunwind and runtimes directories, and a Clang 21 or later:
- either `HOST_CLANG=<path to clang>` (e.g. a build of this tree), plus `ld.lld`, `llvm-ar`,
  `llvm-ranlib`, `llvm-rc`, `llvm-dlltool`, `llvm-objcopy`, `llvm-strip` and `llvm-nm`, found next
  to that clang, on the PATH, or in an LLVM package such as Ubuntu's `lld-20`/`llvm-20` (their
  version does not matter),
- or, without `HOST_CLANG`, any host compiler (`HOST_CC`/`HOST_CXX`): the script first builds
  its own clang, lld and tools from this tree (stage 1, the slow part), because trunk libc++
  needs Clang 21 or later.

## The package

Unzip it anywhere and use `bin\clang.exe` / `bin\clang++.exe`. The default target is
x86_64-w64-mingw32 with compiler-rt, libunwind, libc++ and lld, so no flags are needed to
compile, link and run:

    clang++ -std=c++26 -freflection -ftoken-injection hello.cpp -o hello.exe

Programs linked against the shared libc++ need `libc++.dll` and `libunwind.dll` (in `bin\` and
`x86_64-w64-mingw32\bin\`). They are found when `bin\` is on the PATH; `-static` links them in.

`<meta>` is Clang's own header (`lib\clang\<version>\include\cxx`). It works on top of the
packaged libc++.

### The MSVC target

With Visual Studio (the MSVC tools and a Windows SDK) installed, the package also compiles for
the Microsoft ABI with the Microsoft STL: `clang++ --target=x86_64-pc-windows-msvc ...` or
`clang-cl ...`. Clang finds Visual Studio itself (or uses the environment of a Developer
Command Prompt); the Microsoft STL and the SDK are not part of the package. Linking uses
`lld-link` and the platform's runtime libraries (`bin\x86_64-pc-windows-msvc.cfg` and
`bin\clang-cl.cfg` select `--rtlib=platform`).

Native code (`@native_consteval_implementation`, `-fnative-module-file`) runs inside the
compiler, which is a mingw program. It is built for the target recorded in its native module
files (all of them must agree), unless `-fnative-compile-arg=--target=...` names one. A module
compiled with `--target=x86_64-pc-windows-msvc` therefore gives native code for the Microsoft
ABI with the Microsoft STL, in an MSVC DLL; a module compiled for mingw, mingw native code.
The program's own target does not matter.

For the Microsoft ABI:

- Native code uses a DLL runtime, release (`/MD`) or debug (`/MDd`, for example with a debug
  Qt), as its module files are built; the library must use the same one. The compiler generates
  an entry for each native function in a DLL of its own, which passes C++ objects to the
  library: the two must share one C runtime heap. So the static runtime (`/MT`) is an error, and
  so is a library whose runtime differs from the module files'.
- An MSVC DLL exports only what it declares: `lld-link` and `link` have no "export all".
  The DLL must export the native functions the program calls, with `__declspec(dllexport)` or a
  `.def` file, for example from `llvm-nm --defined-only --extern-only --format=just-symbols`
  filtered to the native functions' namespace (see `clang\test\TokenInjection\native\msvc-abi.cpp`).
- The library is linked with an MSVC import library (`.lib`).

### CMake: native code

The native code is a CMake project of its own. Inside it,
`find_package(TokenInjectionNative REQUIRED)` provides `native_library(t)`, which marks the
shared library `t` (modules in `FILE_SET CXX_MODULES`) as native code:

    # native/CMakeLists.txt
    cmake_minimum_required(VERSION 3.28)
    project(geo_native CXX)
    find_package(TokenInjectionNative REQUIRED)

    add_library(mathlib SHARED)
    target_sources(mathlib PUBLIC FILE_SET CXX_MODULES FILES mathlib.cppm)
    add_library(geo SHARED)
    target_sources(geo PUBLIC FILE_SET CXX_MODULES FILES geo.cppm)   # imports mathlib
    target_link_libraries(geo PRIVATE mathlib)
    native_library(geo)

How the native project is built (generator, compiler, target, toolchain file, flags) is said
only by its own `native/CMakePresets.json`, as for any CMake project. Native code may be built
for any target that runs on the machine that compiles: the default target of this package
(mingw), or the Microsoft ABI, to use MSVC-built libraries such as Qt's MSVC binaries:

    {
      "version": 6,
      "configurePresets": [
        { "name": "default", "generator": "Ninja",
          "cacheVariables": { "CMAKE_CXX_COMPILER": "clang++", "CMAKE_BUILD_TYPE": "Release" } },
        { "name": "msvc", "inherits": "default",
          "cacheVariables": { "CMAKE_CXX_COMPILER_TARGET": "x86_64-pc-windows-msvc" } }
      ]
    }

The program's project includes `lib\cmake\token-injection\NativeLibrary.cmake` from the
compiler's own directory. `add_native_project(name SOURCE_DIR dir [PRESET p])` configures the
native project as `cmake --preset p` in `dir` would (`p` is `default` if not given) and builds it
at every build; `target_native_libraries` compiles a target with a native library and the
libraries it uses:

    # CMakeLists.txt
    cmake_minimum_required(VERSION 3.28)
    project(app CXX)
    get_filename_component(TI_CLANG_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
    include(${TI_CLANG_BIN}/../lib/cmake/token-injection/NativeLibrary.cmake)

    add_native_project(native_code SOURCE_DIR native)            # or PRESET msvc
    add_executable(app main.cpp)
    target_compile_options(app PRIVATE -std=c++26 -freflection -ftoken-injection -fdecorators)
    target_native_libraries(app PRIVATE native_code::geo)

The program's own target is independent of the native project's. `add_native_project` passes
only the build directory, the install location and where `TokenInjectionNative` is; configured
by hand (`cmake --preset default` in `native/`), `find_package` finds it when the package's
`bin\` is on the PATH. The native project is installed into `<build>/native_code`: for each
native library `t`, its DLLs and module files and `t.rsp`, the
`-fnative-module-file=`/`-fnative-macro-lib=` options that `target_native_libraries` passes as
`@<build>/native_code/t.rsp` (clangd reads it from `compile_commands.json` too). A change in
the native project recompiles the targets that use it. For the Microsoft ABI, the shared
libraries export all their symbols (`WINDOWS_EXPORT_ALL_SYMBOLS`). A complete example is
`clang/utils/token-injection/example` in the source tree.

`clang\utils\token-injection\win\smoke-win.ps1` builds that example with the package and runs a small set of the lit tests (native calls included) (listed in
`smoke-tests.txt`), using an unpacked package:

    powershell -File smoke-win.ps1 -Prefix <unpacked package> -Tests <copy of clang\test>
