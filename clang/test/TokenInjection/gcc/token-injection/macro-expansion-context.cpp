// Converted from gcc/testsuite/g++.dg/token-injection/macro-expansion-context.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §3.5, project form (raw-token macro) — macro_expansion_context() reflects the function, class or namespace that a `name!(...)` expansion lands in
// PROJECT DESIGN (milestones-r1.md M4/M5): macros are ordinary consteval
// functions, so "usable only in macro bodies" (§4.1) becomes "usable only
// during the evaluation that a `name!(...)` invocation starts".

#include <meta>
#include <string_view>

using seq = std::meta::token_sequence;
using namespace std::literals;

// 1 function, 2 class, 3 namespace.
consteval auto where(seq, seq) -> seq {
    std::meta::info c = std::meta::macro_expansion_context();
    if (is_function(c)) return ^^{ 1 };
    if (is_type(c) and is_class_type(c)) return ^^{ 2 };
    if (is_namespace(c)) return ^^{ 3 };
    return ^^{ 0 };
}

consteval auto where_name(seq, seq) -> seq {
    std::meta::info c = std::meta::macro_expansion_context();
    return ^^{ \(std::meta::str_lit(has_identifier(c) ? identifier_of(c) : "")) };
}

// Namespace scope.
constexpr int at_global = where!();
static_assert(at_global == 3);
namespace N {
    constexpr int at_ns = where!();
    constexpr auto ns_name = where_name!();
}
static_assert(N::at_ns == 3);
static_assert(N::ns_name == "N"sv);

// Function body.
constexpr int in_function() { return where!(); }
static_assert(in_function() == 1);
constexpr std::string_view fn_name() { return where_name!(); }
static_assert(fn_name() == "fn_name"sv);

// Class scope (a static member initializer is in the class, not in a
// function) and member function body.
struct S {
    static constexpr int at_class = where!();
    constexpr int member() const { return where!(); }
    static constexpr std::string_view member_name() { return where_name!(); }
};
static_assert(S::at_class == 2);
static_assert(S{}.member() == 1);
static_assert(S::member_name() == "member_name"sv);

// §3.5: the return type of the enclosing function, computed in the body.
consteval auto default_result(seq, seq) -> seq {
    std::meta::info fn = std::meta::macro_expansion_context();
    if (not is_function(fn)) {
        // TODO(api): std::constexpr_error_str is P2758.
        std::constexpr_error_str("bad_context", "default_result must be invoked inside a function");
    }
    return ^^{ \(return_type_of(fn))() };
}
constexpr long zero() { return default_result!(); }
static_assert(zero() == 0L);
int at_ns_error = default_result!();

// A consteval helper called from the macro function sees the same context.
consteval bool expanding_in_function() {
    return is_function(std::meta::macro_expansion_context());
}
consteval auto via_helper(seq, seq) -> seq {
    return expanding_in_function() ? ^^{ true } : ^^{ false };
}
constexpr bool h() { return via_helper!(); }
static_assert(h());

// The context of a nested expansion is that of the outermost invocation's
// landing place: the inner invocation is parsed there.
consteval auto relay(seq, seq) -> seq { return ^^{ where_name!() }; }
constexpr std::string_view via_relay() { return relay!(); }
static_assert(via_relay() == "via_relay"sv);

// Outside any macro expansion it is an error.
consteval {
    auto c = std::meta::macro_expansion_context();
}
constexpr bool outside = expanding_in_function();

// DECISION NEEDED: macro_expansion_context() when the macro function is called without `!`
// A macro is an ordinary consteval function, so `where(^^{ }, ^^{ })` is a valid call
// that just returns tokens; nothing is being expanded.  Assumed: error (not
// a constant expression), the same as outside any expansion.  The
// alternative is the context of the call, which would make the function
// behave the same with and without `!`.
constexpr seq plain_call = where(^^{ }, ^^{ });

// DECISION NEEDED: the context of an expansion inside a lambda
// "The function / class / namespace the expansion lands in" (§4.1) versus
// "the top-level entry point" (§3.5 prose).  Assumed: the innermost
// function, i.e. the lambda's call operator.
constexpr bool in_lambda() {
    return [] { return where_name!(); }() == ""sv;
}
static_assert(in_lambda());

// DECISION NEEDED: the context of an expansion inside a template
// Macros in templates expand at the template definition (M6), so the
// context is the template's pattern, not a specialization.  Assumed:
// is_function is true for the templated function and return_type_of is
// usable only when the declared return type is not dependent.
template <class T>
constexpr int in_template(T) { return where!(); }
static_assert(in_template(0) == 1);

// Expected diagnostics, as the compiler reports them (line numbers are absolute).
// expected-error-re@-57 {{constexpr message: default_result must be invoked inside a function {{.}}b}}
// expected-error-re@-52 {{uncaught exception of type 'std::meta::exception'; 'what{{..}}': 'reflecti}}
// expected-error@-33 {{'macro_expansion_context' called outside of a macro expansion}}
// expected-error@-50 {{'macro_expansion_context' called outside of a macro expansion}}
// expected-error@-105 {{'macro_expansion_context' called outside of a macro expansion}}
