// recon/spec/behavior.md 4.4: native code asks the compiler also when the
// compiler is embedded as a library in a program that is no clang
// executable (here a program of its own that loads libclang with
// RTLD_LOCAL and parses through it): the host table is then the one the
// library holding the compiler exports, found among the loaded modules, and
// the native code is built with the clang beside that library.

// REQUIRES: cxx-stdlib, cxx-stdlib-run, plugins
// UNSUPPORTED: system-windows
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile gen.cppm -o gen.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c gen.pcm -o gen.o
// RUN: %clangxx %{cxx-stdlib} -shared gen.o -o libgen%pluginext
// RUN: %clang -I%S/../../../include host.c -ldl -o host
// RUN: ./host %llvmshlibdir/libclang%pluginext main.cpp -resource-dir %clang-resource-dir %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection \
// RUN:   -fdecorators -fnative-calls=in-process -fnative-module-file=gen.pcm \
// RUN:   -fnative-macro-lib=./libgen%pluginext -fnative-cache-path=%t/cache \
// RUN:   | FileCheck %s
// CHECK: diagnostics: 0
// CHECK-NOT: error

//--- gen.cppm
module;
#include <meta>
#include <string>
export module gen;

consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}

export namespace gen {
@impl std::string name(std::meta::native::info t) {
  return "n:" + std::meta::native::identifier_of(t);
}
} // namespace gen

//--- main.cpp
#include <meta>
#include <string>

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}

namespace gen {
@nc consteval std::string name(std::meta::info);
} // namespace gen

struct Row {};
static_assert(gen::name(^^Row) == "n:Row");

//--- host.c
// Loads libclang as a plugin host does (ctypes, an editor): RTLD_LOCAL, so
// that its symbols are not in the global scope.
#include <clang-c/Index.h>
#include <dlfcn.h>
#include <stdio.h>
#define GET(F) __typeof__(&F) p_##F = (__typeof__(&F))dlsym(L, #F)
int main(int argc, char **argv) {
  void *L = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
  if (!L) {
    printf("error: %s\n", dlerror());
    return 1;
  }
  GET(clang_createIndex);
  GET(clang_parseTranslationUnit2);
  GET(clang_getNumDiagnostics);
  GET(clang_getDiagnostic);
  GET(clang_formatDiagnostic);
  GET(clang_defaultDiagnosticDisplayOptions);
  GET(clang_getCString);
  GET(clang_disposeString);
  CXIndex Idx = p_clang_createIndex(0, 0);
  CXTranslationUnit TU;
  enum CXErrorCode E = p_clang_parseTranslationUnit2(
      Idx, argv[2], (const char *const *)argv + 3, argc - 3, 0, 0,
      CXTranslationUnit_None, &TU);
  if (E != CXError_Success) {
    printf("error: parse failed (%d)\n", (int)E);
    return 1;
  }
  unsigned N = p_clang_getNumDiagnostics(TU);
  printf("diagnostics: %u\n", N);
  for (unsigned I = 0; I != N; ++I) {
    CXString S = p_clang_formatDiagnostic(
        p_clang_getDiagnostic(TU, I), p_clang_defaultDiagnosticDisplayOptions());
    printf("%s\n", p_clang_getCString(S));
    p_clang_disposeString(S);
  }
  return 0;
}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile gen.cppm -o gen.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c gen.pcm -o gen.o
// RUN: %clangxx %{cxx-stdlib} -shared gen.o -o libgen%pluginext
// RUN: %clang -I%S/../../../include host.c -ldl -o host
// RUN: ./host %llvmshlibdir/libclang%pluginext main.cpp -resource-dir %clang-resource-dir %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support \
// RUN:   -fdecorators -fnative-calls=in-process -fnative-module-file=gen.pcm \
// RUN:   -fnative-macro-lib=./libgen%pluginext -fnative-cache-path=%t/cache \
// RUN:   | FileCheck %s
