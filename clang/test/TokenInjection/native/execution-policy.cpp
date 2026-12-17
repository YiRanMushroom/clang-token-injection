// recon/spec/behavior.md 4.1, a module's own policy: a native module asks in
// its interface where its calls run (request_execution_policy, the function
// or the macro). Module a asks for isolated, b for in_process, c nothing; each
// native function returns the process id it runs in.
// - in-process: a runs in the helper, b and c in the compiler;
// - isolated: b's request is not granted (a warning), all three run in one
//   helper process;
// - isolated with -fnative-calls-override=permissive: b runs in the compiler.
// Two different requests in one module, also across its partitions, are an
// error; so is a request outside a module interface. A module without native
// code gets a warning (-Wnative-policy-unused).

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -Xclang -fgcpp-native-build --precompile a.cppm -o a-native.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fPIC -c a-native.pcm -o a-native.o
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators --precompile a.cppm -o a.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -Xclang -fgcpp-native-build --precompile b.cppm -o b-native.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fPIC -c b-native.pcm -o b-native.o
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators --precompile b.cppm -o b.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -Xclang -fgcpp-native-build --precompile c.cppm -o c-native.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fPIC -c c-native.pcm -o c-native.o
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators --precompile c.cppm -o c.pcm
// RUN: %clangxx %{cxx-stdlib} -shared a-native.o b-native.o c-native.o -o libabc%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fnative-calls=in-process \
// RUN:   -fmodule-file=a=a.pcm -fmodule-file=b=b.pcm -fmodule-file=c=c.pcm \
// RUN:   -fnative-module-file=a-native.pcm -fnative-module-file=b-native.pcm \
// RUN:   -fnative-module-file=c-native.pcm -fnative-macro-lib=./libabc%pluginext \
// RUN:   -fnative-cache-path=%t/cache -Werror -DMODE=0 -fsyntax-only main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fnative-calls=isolated \
// RUN:   -fmodule-file=a=a.pcm -fmodule-file=b=b.pcm -fmodule-file=c=c.pcm \
// RUN:   -fnative-module-file=a-native.pcm -fnative-module-file=b-native.pcm \
// RUN:   -fnative-module-file=c-native.pcm -fnative-macro-lib=./libabc%pluginext \
// RUN:   -fnative-cache-path=%t/cache -DMODE=1 -fsyntax-only main.cpp 2>&1 \
// RUN:   | FileCheck %s --check-prefix=WARN
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fnative-calls=isolated -fnative-calls-override=permissive \
// RUN:   -fmodule-file=a=a.pcm -fmodule-file=b=b.pcm -fmodule-file=c=c.pcm \
// RUN:   -fnative-module-file=a-native.pcm -fnative-module-file=b-native.pcm \
// RUN:   -fnative-module-file=c-native.pcm -fnative-macro-lib=./libabc%pluginext \
// RUN:   -fnative-cache-path=%t/cache -Werror -DMODE=2 -fsyntax-only main.cpp
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators --precompile k.cppm -o k.pcm 2>&1 | FileCheck %s --check-prefix=TWICE
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators --precompile p1.cppm -o q-p1.pcm
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators --precompile -fmodule-file=q:p1=q-p1.pcm q.cppm -o q.pcm 2>&1 \
// RUN:   | FileCheck %s --check-prefix=PART
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only out.cpp 2>&1 | FileCheck %s --check-prefix=OUT
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators --precompile u.cppm -o u.pcm 2>&1 | FileCheck %s --check-prefix=UNUSED

// WARN: main.cpp:9:15: warning: module 'b' asks that its native calls run in-process, which -fnative-calls=isolated grants only with -fnative-calls-override=permissive; they run in the helper process [-Wnative-policy-not-granted]
// WARN: 1 warning generated.
// TWICE: k.cppm:7:20: error: module 'k' asks for the execution policy 'isolated', and also for 'in_process'
// TWICE: k.cppm:5:20: note: 'isolated' asked for here
// TWICE: 1 error generated.
// PART: q.cppm:5:20: error: module 'q' asks for the execution policy 'isolated', and also for 'in_process'
// PART: p1.cppm:4:20: note: 'isolated' asked for here
// OUT: out.cpp:2:20: error: 'std::meta::native::request_execution_policy' is called outside a module interface unit
// UNUSED: u.cppm:4:20: warning: module 'u' has no native code: its request of an execution policy has no effect [-Wnative-policy-unused]

//--- a.cppm
native target module;
#include <meta>
#include "pid.h"
#include <gtl/native>
export target native module a;
using enum std::meta::native::execution_policy;
std::meta::native::request_execution_policy!(isolated);
namespace a {
@gtl::native_eval export int pid() { return current_pid(); }
}

//--- b.cppm
native target module;
#include <meta>
#include "pid.h"
#include <gtl/native>
export target native module b;
consteval {
  std::meta::native::request_execution_policy(
      std::meta::native::execution_policy::in_process);
}
namespace b {
@gtl::native_eval export int pid() { return current_pid(); }
}

//--- c.cppm
native target module;
#include <meta>
#include "pid.h"
#include <gtl/native>
export target native module c;
namespace c {
@gtl::native_eval export int pid() { return current_pid(); }
}

//--- pid.h
// The id of the process the native function runs in.
#ifdef _WIN32
#include <process.h>
inline int current_pid() { return _getpid(); }
#else
#include <unistd.h>
inline int current_pid() { return getpid(); }
#endif

//--- main.cpp
import a;
import b;
import c;
#if MODE == 0      // -fnative-calls=in-process: a asks for isolated
static_assert(a::pid() != c::pid());
static_assert(b::pid() == c::pid());
#elif MODE == 1    // isolated: b's request is not granted; one helper
static_assert(a::pid() == c::pid());
static_assert(b::pid() == c::pid());
#else              // isolated, permissive: b runs in the compiler
static_assert(a::pid() == c::pid());
static_assert(b::pid() != c::pid());
#endif
int main() {}

//--- k.cppm
native target module;
#include <meta>
export target native module k;
using enum std::meta::native::execution_policy;
std::meta::native::request_execution_policy!(isolated);
std::meta::native::request_execution_policy!(isolated);
std::meta::native::request_execution_policy!(in_process);

//--- p1.cppm
module;
#include <meta>
export module q:p1;
std::meta::native::request_execution_policy!(std::meta::native::execution_policy::isolated);

//--- q.cppm
native target module;
#include <meta>
export target native module q;
export import :p1;
std::meta::native::request_execution_policy!(std::meta::native::execution_policy::in_process);

//--- u.cppm
module;
#include <meta>
export module u;
std::meta::native::request_execution_policy!(std::meta::native::execution_policy::isolated);

//--- out.cpp
#include <meta>
std::meta::native::request_execution_policy!(std::meta::native::execution_policy::isolated);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -Xclang -fgcpp-native-build --precompile a.cppm -o a-native.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fPIC -c a-native.pcm -o a-native.o
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators --precompile a.cppm -o a.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -Xclang -fgcpp-native-build --precompile b.cppm -o b-native.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fPIC -c b-native.pcm -o b-native.o
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators --precompile b.cppm -o b.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -Xclang -fgcpp-native-build --precompile c.cppm -o c-native.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fPIC -c c-native.pcm -o c-native.o
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators --precompile c.cppm -o c.pcm
// RUN: %clangxx %{cxx-stdlib} -shared a-native.o b-native.o c-native.o -o libabc%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fnative-calls=in-process \
// RUN:   -fmodule-file=a=a.pcm -fmodule-file=b=b.pcm -fmodule-file=c=c.pcm \
// RUN:   -fnative-module-file=a-native.pcm -fnative-module-file=b-native.pcm \
// RUN:   -fnative-module-file=c-native.pcm -fnative-macro-lib=./libabc%pluginext \
// RUN:   -fnative-cache-path=%t/cache -Werror -DMODE=0 -fsyntax-only main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fnative-calls=isolated \
// RUN:   -fmodule-file=a=a.pcm -fmodule-file=b=b.pcm -fmodule-file=c=c.pcm \
// RUN:   -fnative-module-file=a-native.pcm -fnative-module-file=b-native.pcm \
// RUN:   -fnative-module-file=c-native.pcm -fnative-macro-lib=./libabc%pluginext \
// RUN:   -fnative-cache-path=%t/cache -DMODE=1 -fsyntax-only main.cpp 2>&1 \
// RUN:   | FileCheck %s --check-prefix=WARN
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fnative-calls=isolated -fnative-calls-override=permissive \
// RUN:   -fmodule-file=a=a.pcm -fmodule-file=b=b.pcm -fmodule-file=c=c.pcm \
// RUN:   -fnative-module-file=a-native.pcm -fnative-module-file=b-native.pcm \
// RUN:   -fnative-module-file=c-native.pcm -fnative-macro-lib=./libabc%pluginext \
// RUN:   -fnative-cache-path=%t/cache -Werror -DMODE=2 -fsyntax-only main.cpp
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators --precompile k.cppm -o k.pcm 2>&1 | FileCheck %s --check-prefix=TWICE
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators --precompile p1.cppm -o q-p1.pcm
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators --precompile -fmodule-file=q:p1=q-p1.pcm q.cppm -o q.pcm 2>&1 \
// RUN:   | FileCheck %s --check-prefix=PART
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only out.cpp 2>&1 | FileCheck %s --check-prefix=OUT
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators --precompile u.cppm -o u.pcm 2>&1 | FileCheck %s --check-prefix=UNUSED
