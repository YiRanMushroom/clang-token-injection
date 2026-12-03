// Converted from gcc/testsuite/g++.dg/token-injection/clone-argument-list-for.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §2.8 — argument_list_for(d): the clone's parameter names as a call argument list, forwarding by default
// §4.1: -> token_sequence, `static_cast<decltype(p0)&&>(p0), p1...`, or
// `p0, p1...` with {.forward = false}.
// dg2lit: was { dg-prune-output "in token sequence injected here" }

#include <meta>
#include <memory>
#include <type_traits>
#include <utility>

int three(int a, long b, char c);
template <class... Ts> void variadic(int first, Ts&&... rest);
void none();

// Spelling, compared as token sequences.
// TODO(api): §4.1 shows the forwarding form for p0 and a bare `p1...` for the
// pack in the same comment; assumed here that with forward = true every
// argument is forwarded, the pack as `static_cast<decltype(p1)&&>(p1)...`.
consteval bool spelling() {
  using namespace std::meta;
  auto d = declaration_of(^^three);
  auto v = declaration_of(^^variadic);
  return argument_list_for(d, {.forward = false}) == ^^{ p0, p1, p2 }
      && argument_list_for(d) == ^^{ static_cast<decltype(p0)&&>(p0),
                                     static_cast<decltype(p1)&&>(p1),
                                     static_cast<decltype(p2)&&>(p2) }
      && argument_list_for(v, {.forward = false}) == ^^{ p0, p1... }
      && argument_list_for(declaration_of(^^none)).empty()
      && argument_list_for(declaration_of(^^three, {.parameter_prefix = "x"}),
                           {.forward = false}) == ^^{ x0, x1, x2 };
}
static_assert(spelling());

// By use (the §2.8 pattern): forward the clone's parameters to something
// else.  Move-only arguments need the forwarding form.
struct Sink {
  static constexpr int take(std::unique_ptr<int> p, int const& r) { return *p + r; }
};

struct Api {
  int consume(std::unique_ptr<int> p, int const& r);
  template <class... Ts> constexpr int count(Ts&&... ts);
};

struct Impl {
  consteval {
    using namespace std::meta;
    auto d = declaration_of(^^Api::consume);
    queue_injection(^^{
      constexpr \(d) { return Sink::take(\(argument_list_for(d))); }
    });

    // A function parameter pack expands in the list.
    auto d3 = declaration_of(^^Api::count);
    queue_injection(^^{
      \(d3) { return sum_all(\(argument_list_for(d3))); }
    });
  }
  template <class... Us> static constexpr int sum_all(Us&&... us) { return (0 + ... + int(us)); }
};

constexpr int use_consume() {
  int r = 2;
  return Impl().consume(std::make_unique<int>(40), r);
}
static_assert(use_consume() == 42);
static_assert(Impl().count(1, 2L, '\3') == 6);
static_assert(Impl().count() == 0);

// forward = false: plain lvalues, so the move-only parameter cannot be passed on.
struct ImplByCopy {
  consteval {
    using namespace std::meta;
    auto d = declaration_of(^^Api::consume);
    queue_injection(^^{
      \(d) { return Sink::take(\(argument_list_for(d, {.forward = false}))); }   // expected-error {{}}
    });
  }
};

// The list never includes the object parameter of a member function: the
// receiver is forwarding_call_for's business.
struct M { int twice(int v) const { return 2 * v; } };
static_assert(std::meta::argument_list_for(std::meta::declaration_of(^^M::twice),
                                           {.forward = false}) == ^^{ p0 });

// DECIDED: an explicit object parameter in the source declaration is a
// parameter of the clone (`this T0&& p0`, it needs a name the body can use),
// so the numbering counts it; argument_list_for does not list it.
struct E { template <class Self> int get(this Self&& self, int v) { return v; } };
static_assert(std::meta::argument_list_for(std::meta::declaration_of(^^E::get),
                                           {.forward = false}) == ^^{ p1 });
