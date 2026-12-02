// The receiver form of a macro call as a type-id: using X = obj.m!();
// (combination test round 2), in a template with a dependent receiver too.
// { dg-do compile { target c++26 } }
// { dg-additional-options "-freflection -ftoken-injection -fproc-macro" }
#include <meta>
using seq = std::meta::token_sequence;
consteval seq type_of_m(seq r, seq) { return ^^{ decltype(\(r))::type }; }
struct HT { using type = long; };
constexpr HT ht{};
using X0 = ht.type_of_m!();
static_assert(sizeof(X0) == sizeof(long));
template <class T> constexpr int g(T t) { using X = t.type_of_m!(); return sizeof(X); }
static_assert(g(HT{}) == sizeof(long));
