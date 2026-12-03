// Converted from gcc/testsuite/g++.dg/token-injection/clone-exit-logging-vector.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// P4380R1 §2.7 — M10 exit: LoggingVector<T> clones every named member function (template) of std::vector<int> with declaration_of and forwards with forwarding_call_for
// The paper's example over the real std::vector, except that the wrapper is
// the non-template class LoggingVectorInt over std::vector<int>: a consteval
// block that queues an injection inside a class template is M6 and `sorry`
// in this tree.
// Replaces the P3294R2-era draft (old m5/logging-vector.C), which wrapped a
// small local container and rebuilt each declaration by hand from
// parameters_of / return_type_of, with a local list_builder and copy_cvref,
// adjusting parameters of the wrapped type to the wrapper type.  P4380R1
// declares that approach unworkable for real declarations and clones them in
// the compiler instead; nothing adjusts parameter types any more (swap takes
// std::vector<int>&, as the source declaration says).

#include <cassert>
#include <concepts>
#include <meta>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

std::vector<std::string_view> calls;
void log_call(std::string_view name) { calls.push_back(name); }

class LoggingVectorInt {
  std::vector<int> impl;

public:
  LoggingVectorInt(std::vector<int> v) : impl(std::move(v)) {}

  consteval {
    for (std::meta::info m : members_of(^^std::vector<int>, std::meta::access_context::unprivileged())) {
      if (is_static_member(m)
          or is_special_member_function(m)
          or is_constructor(m)
          or is_constructor_template(m)
          or is_operator_function(m) or is_operator_function_template(m)
          or is_conversion_function(m) or is_conversion_function_template(m)
          or not has_identifier(m)
          or (not is_function(m) and not is_function_template(m))) {
        continue;
      }

      auto d = std::meta::declaration_of(m);
      auto call = std::meta::forwarding_call_for(d, ^^{ impl });
      // One injection per member; the tokens start with an access specifier,
      // then the cloned declaration as one token in declarator position.
      queue_injection(^^{
      public:
        \(d) {
          ::log_call(\(std::meta::str_lit(identifier_of(m))));
          return \(call);
        }
      });
    }
  }
};

auto main() -> int {
  LoggingVectorInt lv(std::vector<int>{1, 2, 3});

  // variadic member template; returns vector<int>::reference (int&)
  int& r = lv.emplace_back(4);
  assert(r == 4);
  static_assert(std::same_as<decltype(lv.emplace_back(5)), int&>);

  // mixed concrete + pack parameters: the const_iterator argument converts
  // in the inner call
  auto it = lv.emplace(lv.begin(), 0);
  assert(*it == 0);

  // a whole overload set through one forwarder
  lv.insert(lv.begin(), 7);

  // the constrained template, with a real range
  int more[] = {8, 9};
  lv.append_range(more);

  // the const overloads are their own clones: const begin() is const_iterator
  const LoggingVectorInt& clv = lv;
  static_assert(
      !std::is_same_v<decltype(lv.begin()), decltype(clv.begin())>);

  // plain members are cloned too
  assert(lv.size() == 8);
  assert(lv.front() == 7);
  assert(lv.back() == 9);
  lv.pop_back();

  assert(calls.size() >= 9);
  assert(calls[0] == "emplace_back");
  assert(calls[2] == "emplace");  // calls[1] is the begin() argument

  // A braced-init-list argument deduces against the clone's *real* parameter
  // type (initializer_list<int>) -- the per-name deducing-this forwarder
  // could not do this at all.
  lv.assign({5, 6});
  assert(calls.back() == "assign");
  assert(lv.size() == 2 && lv.front() == 5 && lv.back() == 6);
}

// TODO(api): members_of(^^std::vector<int>, unprivileged()) on libstdc++ also
// yields members inherited through using-declarations or implementation
// helpers only if they are public members of vector itself; the set of cloned
// functions therefore depends on the library, and the `calls` indices above
// are the paper's (libc++).
// TODO(api): cloning drops noexcept (§2.8), so the clones of size(), begin()
// etc. are not noexcept; nothing here depends on that.
