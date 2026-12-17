// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec 3.2 (std::meta::macro) and 13.3 (a macro after '@').
#include <meta>
#include <string>
using seq = std::meta::token_sequence;
using namespace std::meta;

// 3.2
@std::meta::macro
consteval seq twice(seq receiver, seq args) { return ^^{ (\(args)) * 2 }; }
static_assert(twice!(3) == 6);
static_assert(twice(^^{ }, ^^{ 4 }) == ^^{ (4) * 2 });   // still a function

consteval seq plain(seq, seq) { return ^^{ 0 }; }
int a0 = plain!(1);                  // expected-error {{there is no macro 'plain!'}}

@std::meta::macro        consteval seq ma(seq, seq) { return ^^{ 1 }; }
@std::meta::macro(true)  consteval seq mb(seq, seq) { return ^^{ 2 }; }
@std::meta::macro(false) consteval seq mc(seq, seq) { return ^^{ 3 }; }
struct Obj { };
constexpr Obj o;
static_assert(ma!(x) == 1 && o.ma!(x) == 1);
static_assert(o.mb!(x) == 2);
int eb = mb!(x);                     // expected-error {{receiver}}
static_assert(mc!(x) == 3);
int ec = o.mc!(x);                   // expected-error {{'mc!' is declared only for calls without a receiver}}

// Declarations only, defined later.
@std::meta::macro consteval seq later(seq, seq);
consteval seq later(seq, seq) { return ^^{ 5 }; }
static_assert(later!() == 5);

struct M {
  @std::meta::macro static consteval seq m(seq, seq) { return ^^{ 7 }; }
};
static_assert(M::m!(1) == 7);

@std::meta::macro                    // expected-error {{reflection does not represent a consteval function or function template that takes two token sequences and returns one}}
consteval int notimpl(int);

// 3.3: a template, decorated before its template-head.
@std::meta::macro
template <class T>
consteval seq size_of_type(seq, seq) { return ^^{ sizeof(\(^^T)) }; }
static_assert(size_of_type<long>!() == sizeof(long));
auto s2 = size_of_type!();           // expected-error {{no macro 'size_of_type!' accepts the arguments}}

// 3.3: the receiver.
@std::meta::macro
consteval seq len(seq receiver, seq) { return ^^{ (\(receiver)).size() }; }
std::string str;
auto n1 = str.len!();
auto n3 = -str.len!();

// 3.4: a std::meta::macro function is the declaration name!(...), so a
// declaration with a written type cannot be found with it (no mixing).
@std::meta::macro consteval seq dual(seq, seq) { return ^^{ 10 }; }
consteval seq dual_impl(seq, seq)              { return ^^{ 20 }; }
consteval dual!(int) = dual_impl;
int dual1 = dual!(1); // expected-error {{argument 1 of the call of macro dual! is '...' in a declaration found for the call and has a written type in another}}

// 3.5: qualified, and using.
namespace lib {
  @std::meta::macro consteval seq qlen(seq r, seq) { return ^^{ (\(r)).size() }; }
}
auto b1 = str.lib::qlen!();
auto b0 = str.qlen!();               // expected-error {{there is no macro 'qlen!'}}
using lib::qlen;
auto b2 = str.qlen!();

// 13.3: a macro after '@'.
struct Maker {
  int k;
  consteval decorator_result operator()(info t) const {
    annotate(t, reflect_constant(k));
    return keep();
  }
};
consteval Maker make(int k) { return Maker{k}; }

@std::meta::macro
consteval seq value_is(seq, seq args) { return ^^{ @(make(\(args))) }; }

@value_is{3} int fa();
@value_is!{4} int fb();
@value_is(5) @value_is[6] int fc();
static_assert(extract<int>(annotations_of(^^fa)[0]) == 3);
static_assert(extract<int>(annotations_of(^^fb)[0]) == 4);
static_assert(extract<int>(annotations_of(^^fc)[0]) == 5 &&
              extract<int>(annotations_of(^^fc)[1]) == 6);

// The expansion stands in front of the declaration, whatever it is.
@std::meta::macro consteval seq stat(seq, seq) { return ^^{ static }; }
struct SM { @stat int counter; };
static_assert(is_static_member(^^SM::counter));
@std::meta::macro consteval seq nothing(seq, seq) { return ^^{ }; }
@nothing [[nodiscard]] int fd();

// A macro of the name is looked for first.
consteval decorator_result twin(info) { return keep(); }
@std::meta::macro consteval seq twin_m(seq, seq) { return ^^{ @twin }; }
@twin int fe();
@twin_m int ff();
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
