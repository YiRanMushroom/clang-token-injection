// Converted from gcc/testsuite/g++.dg/token-injection/template-macro-in-template.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -verify -verify-ignore-unexpected=note %s
// P4380R1 §3, project form (raw-token macro) — a macro invocation inside a template is expanded once, at the template definition
// PROJECT DESIGN (milestones-r1.md M6): arguments are raw tokens and do
// not depend on template parameters, so `name!(...)` in a template is
// expanded when the template is parsed.  (P4380R1 states no rule.)  The same
// holds for the receiver form `t.name!(...)` even when `t` is type-dependent
// (m7/receiver-in-template.C).  Only `macro_expr` calls (M8) wait for
// instantiation (m8/dependent.C).

#include <meta>
#include <string_view>
#include <type_traits>
#include <vector>

using seq = std::meta::token_sequence;

// The expansion may produce dependent code; it is instantiated like
// hand-written code.
consteval auto size_of_type(seq, seq t) -> seq {
    return ^^{ sizeof(\(t)) };
}
template <class T>
constexpr auto size = size_of_type!(T);
static_assert(size<char> == 1);
static_assert(size<int> == sizeof(int));

// Statement and declaration positions inside templates.
consteval auto declare(seq, seq args) -> seq {
    auto parts = std::meta::split_commas(args);
    seq type = parts[0], name = parts[1];
    return ^^{ \(type) \(name) {}; };
}
template <class T>
struct Holder {
    declare!(T, value);
    constexpr T get() const {
        declare!(T, local);
        return value + local;
    }
};
static_assert(Holder<int>{41}.value == 41);
static_assert(Holder<int>{41}.get() == 41);
static_assert(std::is_same_v<decltype(Holder<long>::value), long>);

// The macro function runs once per invocation in the source, not once per
// specialization: its result cannot differ between specializations.  The
// name `T` it receives is one identifier token, whatever T is later.
consteval auto count_tokens(seq, seq t) -> seq {
    return ^^{ \(t.size()) };
}
template <class T>
constexpr auto ntok = count_tokens!(T);
static_assert(ntok<int> == 1);
static_assert(ntok<unsigned long long> == 1);     // not 3: the macro saw `T`
static_assert(count_tokens!(unsigned long long) == 3);

// The macro cannot see template arguments.  Asking a question about T has
// to be left in the expansion as dependent code.
consteval auto is_int_wrong(seq, seq t) -> seq {
    // Decides during expansion, from the spelling.
    return t == ^^{ int } ? ^^{ true } : ^^{ false };
}
consteval auto is_int_right(seq, seq t) -> seq {
    // Leaves the question to instantiation.
    return ^^{ std::is_same_v<\(t), int> };
}
template <class T> constexpr bool wrong = is_int_wrong!(T);
template <class T> constexpr bool right = is_int_right!(T);
static_assert(!wrong<int>);                       // the token was `T`
static_assert(right<int>);
static_assert(!right<long>);

// macro_expansion_context() sees the template, not a specialization.
consteval auto in_function(seq, seq) -> seq {
    return is_function(std::meta::macro_expansion_context()) ? ^^{ 1 } : ^^{ 0 };
}
template <class T>
constexpr int ctx(T) { return in_function!(); }
static_assert(ctx(0) == 1);

// An error in the expansion is reported at the definition, even if the
// template is never instantiated ...
consteval auto broken(seq, seq) -> seq {
    return ^^{ int int };   // expected-error {{}}
}
template <class T>
void never_instantiated() {
    broken!();                                    // expected-note {{in expansion of macro}}
}

// ... and so is an invocation that names no macro (ordinary lookup, done at
// the definition because the arguments are tokens, never dependent).
template <class T>
void also_never() {
    no_such_macro!(T);                            // expected-error {{}}
}

// But errors in the dependent code the expansion produced wait for
// instantiation, as usual.
consteval auto member_x(seq, seq obj) -> seq {
    return ^^{ (\(obj)).x };   // expected-error {{request for member}}
}
template <class T>
constexpr int get_x(T t) { return member_x!(t); }
struct HasX { int x; };
static_assert(get_x(HasX{7}) == 7);
constexpr int bad = get_x(0);                     // expected-note {{required from here}}

// Names in the expansion that are not dependent are looked up at the
// definition, like any non-dependent name in a template (two-phase lookup).
constexpr int helper(long) { return 1; }
consteval auto call_helper(seq, seq) -> seq {
    return ^^{ helper(0) };
}
template <class T>
constexpr int uses_helper() { return call_helper!(); }
constexpr int helper(int) { return 2; }           // declared after the template
static_assert(uses_helper<void>() == 1);

// Generic lambdas and member templates are templates too.
constexpr auto lam = [](auto v) { return size_of_type!(decltype(v)); };
static_assert(lam('c') == 1);

// DECISION NEEDED: a macro whose callee is dependent — `T::m!(x)` in a template
// A raw-token macro is found by ordinary name lookup at the definition;
namespace Lib_macros { consteval auto one(seq, seq) -> seq { return ^^{ 1 }; } } // `T::one` cannot be looked up there.  Assumed: an error at the definition
// (it cannot be a `macro_expr` call either: those are selected from
// declarations that lookup found, and none was found).
struct Lib {
    friend consteval auto Lib_macros::one(seq, seq) -> seq;
};
template <class T>
constexpr int dependent_callee() { return T::one!(); }        // expected-error {{}}
template <class T>
constexpr int nondependent_callee() { return Lib_macros::one!(); }
static_assert(nondependent_callee<void>() == 1);
