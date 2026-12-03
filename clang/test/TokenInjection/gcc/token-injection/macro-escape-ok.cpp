// Converted from gcc/testsuite/g++.dg/token-injection/macro-escape-ok.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// A macro expansion may have unbalanced braces as long as it does not
// close the function, class or namespace definition in which the macro
// is called (user decision 2026-12-02).
#include <meta>
using seq = std::meta::token_sequence;
struct S { int v; };
consteval seq obrace(seq, seq) { return std::meta::tokenize("{"); }
consteval seq cbrace(seq, seq) { return std::meta::tokenize("}"); }
consteval seq cbrace_r(seq, seq) { return std::meta::tokenize("}"); }
consteval seq close_open(seq, seq) { return std::meta::tokenize("} void next_fn() {"); }
consteval seq whole_fn(seq, seq) { return std::meta::tokenize("int made() { return 1; }"); }
consteval seq fn_head(seq, seq) { return std::meta::tokenize("int headed() {"); }
consteval seq class_head(seq, seq) { return std::meta::tokenize("struct Made { int m;"); }
consteval seq ns_head(seq, seq) { return std::meta::tokenize("namespace made_ns { int in_ns = 1;"); }

// Unbalanced braces inside one function: one macro opens, a later one
// closes.
constexpr int ok1() { int r = 0; obrace!() int s = 2; r = s; cbrace!() return r; }
static_assert(ok1() == 2);
struct COk { int f() { obrace!() cbrace!() return 1; } };
template <class T> constexpr int ok2(T t) { int r = 0; obrace!() r = t.v; cbrace!() return r; }
static_assert(ok2(S{3}) == 3);

// A whole definition from one expansion.
whole_fn!()
// An expansion opens a definition and the source closes it.
fn_head!() return 2; }
class_head!() };
ns_head!() }

int main() { return made() + headed() + Made{1}.m + made_ns::in_ns - 5; }
