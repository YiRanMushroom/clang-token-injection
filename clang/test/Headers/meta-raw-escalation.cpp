// P2564, P4101: a function that becomes immediate makes its body an immediate
// function context, so a call in it that was folded as an immediate
// invocation before that was known is not one: it is evaluated with the
// function. Here the folded value held raw memory that the result's destructor
// had freed at the end of the folding evaluation.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -fsyntax-only -std=c++26 -Xclang -freflection -Xclang -verify %s

#include <meta>

struct R {
  std::meta::info i = ^^int; // a consteval-only value: R escalates
  std::meta::raw::address p = 0;
  consteval R(int) : p(std::meta::raw::alloc(4)) {}
  consteval R(const R &o) : p(std::meta::raw::alloc(4)) {}
  constexpr ~R() {
    if consteval {
      std::meta::raw::free(p);
    }
  }
  consteval int get() const { return 7; }
};

constexpr int direct() { R r(1); return r.get(); }
constexpr int copy() { R r = R(1); return r.get(); }
constexpr int braced() { R r{1}; return r.get(); }
constexpr auto lambda = [] { R r(1); return r.get(); };
template <class T> constexpr int templ() { R r(1); return r.get() + T(); }

int a = direct() + copy() + braced() + lambda() + templ<int>();
static_assert(direct() == 7 && copy() == 7 && braced() == 7 && lambda() == 7 &&
              templ<int>() == 7);

// Outside an immediate-escalating function it is still ill-formed: the
// invocation keeps its result, whose memory is not deallocated.
void plain() {
  R r(1); // expected-error {{call to consteval function 'R::R' is not a constant expression}} \
          // expected-note@* {{allocation performed here was not deallocated}}
}

// FIX-BC-IMMEDIATE-RESULT-DESTROYED: the result object of an immediate
// invocation outlives the evaluation (ConstantExprKind::ImmediateInvocation),
// so its destructor does not run there and raw memory it holds is not
// deallocated: the invocation is not a constant expression.
struct Q {
  std::meta::raw::address p;
  consteval Q(int) : p(std::meta::raw::alloc(8)) {} // #qalloc
  constexpr ~Q() {
    if consteval { std::meta::raw::free(p); }
  }
};
// expected-note@#qalloc 2 {{allocation performed here was not deallocated}}
Q gq(1);             // expected-error {{call to consteval function 'Q::Q' is not a constant expression}}
void f() { Q q(1); } // expected-error {{call to consteval function 'Q::Q' is not a constant expression}}
// In a constexpr constructor the call is not a constant, so the constructor
// becomes immediate (6a) and the memory is freed by the holder's destructor.
struct QHolder {
  Q q;
  constexpr QHolder() : q(1) {}
};
consteval int use_holder() { QHolder h; return 1; }
static_assert(use_holder() == 1);
