// Converted from gcc/testsuite/g++.dg/decorators/decorator-macro-attr-ctor.C by dg2lit.py
// REQUIRES: token-injection-run
// RUN: %clangxx -std=c++26 -freflection -ftoken-injection -fmetaclass %s -o %t
// RUN: %t
// [[gnu::constructor]] and [[gnu::destructor]] from a decorator macro: the
// function runs before main (after main).

#include <meta>
#include <cstdlib>

using namespace std::meta;
using seq = token_sequence;

consteval seq ctor(seq, info) { return ^^{ [[gnu::constructor]] }; }
consteval seq dtor(seq, info) { return ^^{ [[gnu::destructor]] }; }

int started;
@ctor void start() { started = 42; }
@ctor static void start2() { started += 1; }
@dtor void stop() { if (started != 43) std::abort(); }

int main() { if (started != 43) return 1; }
