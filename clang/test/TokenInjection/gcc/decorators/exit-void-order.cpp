// Converted from gcc/testsuite/g++.dg/decorators/exit-void-order.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -fdecorator-eager-instantiation %s -o %t
// RUN: %t | FileCheck %s
// X2 decorators round 2 exit — decorators that add members and on_finalize together: add_members takes effect at once, on_finalize runs on the complete class whatever the order of the decorators; on a class template it runs once per specialization; on a function it registers the function in a table (the version whose decorator renames the data members is exit-void-order-needs-remove.C)

#include <meta>
#include <string>
#include <cstdio>
#include <cstring>

// Adds a member `name_` and a getter for each data member of the open
// class.
consteval std::meta::decorator_result value(std::meta::info cls) {
  std::meta::token_sequence body = ^^{ };
  for (auto m : nonstatic_data_members_of(cls, std::meta::access_context::unchecked())) {
    auto member = std::meta::id(identifier_of(m), "_");
    auto getter = std::meta::id("get_", identifier_of(m));
    body += ^^{ \(type_of(m)) \(member) = 0; constexpr \(type_of(m)) \(getter)() const { return \(member); } };
  }
  return std::meta::add_members(body);
}

// on_finalize: records the data member names of the class it is given.
template <class T> constexpr const char* members = "";
consteval void describe_fin(std::meta::info cls) {
  std::string names;
  for (auto m : nonstatic_data_members_of(cls, std::meta::access_context::unchecked()))
    names += std::string(names.empty() ? "" : " ") + std::string(identifier_of(m));
  std::meta::queue_injection(^^{
    template <> constexpr const char* members<\(cls)> = \(std::meta::str_lit(names));
  });
}
consteval std::meta::decorator_result describe(std::meta::info) { return std::meta::on_finalize(^^describe_fin); }

@describe @value struct P { int x; int y; };          // describe sees what value added
@value @describe struct Q { int a; };                 // describe also sees what value added

// A class template: once per specialization, after it is complete.
template <class T>
@describe struct Box { T v; T w; };

// A function: a registration entry at global scope.
struct fn_entry {
  const char* name;
  int (*fn)();
  fn_entry* next;
  static inline fn_entry* head = nullptr;
  fn_entry(const char* n, int (*f)()) : name(n), fn(f), next(head) { head = this; }
};
consteval void reg_fin(std::meta::info f) {
  std::meta::queue_injection(^^{
    inline fn_entry \(std::meta::id("entry_", identifier_of(f))){
      \(std::meta::str_lit(identifier_of(f))), &\(f)};
  });
}
consteval std::meta::decorator_result reg(std::meta::info) { return std::meta::on_finalize(^^reg_fin); }
@reg int hello() { return 1; }
namespace tools { @reg int world() { return 2; } }

int main() {
  std::printf("P: %s; Q: %s\n", members<P>, members<Q>);
  if (std::strcmp(members<P>, "x y x_ y_") or std::strcmp(members<Q>, "a a_")) __builtin_abort();
  Box<int> bi{1, 2};
  Box<double> bd{1.5, 2.5};
  if (std::strcmp(members<Box<int>>, "v w") or std::strcmp(members<Box<double>>, "v w")) __builtin_abort();
  // Naming Box<char> as a template argument completes it first, so its
  // decorator has injected members<Box<char>> (instantiation order for
  // void decorators).
  if (std::strcmp(members<Box<char>>, "v w")) __builtin_abort();
  int sum = 0;
  for (fn_entry* e = fn_entry::head; e; e = e->next) {
    std::printf("%s -> %d\n", e->name, e->fn());
    sum += e->fn();
  }
  if (sum != 3 or bi.v + bd.w != 3.5) __builtin_abort();
}
// dg2lit: dg-output, see the CHECK lines at the end

// dg-output of the original test:
// CHECK: P: x y x_ y_; Q: a a_
