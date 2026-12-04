// Converted from gcc/testsuite/g++.dg/token-injection/add-base-on-derived.C by dg2lit.py
// XFAIL: *
// clang: needs at_runtime (T4-RUNTIME).
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// add_base and decorators: the on_derived metafunctions of an added base (and of its bases) run for the class as for a written base; add_base works from an on_class_completing metafunction (the class is still open) and from an on_derived metafunction, whose added bases then run their own on_derived metafunctions; bases_of sees the bases added so far

#include <meta>
#include <string>
#include <vector>

using namespace std::meta;

std::vector<std::string> &registry() {
  static std::vector<std::string> r;
  return r;
}

consteval decorator_result reg(info d) {
  at_runtime(^^{ registry().push_back(\(str_lit("1:" + std::string(display_string_of(d))))); });
  return keep();
}
consteval decorator_result root(info) { return on_derived(^^reg); }
@root struct Base { virtual ~Base() = default; };
struct Mid : Base { };

// From a consteval block in the body, directly and through Mid.
struct ViaBlock { consteval { add_base(^^ViaBlock, ^^Base); } };
struct ViaMid { consteval { add_base(^^ViaMid, ^^Mid); } };

// From an on_class_completing metafunction of a member's decorator.
consteval decorator_result add_now(info cls) {
  if (!bases_of(cls, access_context::unchecked()).empty())
    throw "no base yet";
  add_base(cls, ^^Base);
  if (bases_of(cls, access_context::unchecked()).size() != 1)
    throw "one base";
  return keep();
}
consteval decorator_result mark(info) { return on_class_completing(^^add_now); }
struct ViaHook { @mark void f() { } };
static_assert(std::is_base_of_v<Base, ViaHook>);

// From an on_derived metafunction: Other's own on_derived runs as well.
consteval decorator_result reg2(info d) {
  at_runtime(^^{ registry().push_back(\(str_lit("2:" + std::string(display_string_of(d))))); });
  return keep();
}
consteval decorator_result root2(info) { return on_derived(^^reg2); }
@root2 struct Other { int o = 4; };
consteval decorator_result chain(info d) {
  add_base(d, ^^Other);
  return keep();
}
consteval decorator_result chain_root(info) { return on_derived(^^chain); }
@chain_root struct Start { };
struct Chained : Start { int get() { return o; } };
static_assert(std::is_base_of_v<Other, Chained>);

bool has(const char *s) {
  for (auto &e : registry())
    if (e == s)
      return true;
  return false;
}

int main() {
  if (!has("1:Mid") || !has("1:ViaBlock") || !has("1:ViaMid") || !has("1:ViaHook")
      || !has("2:Chained") || registry().size() != 5)
    {
      for (auto &s : registry())
	__builtin_printf("%s\n", s.c_str());
      __builtin_abort();
    }
  Chained c;
  if (c.get() != 4)
    __builtin_abort();
}
