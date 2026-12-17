// recon/spec/behavior.md 4.1: a native call starts in the compiler's working
// directory, in both modes, and its changes to the working directory and to
// the dispositions of the signals the compiler relies on do not outlast it.
// Here a call changes directory and ignores SIGCHLD; after it, a native build
// (a new specialization) still runs, a later call starts in the compiler's
// directory, and the relative outputs (-o, -MF) are written.

// REQUIRES: cxx-stdlib, plugins
// UNSUPPORTED: system-windows
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -Xclang -fgcpp-native-build --precompile st.cppm -o st-native.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c st-native.pcm -o st-native.o
// RUN: %clangxx %{cxx-stdlib} -shared st-native.o -o libst%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile st.cppm -o st.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-calls=in-process -fmodule-file=st=st.pcm \
// RUN:   -fnative-module-file=st-native.pcm -fnative-macro-lib=./libst%pluginext \
// RUN:   -fnative-cache-path=%t/cache-in -c main.cpp -o main-in.o -MD -MF main-in.d
// RUN: ls main-in.o main-in.d
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-calls=isolated -fmodule-file=st=st.pcm \
// RUN:   -fnative-module-file=st-native.pcm -fnative-macro-lib=./libst%pluginext \
// RUN:   -fnative-cache-path=%t/cache-iso -c main.cpp -o main-iso.o -MD -MF main-iso.d
// RUN: ls main-iso.o main-iso.d

//--- st.cppm
native target module;
#include <meta>
#include <csignal>
#include <string>
#include <unistd.h>
#include <gtl/native>
export target native module st;

static std::string Start;
static std::string cwd() {
  char B[4096];
  return getcwd(B, sizeof B) ? B : "";
}

namespace st {
@gtl::native_eval export int leave() {
  Start = cwd();
  signal(SIGCHLD, SIG_IGN);
  return chdir("/") == 0;
}
@gtl::native_eval export int same_dir() { return cwd() == Start; }
@gtl::native_eval export template <class T> int size() { return sizeof(T); }
} // namespace st

//--- main.cpp
import st;
static_assert(st::leave() == 1);
// A specialization: a native build after the call.
static_assert(st::size<char[17]>() == 17);
static_assert(st::same_dir() == 1);
int main() {}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -Xclang -fgcpp-native-build --precompile st.cppm -o st-native.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c st-native.pcm -o st-native.o
// RUN: %clangxx %{cxx-stdlib} -shared st-native.o -o libst%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile st.cppm -o st.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-calls=in-process -fmodule-file=st=st.pcm \
// RUN:   -fnative-module-file=st-native.pcm -fnative-macro-lib=./libst%pluginext \
// RUN:   -fnative-cache-path=%t/cache-in -c main.cpp -o main-in.o -MD -MF main-in.d
// RUN: ls main-in.o main-in.d
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-calls=isolated -fmodule-file=st=st.pcm \
// RUN:   -fnative-module-file=st-native.pcm -fnative-macro-lib=./libst%pluginext \
// RUN:   -fnative-cache-path=%t/cache-iso -c main.cpp -o main-iso.o -MD -MF main-iso.d
// RUN: ls main-iso.o main-iso.d
