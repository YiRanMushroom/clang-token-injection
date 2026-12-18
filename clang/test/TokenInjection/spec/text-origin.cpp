// recon/spec/behavior.md 1.3: tokenize with a std::meta::text_origin. The
// tokens' positions start at file:line:column and go on like #line; a
// diagnostic on them (error_at included) is reported there, with one note at
// the tokenize call; a reflection piece takes the position where it stands.
// A file that can be opened shows its own line; one that cannot shows the text.

// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -fno-color-diagnostics main.cpp 2>&1 | FileCheck %s --strict-whitespace

//--- schema.json
{
  "rows": [
    { "name": "id", "type": "intt" }
  ]
}

//--- main.cpp
#include <meta>
using namespace std::meta;
int x;

// The file exists: its own line and the caret.
consteval { queue_injection(tokenize(text_origin{"schema.json", 2}, "struct R {\n  intt id;\n};")); }
// CHECK:      schema.json:3:3: error: unknown type name 'intt'
// CHECK-NEXT: {{^}}    3 |     { "name": "id", "type": "intt" }{{$}}
// CHECK-NEXT: {{^}}      |   ^{{$}}
// CHECK-NEXT: main.cpp:6:29: note: in tokens made by tokenize here

// No such file: the text at that position, no include stack. The reflection
// piece stands at column 9, the text after it goes on from there.
consteval { queue_injection(tokenize(text_origin{"gen/rows.def", 20}, "int a = ", ^^x, " + y;")); }
// CHECK-NOT:  In file included
// CHECK:      gen/rows.def:20:12: error: use of undeclared identifier 'y'
// CHECK-NEXT: {{^}}   20 |          + y;{{$}}
// CHECK-NEXT: {{^}}      |            ^{{$}}
// CHECK-NEXT: main.cpp:14:29: note: in tokens made by tokenize here

// error_at on such tokens, a column on the first line.
consteval { error_at(tokenize(text_origin{"gen.txt", 7, 4}, "foo bar"), "bad thing"); }
// CHECK:      gen.txt:7:4: error: bad thing
// CHECK-NEXT: {{^}}    7 |    foo bar{{$}}
// CHECK-NEXT: {{^}}      |    ^{{$}}
// CHECK-NEXT: main.cpp:22:22: note: in tokens made by tokenize here

// Lines after a newline start at column 1; without an origin, nothing changes.
consteval { queue_injection(tokenize(text_origin{"gen.txt", 1, 30}, "int b =\n\n  1 +\n z;")); }
// CHECK:      gen.txt:4:2: error: use of undeclared identifier 'z'
// CHECK:      main.cpp:29:29: note: in tokens made by tokenize here
consteval { queue_injection(tokenize("int c = w;")); }
// CHECK:      main.cpp:32:1: error: use of undeclared identifier 'w'
// CHECK:      <tokenize>:1:9: note: expanded from here
// CHECK:      note: in token sequence injected here
// CHECK-NOT:  in tokens made by tokenize

// An error and its note both on such tokens: one note at the tokenize call,
// after the error (review O27).
consteval { queue_injection(tokenize(text_origin{"twice.def", 1}, "int r1 = 1;\nint r1 = 2;")); }
// CHECK:      twice.def:2:5: error: redefinition of 'r1'
// CHECK:      main.cpp:[[#]]:29: note: in tokens made by tokenize here
// CHECK:      twice.def:1:5: note: previous definition is here
// CHECK-NOT:  in tokens made by tokenize

// The tokens are those of the text: an origin changes no spelling or spacing.
static_assert(tokenize(text_origin{"f", 9, 9}, " a + ", ^^x, "b") == tokenize(" a + ", ^^x, "b"));
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fsyntax-only -fno-color-diagnostics main.cpp 2>&1 | FileCheck %s --strict-whitespace
