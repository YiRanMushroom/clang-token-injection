// recon/spec/behavior.md 4.5, example 6: @gtl::native_eval writes what a
// function needs in both versions. Importers get the target version, a
// consteval function whose calls run natively, native code of another module
// too; the module's own native units see the ordinary function.
// (main.cpp and gen.cppm import std.all themselves for the names of std they use.)

// REQUIRES: cxx-stdlib, plugins
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fmodule-file=std.all=std.all.pcm -fmodule-file=gtl.tokens=gtl.tokens.pcm -fmodule-file=gtl.native=gtl.native.pcm
// DEFINE: %{nat} = -fmodule-version=native -fnative-machine
// DEFINE: %{load} = -fnative-module-file=text.n.pcm -fnative-macro-lib=./libtext%pluginext -fnative-cache-path=%t/cache
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile %S/../../lib/Headers/gcpp/std.all.cppm -o std.all.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile %S/../../lib/Headers/gtl/modules/gtl.tokens.cppm -o gtl.tokens.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fmodule-file=gtl.tokens=gtl.tokens.pcm \
// RUN:   --precompile %S/../../lib/Headers/gtl/modules/gtl.native.cppm -o gtl.native.pcm
// The native side of text.
// RUN: %{cc} %{nat} -c text.cppm -o text.n.o -fmodule-output=text.n.pcm
// RUN: %clangxx %{cxx-stdlib} -fnative-machine -shared text.n.o -o libtext%pluginext
// The program.
// RUN: %{cc} --precompile text.cppm -o text.pcm
// RUN: %{cc} -fmodule-file=text=text.pcm %{load} -fsyntax-only -Xclang -verify main.cpp
// Native code of another module: text for the native machine.
// RUN: %{cc} -fnative-machine --precompile text.cppm -o text.fn.pcm
// RUN: %{cc} %{nat} -fmodule-file=text@for-native=text.fn.pcm %{load} -fsyntax-only -Xclang -verify gen.cppm
// A native unit of text itself.
// RUN: %{cc} %{nat} -fmodule-file=text@native=text.n.pcm -fsyntax-only -Xclang -verify text_impl.cpp

//--- banner.txt
hello
//--- t.txt
t
//--- text.cppm
// src/text.cppm
export native target module text;
import std.all;
import gtl.native;
@gtl::native_eval std::string read_upper(std::string path) {   // written once; exported by default
  std::ifstream in(path); std::string s(std::istreambuf_iterator<char>(in), {});
  for (char& c : s) c = std::toupper(c);
  return s;
}

//--- main.cpp
// src/main.cpp: the program
import std.all;
import text;
constexpr auto banner = std::define_static_string(read_upper("banner.txt"));   // runs natively
static_assert(std::string_view(banner) == "HELLO\n");
int main() { return read_upper("x").size(); }   // expected-error {{call to consteval function 'read_upper' is not a constant expression}} expected-note 0+ {{}}
// expected-note@*:* 0+ {{}}

//--- gen.cppm
// src/gen.cppm: native code of another module
export native module gen;
import std.all;
import text;                                     // the target version
std::string g() { return read_upper("x"); }     // expected-error {{call to consteval function 'read_upper' is not a constant expression}}
constexpr auto t = std::define_static_string(read_upper("t.txt"));   // OK: runs natively
static_assert(std::string_view(t) == "T\n");
// expected-note@*:* 0+ {{}}

//--- text_impl.cpp
// expected-no-diagnostics
// a native unit of text itself
native module text;
std::string h() { return read_upper("x"); }     // OK: the ordinary function of text's native version
