// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec chapter 3: macros.
#include <meta>
#include <concepts>
#include <string>
#include <vector>
using seq = std::meta::token_sequence;
using namespace std::meta;

// 3.1 What a macro is.
consteval seq twice_impl(seq receiver, seq args) { return ^^{ (\(args)) * 2 }; }
consteval twice!(...) = twice_impl;
constexpr int x = twice!(3) + 1;
static_assert(x == 7);

consteval seq begin_decl_impl(seq, seq name) { return ^^{ int \(name) = }; }
consteval begin_decl!(...) = begin_decl_impl;
constexpr int f_begin() {
  begin_decl!(k) 5;
  k++;
  return k;
}
static_assert(f_begin() == 6);

consteval seq two_parts_impl(seq, seq) {
  queue_injection(^^{ 1 + });
  return ^^{ 2 };
}
consteval two_parts!(...) = two_parts_impl;
constexpr int y = two_parts!();
static_assert(y == 3);

consteval seq int_type_impl(seq, seq) { return ^^{ int }; }
consteval int_type!(...) = int_type_impl;
consteval seq field_impl(seq, seq name) { return ^^{ int \(name) = 0; }; }
consteval field!(...) = field_impl;
int_type!() v1 = 0;
std::vector<int_type!()> v2;
struct T { field!(m) };
field!(g)
constexpr int f_field() { field!(k) k = twice!(k + 1); return k; }
static_assert(f_field() == 2);
static_assert(sizeof(T::m) == sizeof(int) && sizeof(g) == sizeof(int));

// Without a macro declaration a function is only a function.
consteval seq plain(seq, seq) { return ^^{ 0 }; }
int a_plain = plain!(1); // expected-error {{there is no macro 'plain!'}}

// 3.3 What the implementation receives.
consteval seq six_impl(seq, seq) { return ^^{ 6 }; }
consteval dual_count!(...) = six_impl;
static_assert(twice![1 + 2] == 6 && twice!{1 + 2} == 6);
static_assert(dual_count!(a, b; int c) == 6);

consteval seq len_impl(seq receiver, seq) { return ^^{ (\(receiver)).size() }; }
consteval len!(this auto&&, ...) = len_impl;
std::string s;
auto n1 = s.len!();
auto n5 = len!(); // expected-error {{'len!' is declared only for calls with a receiver}}

template <class T> consteval seq first_impl(seq, seq a) { return ^^{ static_cast<\(^^T)>((\(a)).front()) }; }
template <class T> consteval first!(std::vector<T>) = first_impl<T>;
std::vector<int> vi{4};
auto f1 = first!(vi);
auto f2 = first<int>!(vi);
static_assert(std::is_same_v<decltype(f1), int> && std::is_same_v<decltype(f2), int>);

consteval seq first_bool(seq, seq) { return ^^{ true }; }
consteval seq first_char(seq, seq) { return ^^{ 'c' }; }
template <> consteval first<bool>!(std::vector<bool>) = first_bool;
template <> consteval first!(std::vector<char>) = first_char;
std::vector<bool> vb;
std::vector<char> vc;
static_assert(first!(vb) == true);
static_assert(first!(vc) == 'c');
template <class T> consteval seq first_ptr(seq, seq) { return ^^{ nullptr }; }
template <class T> consteval first<T*>!(std::vector<T*>) = first_ptr<T>; // expected-error {{partial specialization}}

template <class T> consteval seq half_int(seq, seq a) { return ^^{ (\(a)) / 2 }; }
template <class T> consteval seq half_any(seq, seq a) { return ^^{ (\(a)) * 0.5 }; }
template <class T> requires std::integral<T>
consteval half!(T) = half_int<T>;
template <class T>
consteval half!(T) = half_any<T>;
constexpr auto h1 = half!(8);
constexpr auto h2 = half!(1.5);
static_assert(h1 == 4 && std::is_same_v<decltype(h1), const int>);
static_assert(h2 == 0.75);

// 3.4 Parameters: which declaration is chosen.
consteval seq show_int(seq, seq a) { return ^^{ 1 }; }
consteval seq show_double(seq, seq a) { return ^^{ 2 }; }
consteval show!(int) = show_int;
consteval show!(double) = show_double;
static_assert(show!(1) == 1 && show!(1.5) == 2);
int bad_show = show!("text"); // expected-error {{no macro 'show!' accepts the arguments}}

consteval pass!(long) = twice_impl;
static_assert(pass!(1) == 2);

struct Ann { int v; };
consteval seq ann_value(seq r, seq) { return ^^{ (\(r)).v }; }
consteval value!(this const Ann& self) = ann_value;
constexpr Ann an{3};
constexpr int x1 = an.value!();
static_assert(x1 == 3);
int x2 = value!(an); // expected-error {{'value!' is declared only for calls with a receiver}}

consteval seq log_impl(seq, seq a) { return ^^{ 0 }; }
consteval log!(int level, ...) = log_impl;
int l1 = log!(1);
int l2 = log!(1, "x", y);
int l3 = log!(1, for x in xs);
int l4 = log!("a", 2); // expected-error {{no macro 'log!' accepts the arguments}}

consteval seq impl_a(seq, seq) { return ^^{ 'a' }; }
consteval seq impl_b(seq, seq) { return ^^{ 'b' }; }
consteval seq impl_c(seq, seq) { return ^^{ 'c' }; }
consteval pick!(int, ...) = impl_a;
consteval pick!(long, ...) = impl_b;
consteval pick!(int) = impl_c;
static_assert(pick!(1, x y z) == 'a');
static_assert(pick!(1L, x y z) == 'b');
static_assert(pick!(1) == 'c');
consteval amb!(long, int) = impl_a;
consteval amb!(int, long) = impl_b;
int amb1 = amb!(1, 2); // expected-error {{call of macro 'amb!' is ambiguous}}
consteval mix!(int, ...) = impl_a;
consteval mix!(int, int) = impl_b;
int mix1 = mix!(1, 2); // expected-error {{argument 2 of the call of macro mix! is '...' in a declaration found for the call and has a written type in another}}
static_assert(mix!(1) == 'a');

struct Base { };  struct Derived : Base { };
consteval seq tag_base(seq, seq) { return ^^{ 1 }; }
consteval seq tag_derived(seq, seq) { return ^^{ 2 }; }
consteval seq tag_any(seq, seq) { return ^^{ 3 }; }
consteval tag!(this const Base&) = tag_base;
consteval tag!(this const Derived&) = tag_derived;
consteval tag!(this auto&&, ...) = tag_any;
const Derived cd;
static_assert(cd.tag!() == 2);
Derived d;
static_assert(d.tag!() == 3);

consteval twice!(...) = impl_a; // expected-error {{macro 'twice!' is already declared with the same parameters}}

consteval seq dual_impl(seq, seq) { return ^^{ 20 }; }
consteval seq dual_any(seq, seq) { return ^^{ 10 }; }
consteval dual!(...) = dual_any;
consteval dual!(int) = dual_impl;
int dual1 = dual!(1); // expected-error {{argument 1 of the call of macro dual! is '...' in a declaration found for the call and has a written type in another}}

// 3.5 How the macro is found (P3294 89891be: no argument-dependent lookup
// for name!(...); a friend is found through a receiver).
namespace lib {
  struct Pt { int x; };
  consteval seq show_pt(seq, seq a) { return ^^{ (\(a)).x }; }
  consteval show!(Pt) = show_pt;
  consteval len2!(this auto&&, ...) = len_impl;
}
constexpr lib::Pt pt{1};
int show_adl = show!(pt); // expected-error {{no macro 'show!' accepts the arguments}}
static_assert(lib::show!(pt) == 1);
using lib::show;
int show = 0;
static_assert(show!(pt) == 1);
auto a2 = s.len2!(); // expected-error {{there is no macro 'len2!'}}
auto b2 = s.lib::len2!();
using lib::len2;
auto c2 = s.len2!();

consteval seq make_impl(seq, seq a) { return ^^{ \(a) + 1 }; }
consteval seq describe_impl(seq, seq) { return ^^{ 5 }; }
struct S {
  consteval make!(int) = make_impl;
  friend consteval describe!(this const S&) = describe_impl;
};
constexpr S s_obj;
static_assert(S::make!(1) == 2);
static_assert(s_obj.describe!() == 5);
int describe_plain = describe!(s_obj); // expected-error {{there is no macro 'describe!'}}
int no_make = make!(1); // expected-error {{there is no macro 'make!'}}

// A macro cannot be reflected.
constexpr auto r_twice = ^^twice; // expected-error {{use of undeclared identifier 'twice'}}

// 3.1: a call inside an annotation.
[[= dual_count!(1)]] int annotated;
static_assert(extract<int>(annotations_of(^^annotated)[0]) == 6);

// 3.3: the receiver is the expression before '.' or '->', as written.
consteval seq receiver_is(seq r, seq a) { return r == a ? ^^{ true } : ^^{ false }; }
consteval receiver_is!(this auto&&, ...) = receiver_is;
struct Named { std::string name; };
Named make();
std::string *p;
static_assert(make().name.receiver_is!(make().name));
static_assert(p->receiver_is!(p));
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
