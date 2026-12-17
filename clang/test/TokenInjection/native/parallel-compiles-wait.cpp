// recon/spec/behavior.md 4.4: compiles that run at the same time and call the
// same native function share the cache. One builds the generated code; the
// others wait for it and take the result, or the failure it recorded, or
// build it themselves if it built nothing. A compile never fails because
// another holds the lock (FIX-NATIVE-LOCK-WAIT): once, a compile woken when
// the lock was released found it taken again by a third and failed with
// "is locked by another compiler".

// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile ct.cppm -o ct.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c ct.pcm -o ct.o
// RUN: %clangxx %{cxx-stdlib} -shared ct.o -o libct%pluginext

// Eight compiles at once, a cold cache: all succeed.
// RUN: %python par.py 8 %clang %{cxx-stdlib} -std=c++26 -freflection \
// RUN:   -ftoken-injection -fdecorators -fnative-calls=in-process \
// RUN:   -fnative-module-file=ct.pcm -fnative-macro-lib=./libct%pluginext \
// RUN:   -fnative-cache-path=%t/cache-ok -fsyntax-only main.cpp \
// RUN:   | FileCheck %s --check-prefix=OK
// OK-COUNT-8: compile: ok
// OK-NOT:     compile:

// Eight compiles at once whose generated code does not compile: each reports
// the native compiler's error, none a lock.
// RUN: %python par.py 8 %clang %{cxx-stdlib} -std=c++26 -freflection \
// RUN:   -ftoken-injection -fdecorators -fnative-calls=in-process \
// RUN:   -fnative-module-file=ct.pcm -fnative-macro-lib=./libct%pluginext \
// RUN:   -fnative-cache-path=%t/cache-bad -fsyntax-only \
// RUN:   -Xnative -include -Xnative no-such-header.h main.cpp \
// RUN:   | FileCheck %s --check-prefix=BAD
// BAD-COUNT-8: compile: native error
// BAD-NOT:     compile:

//--- par.py
import subprocess, sys
n = int(sys.argv[1])
procs = [subprocess.Popen(sys.argv[2:], stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True)
         for _ in range(n)]
for p in procs:
    out = p.communicate()[0]
    if "locked by another compiler" in out:
        print("compile: locked\n" + out)
    elif p.returncode == 0:
        print("compile: ok")
    elif "no-such-header.h" in out:
        print("compile: native error")
    else:
        print("compile: other\n" + out)

//--- ct.cppm
module;
#include <meta>
export module ct;
consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}
export namespace ct {
@impl int answer() { return 42; }
}

//--- main.cpp
#include <meta>
consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}
namespace ct { @nc consteval int answer(); }
static_assert(ct::answer() == 42);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile ct.cppm -o ct.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c ct.pcm -o ct.o
// RUN: %clangxx %{cxx-stdlib} -shared ct.o -o libct%pluginext
// RUN: %python par.py 8 %clang %{cxx-stdlib} -std=c++26 -freflection \
// RUN:   -ftoken-injection -fexperimental-macro-support -fdecorators -fnative-calls=in-process \
// RUN:   -fnative-module-file=ct.pcm -fnative-macro-lib=./libct%pluginext \
// RUN:   -fnative-cache-path=%t/cache-ok -fsyntax-only main.cpp \
// RUN:   | FileCheck %s --check-prefix=OK
// RUN: %python par.py 8 %clang %{cxx-stdlib} -std=c++26 -freflection \
// RUN:   -ftoken-injection -fexperimental-macro-support -fdecorators -fnative-calls=in-process \
// RUN:   -fnative-module-file=ct.pcm -fnative-macro-lib=./libct%pluginext \
// RUN:   -fnative-cache-path=%t/cache-bad -fsyntax-only \
// RUN:   -Xnative -include -Xnative no-such-header.h main.cpp \
// RUN:   | FileCheck %s --check-prefix=BAD
