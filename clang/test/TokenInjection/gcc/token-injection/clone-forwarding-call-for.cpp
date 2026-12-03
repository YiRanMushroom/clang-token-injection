// Converted from gcc/testsuite/g++.dg/token-injection/clone-forwarding-call-for.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// P4380R1 §2.7 — forwarding_call_for(d, receiver): the complete call of the cloned member on a receiver, with cv/ref cast and explicit template arguments
// §4.1: -> token_sequence, `(receiver).name<T0...>(args...)`, receiver cast to
// the member's cv/ref-qualifiers; third parameter argument_list_options.

#include <initializer_list>
#include <meta>
#include <string>
#include <type_traits>
#include <utility>

struct Inner {
  int n = 0;

  int get() const { return n; }
  int& get() { return n; }                       // overloaded on const
  int which() & { return 1; }
  int which() && { return 2; }                   // overloaded on ref-qualifier
  int which() const& { return 3; }

  // Template parameter that cannot be deduced from the call: the forwarding
  // call has to pass it explicitly (§2.7: "which (if any) template parameters
  // must be provided explicitly?").
  template <class R, class A> R convert(A a) const { return R(a) + R(n); }

  // Deducible only: passing T0 explicitly would also work but for a pack or
  // a braced-init-list it must not get in the way.
  template <class... As> int count(As&&... as) { return n = sizeof...(as); }
  int sum(std::initializer_list<int> il) { int s = 0; for (int i : il) s += i; return s; }

  static int stat(int v) { return v + 1; }
  int take(std::string s) { return n = int(s.size()); }   // by-value, move-only friendly
};

struct Outer {
  Inner impl;

  consteval {
    using namespace std::meta;
    for (info m : members_of(^^Inner, access_context::unchecked())) {
      if (!has_identifier(m) || !(is_function(m) || is_function_template(m))) continue;
      if (is_static_member(m)) continue;
      auto d = declaration_of(m);
      auto call = forwarding_call_for(d, ^^{ impl });
      queue_injection(^^{ public: \(d) { return \(call); } });
    }
  }
};

// Return types and qualifiers follow the clone.
static_assert(std::is_same_v<decltype(std::declval<Outer&>().get()), int&>);
static_assert(std::is_same_v<decltype(std::declval<Outer const&>().get()), int>);

// The receiver may be any token sequence that is an expression where the
// tokens land; forwarding_call_for parenthesises it.
struct ViaPointer {
  Inner* p;
  consteval {
    using namespace std::meta;
    auto d = declaration_of(^^Inner::take);
    auto call = forwarding_call_for(d, ^^{ *p });
    queue_injection(^^{ public: \(d) { return \(call); } });
  }
};

// argument_list_options as the third parameter: {.forward = false} passes the
// parameters as lvalues.
struct Probe {
  template <class T> int cat(T&&) { return std::is_lvalue_reference_v<T> ? 1 : 2; }
};
struct ProbeUser {
  Probe impl;
  consteval {
    using namespace std::meta;
    auto f = declaration_of(^^Probe::cat, {.name = ^^{ forwarded }});
    auto l = declaration_of(^^Probe::cat, {.name = ^^{ as_lvalue }});
    // The call must still name Probe::cat, not the clone's new name.
    // DECISION NEEDED: which name forwarding_call_for uses when clone_naming::name was set.
    // §4.1 writes `(receiver).name<T0...>(args...)`.  Assumed: the SOURCE
    // function's name (the clone's name is for the new declaration; the call
    // forwards to the original).
    queue_injection(^^{ public: \(f) { return \(forwarding_call_for(f, ^^{ impl })); } });
    queue_injection(^^{ public: \(l) {
      return \(forwarding_call_for(l, ^^{ impl }, {.forward = false}));
    } });
  }
};

int main() {
  Outer o;
  o.get() = 5;
  Outer const& co = o;
  if (co.get() != 5) __builtin_abort();

  // receiver cast to the member's ref-qualifier: each clone calls the
  // overload it was cloned from, not whatever `impl.which()` would pick.
  if (o.which() != 1) __builtin_abort();
  if (std::move(o).which() != 2) __builtin_abort();
  if (co.which() != 3) __builtin_abort();

  // explicit template arguments are forwarded
  if (co.convert<long, int>(2) != 7) __builtin_abort();
  static_assert(std::is_same_v<decltype(co.convert<long, int>(2)), long>);

  // packs and braced-init-lists
  if (o.count(1, "two", 3.0) != 3) __builtin_abort();
  if (o.count() != 0) __builtin_abort();
  if (o.sum({1, 2, 3}) != 6) __builtin_abort();

  // by-value parameter forwarded (moved) into the inner call
  std::string s = "abcd";
  if (o.take(std::move(s)) != 4) __builtin_abort();

  Inner in;
  ViaPointer vp{&in};
  if (vp.take("xy") != 2 || in.n != 2) __builtin_abort();

  ProbeUser pu;
  int lv = 0;
  if (pu.forwarded(lv) != 1 || pu.forwarded(0) != 2) __builtin_abort();
  if (pu.as_lvalue(0) != 1) __builtin_abort();
}

// TODO(api): static member functions were skipped as §2.7 does; whether
// forwarding_call_for accepts a clone of a static member or of a free
// function (no receiver to cast) is not stated.
