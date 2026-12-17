// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Combinations, spec 8.1 / 13.2 / 13.3 / 11: the three kinds of decorator
// mixed on one class, then() across kinds, replace and discard in the middle
// of the queue.
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

consteval int nstat(info c) {
  return static_data_members_of(c, access_context::unchecked()).size();
}
// An info decorator that records how many static data members it saw.
#define REC(N)                                                                 \
  consteval decorator_result N(info c) {                                       \
    return add_members(^^{ static constexpr int N##_at = \(reflect_constant(nstat(c))); }); \
  }
REC(i1)
REC(i2)
REC(i3)
REC(i4)

// A token decorator that adds a member once the declaration is parsed.
consteval decorator_result tk(seq) {
  return add_members(^^{ static constexpr int tk_m = 0; });
}
// A macro after @ that puts an info decorator in its place.
@std::meta::macro consteval seq put_i2(seq, seq) { return ^^{ @i2 }; }
@std::meta::macro consteval seq put_tk(seq, seq) { return ^^{ @tk }; }
@std::meta::macro consteval seq put_put(seq, seq) { return ^^{ @put_i2 }; }

// (1) Written in reverse order: macro, then tokens, then info.
// @i1 @tk @put_i2  reads as  @i1 @tk @i2: tk, i1, i2.
@i1 @tk @put_i2 struct C1 { };
static_assert(C1::i1_at == 1 && C1::i2_at == 2);

// (2) A macro that gives a token decorator: it runs with the token kind,
// before the info decorators written before the macro.
@i1 @put_tk struct C2 { };
static_assert(C2::i1_at == 1);

// (3) A macro that gives a macro.
@i1 @put_put struct C3 { };
static_assert(C3::i1_at == 0 && C3::i2_at == 1);

// (4) Token decorators see what the previous one left.
consteval decorator_result ta(seq decl) {
  if (decl != ^^{ struct C4 { }; }) throw 1;
  return replace(^^{ struct C4 { static constexpr int a = 1; }; });
}
consteval decorator_result tb(seq decl) {
  if (decl != ^^{ struct C4 { static constexpr int a = 1; }; }) throw 2;
  return keep();
}
@i1 @ta @tb struct C4 { };
static_assert(C4::i1_at == 1);

// (5) info -> token -> info chain: i_a, t_x, i_c (brought in by t_x, right
// after it), then i_b.
consteval decorator_result i_c(info c) {
  return add_members(^^{ static constexpr int i_c_at = \(reflect_constant(nstat(c))); });
}
consteval decorator_result t_x(seq) { return then(^^i_c); }
consteval decorator_result i_a(info c) {
  return add_members(^^{ static constexpr int i_a_at = \(reflect_constant(nstat(c))); })
      .with_next(then(^^t_x));
}
@i_a @i2 struct C5 { };
static_assert(C5::i_a_at == 0 && C5::i_c_at == 1 && C5::i2_at == 2);

// (6) A token decorator that brings in another token decorator and an info
// decorator: the token one runs at once; the info one takes the place right
// after t_both in the written order, so i2 (written before) runs first.
consteval decorator_result t_fin(seq decl) {
  if (decl != ^^{ struct C6 final { }; }) throw 3;
  return replace(^^{ struct C6 { }; });
}
consteval decorator_result t_both(seq) {
  return then(^^t_fin).with_next(then(^^i1));
}
@i2 @t_both struct C6 final { };
static_assert(!__is_final(C6) && C6::i2_at == 0 && C6::i1_at == 1);

// (7) Two then() in one result keep their order.
consteval decorator_result two(info) { return then(^^i3).with_next(then(^^i4)); }
@two @i1 struct C7 { };
static_assert(C7::i3_at == 0 && C7::i4_at == 1 && C7::i1_at == 2);

// (8) then() of a decorator that itself returns then(): depth first.
consteval decorator_result deep2(info c) { return then(^^i4); }
consteval decorator_result deep1(info c) { return then(^^deep2).with_next(then(^^i3)); }
@deep1 @i1 struct C8 { };
static_assert(C8::i4_at == 0 && C8::i3_at == 1 && C8::i1_at == 2);

// (9) replace in the middle: hooks and annotations attached before go over;
// the decorators after it run on the new class.
consteval void fin_seen(info c) {
  if (!is_complete_type(c)) throw 4;
  if (nonstatic_data_members_of(c, access_context::unchecked()).size() != 2) throw 5;
}
consteval decorator_result note(info c) {
  annotate(c, reflect_constant(41));
  return on_finalize(^^fin_seen);
}
consteval decorator_result rep9(info) {
  return replace(^^{ struct C9 { int b, c; }; });
}
@note @rep9 @i1 struct C9 { int a; };
static_assert(C9::i1_at == 0);
static_assert(annotations_of(^^C9).size() == 1 && [:constant_of(annotations_of(^^C9)[0]):] == 41);
static_assert(sizeof(C9) == 2 * sizeof(int));

// (10) replace in the middle where the replacing tokens carry decorators of
// all three kinds: they run after the written ones that follow (11.2).
consteval decorator_result rep10(info) {
  return replace(^^{ @i3 @tk @put_i2 struct C10 { }; });
}
@rep10 @i1 struct C10 { };
// i1 runs on the new class first, then the replacing tokens' own decorators.
static_assert(C10::i1_at == 1);  // tk_m was added when C10 was parsed
static_assert(C10::i3_at > C10::i1_at && C10::i2_at > C10::i3_at);

// (11) discard in the middle: the decorators after it still run, then the
// class is hidden.
consteval decorator_result keep_old(info c) {
  return define_outside(^^{ using Old11 = \(c); });
}
consteval decorator_result dis(info) { return discard(); }
@dis @i1 @keep_old struct C11 { };
static_assert(Old11::i1_at == 0);
struct C11 { int other; };       // the name is free again

// (12) discard from a token decorator: nothing is parsed, so the info
// decorators have no entity and do not run.
consteval decorator_result never(info) { throw 6; }
consteval decorator_result tdis(seq) { return discard(); }
@never @tdis struct C12 { };
struct C12 { int fresh; };

// (13) discard after a replace in one queue: the discard applies to the
// replacement (11.5).
consteval decorator_result rep13(info) { return replace(^^{ struct C13 { int r; }; }); }
consteval decorator_result keep13(info c) { return define_outside(^^{ using Old13 = \(c); }); }
@dis @rep13 @keep13 struct C13 { };
static_assert(sizeof(Old13) == sizeof(int));

// (14) A failing decorator stops the queue: the ones after it do not run.
consteval decorator_result fails(info) { throw 7; }
@fails @never struct C14 { };   // expected-error {{}}

// (15) An info decorator brings in a token decorator after another info
// decorator has already added a member: the token decorator gets the
// declaration as it stands and may replace the class.
consteval decorator_result t15(seq decl) {
  return replace(^^{ struct C15 { static constexpr int fresh = 1; }; });
}
consteval decorator_result late15(info) { return then(^^t15); }
@i1 @late15 @i2 struct C15 { };
// i1 ran on the old class; its add_members was applied to the old class.
static_assert(C15::fresh == 1 && C15::i2_at >= 1);

// (16) spec a0a4684 (11.2): members and bases that the decorators before a
// replace added are part of the declaration that is replaced; the new class
// has exactly what the replacing tokens say.
consteval decorator_result am16(info) { return add_members(^^{ static constexpr int added = 1; }); }
consteval decorator_result rep16(info) { return replace(^^{ struct C16 { int r; }; }); }
@am16 @rep16 struct C16 { };
static_assert(sizeof(C16) == sizeof(int));
constexpr int no16 = C16::added;          // expected-error {{no member named 'added'}}
struct B17 { int b = 17; };
consteval decorator_result ab17(info c) { add_base(c, ^^B17); return keep(); }
consteval decorator_result rep17(info) { return replace(^^{ struct C17 { }; }); }
@ab17 @rep17 struct C17 { };
static_assert(bases_of(^^C17, access_context::unchecked()).size() == 0);

// (17) spec b195062/a0a4684 (13.2): a token decorator brought in late receives the
// declaration as it is now: with what earlier decorators added, or the
// replacement.
consteval decorator_result t18(seq d) {
  if (d != ^^{ struct C18 { int x; static constexpr int added = 1; }; }) throw 1;
  return keep();
}
consteval decorator_result late18(info) { return then(^^t18); }
@am16 @late18 struct C18 { int x; };
consteval decorator_result t19(seq d) {
  if (d != ^^{ struct C19 { int z; }; }) throw 1;
  return keep();
}
consteval decorator_result late19(info) { return then(^^t19); }
consteval decorator_result rep19(info) { return replace(^^{ struct C19 { int z; }; }); }
@rep19 @late19 struct C19 { };

// (18) The tokens show the bases add_base added; a replace from them keeps
// the base.
consteval decorator_result t20(seq d) { return replace(d); }
consteval decorator_result late20(info) { return then(^^t20); }
@ab17 @late20 struct C20 { int x; };
static_assert(C20{}.b == 17 && bases_of(^^C20, access_context::unchecked()).size() == 1);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
