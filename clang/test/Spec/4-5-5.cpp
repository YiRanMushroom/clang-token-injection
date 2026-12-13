// recon/spec/behavior.md 4.5, example 5: @gtl::native_eval with
// export_from_target = false: the function is exported natively and not from
// the target version; the module's own public function calls it.

// REQUIRES: cxx-stdlib, plugins
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators
// DEFINE: %{nat} = -fmodule-version=native -fnative-machine
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %{cc} %{nat} -c fmt.cppm -o fmt.n.o -fmodule-output=fmt.n.pcm
// RUN: %clangxx %{cxx-stdlib} -fnative-machine -shared fmt.n.o -o libfmt%pluginext
// RUN: %{cc} --precompile fmt.cppm -o fmt.pcm
// RUN: %{cc} -fmodule-file=fmt=fmt.pcm -fnative-module-file=fmt.n.pcm -fnative-macro-lib=./libfmt%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp

//--- fmt.cppm
native target module;
#include <gtl/native>
#include <cstdio>
#include <string>
export native target module fmt;
@gtl::native_eval({.export_from_target = false})
std::string c_fmt_impl(std::string fmt, auto... args) {         // exported natively, not from the target version
  char buf[64];
  std::snprintf(buf, sizeof buf, fmt.c_str(), args...);
  return buf;
}
export template <class... Args>
constexpr std::string c_fmt(const char* fmt, const Args&... args) {  // the public API; calls c_fmt_impl
  return c_fmt_impl(std::string(fmt), args...);
}

//--- main.cpp
#include <string>
import fmt;
static_assert(c_fmt("%d+%d", 1, 2) == "1+2");
static_assert(c_fmt("%.1f", 2.5) == "2.5");
auto bad = c_fmt_impl("x");      // expected-error {{use of undeclared identifier 'c_fmt_impl'}}
