// recon/spec/behavior.md 4.4, example 5: error_in_file reports an error
// located in a file read at compile time; the evaluation goes on.

// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only main.cpp 2>&1 | FileCheck main.cpp

//--- schema.db
table users
  id integer
  name string
table orders
  id integer
  user integer
  note   strng
//--- main.cpp
#include <meta>
#include <string>
#include <vector>
namespace schema {
struct error { std::string file; int line, column; std::string text; };
struct model { std::vector<error> errors; };
consteval model load(std::string file) {
  return {{{file, 7, 10, "unknown type 'strng'"}, {file, 3, 3, "second"}}};
}
}
consteval {
  auto m = schema::load("schema.db");
  for (auto& e : m.errors)
    std::meta::error_in_file(e.file, e.line, e.column, e.text);   // schema.db:7:10: error: unknown type 'strng'
}
// CHECK: schema.db:7:10: error: unknown type 'strng'
// CHECK: schema.db:3:3: error: second
// CHECK: 2 errors generated.
