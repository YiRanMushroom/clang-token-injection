// Shared by macro-mangle-two-tu.C and macro-mangle-two-tu-aux.cc.
#include <meta>
using seq = std::meta::token_sequence;
struct A { int v = 3; int w = 4; };
consteval seq getv(seq r, seq) { return ^^{ (\(r)).v }; } consteval getv!(this auto&&, ...) = getv;
consteval seq pick(seq r, seq a) { return ^^{ (\(r)).\(a) }; } consteval pick!(this auto&&, ...) = pick;
consteval auto inc_impl(seq, seq args) -> seq { return ^^{ (\(args)) + 1 }; }
consteval inc!(int) = inc_impl;

template <class T> auto f(T t) -> decltype(t.getv!());
template <class T> auto g(T t) -> decltype(t.pick!(w));
template <class T> auto k(T t) -> decltype(inc!(t));
