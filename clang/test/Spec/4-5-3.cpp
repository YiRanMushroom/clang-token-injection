// recon/spec/behavior.md 4.5, example 3: a module with both versions, each
// exporting what its side needs; a native implementation unit with a header
// that exists only on the machine that compiles; the program imports the
// target version and its @native_consteval function runs natively. There is
// no `native import`.
// (The std::meta names come from <meta> in the global module fragment:
// libstdc++'s module std does not export the ones this compiler adds.)

// REQUIRES: cxx-stdlib, plugins, std-module
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fmodule-file=std=std.pcm
// DEFINE: %{nat} = -fmodule-version=native -fnative-machine
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -Wno-reserved-module-identifier \
// RUN:   --precompile -x c++-module %{std-module} -o std.pcm
// The native side: both units of sql in the native version, one library.
// RUN: %{cc} %{nat} -I. -c sql.cppm -o sql.n.o -fmodule-output=sql.n.pcm
// RUN: %{cc} %{nat} -I. -c sql_impl.cpp -o sql_impl.n.o -fmodule-file=sql@native=sql.n.pcm
// RUN: %clangxx %{cxx-stdlib} -fnative-machine -shared sql.n.o sql_impl.n.o -o libsql%pluginext
// The program.
// RUN: %{cc} --precompile sql.cppm -o sql.pcm
// RUN: %{cc} -fsyntax-only sql_impl.cpp
// RUN: %{cc} -fmodule-file=sql=sql.pcm -fnative-module-file=sql.n.pcm -fnative-macro-lib=./libsql%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp

//--- sqlite3.h
// A stand-in for the header of a library that exists only on the machine
// that compiles.
inline const char *sqlite3_libversion() { return "3"; }

//--- sql.cppm
// src/sql.cppm: both versions; each exports what its side needs
native target module;
#include <meta>
export native target module sql;
import std;
@std::meta::wire export struct column { std::string name; std::string type; };
#ifdef __GCPP_NATIVE__
std::vector<column> read_columns(std::string path, std::string table);   // in sql_impl.cpp
@std::meta::native_consteval_implementation
export std::vector<column> columns_of(std::string path, std::string table) { return read_columns(path, table); }
#else
@std::meta::native_consteval export consteval std::vector<column> columns_of(std::string, std::string);
#endif

//--- sql_impl.cpp
// src/sql_impl.cpp: sqlite exists only on the machine that compiles
native module;
#include <sqlite3.h>
native module sql;
import std;
std::vector<column> read_columns(std::string path, std::string table) { /* sqlite3_open ... */
  if (path != "app.db" || table != "users" || sqlite3_libversion()[0] != '3')
    return {};
  return {{"id", "integer"}, {"name", "text"}};
}

//--- main.cpp
// src/main.cpp: the program
#include <meta>
using namespace std::meta;
import sql;                 // the target version; the build also builds sql's native version
consteval {
  for (auto& c : columns_of("app.db", "users"))   // runs natively (4.3)
    queue_injection(^^{ /* a member per column */ int \(id("col_", c.name)) = 0; });
}
int use = col_id + col_name;
native import sql;          // expected-error {{there is no 'native import': a module's native version is seen only by the compiler}}
