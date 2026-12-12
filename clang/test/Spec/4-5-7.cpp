// recon/spec/behavior.md 4.5, example 7: @gtl::native_only and
// @gtl::target_only keep a declaration in one version only. A dropped
// declaration is as if it were not written, and its body is never parsed.

// REQUIRES: cxx-stdlib
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators
// DEFINE: %{nat} = -fmodule-version=native -fnative-machine
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %{cc} -fsyntax-only -Xclang -verify cppsyn.cppm
// RUN: %{cc} %{nat} -fsyntax-only -Xclang -verify cppsyn.cppm

//--- cppsyn.cppm
// expected-no-diagnostics
native target module;
#include <meta>
#include <gtl/native>
#include <string>
#include <string_view>
export native target module cppsyn;
namespace cppsyn {
export struct token_stream { std::size_t n; };
#ifdef __GCPP_NATIVE__
std::size_t native_length(std::string_view text) { return text.size(); }
#else
constexpr std::size_t target_length(std::meta::token_sequence s) { return s.size(); }
#endif
}
export namespace cppsyn {
@gtl::target_only consteval token_stream from(std::meta::token_sequence s) { return {target_length(s)}; }   // the program's version only
@gtl::native_only token_stream from_text(std::string_view text) { return {native_length(text)}; }    // the native version only
}
#ifdef __GCPP_NATIVE__
static_assert(std::meta::lookup(^^cppsyn, "from") == std::meta::info{});
static_assert(std::meta::lookup(^^cppsyn, "from_text") != std::meta::info{});
#else
static_assert(std::meta::lookup(^^cppsyn, "from") != std::meta::info{});
static_assert(cppsyn::from(^^{ a + b }).n == 3);
static_assert(std::meta::lookup(^^cppsyn, "from_text") == std::meta::info{});
#endif
