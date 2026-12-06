// Converted from gcc/testsuite/g++.dg/token-injection/receiver-exit-logger.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// P4380R1 §3.10, project form (receiver macro) — M7 exit: Logger with one macro per LogLevel, log.debug!("x={}", x), also on a type-dependent object in a template
// PROJECT DESIGN (milestones-r1.md M7).  The paper declares member macros
// `template <class... Args> __macro \(name)(this Logger& self, std::string_view
// raw, Args&&... args)` (not-planned/member-macro-explicit-object.C).  Here a
// macro is an ordinary consteval function with the fixed signature
//   consteval auto debug(std::meta::token_sequence receiver,
//                        std::meta::token_sequence args) -> std::meta::token_sequence;
// For `log.debug!("x={}", x)` the compiler finds `debug` by ORDINARY name
// lookup (not as a member of Logger), passes the tokens `log` as `receiver`
// and the tokens `"x={}", x` as `args`, and parses the returned tokens in
// place.  The macros are therefore namespace-scope functions next to Logger,
// generated per enumerator by a consteval block.
// Adapted further:
//  - the paper's P2806 do expression becomes `do { } while (false)`,
//    completed by the `;` after the invocation: statement position only;
//  - arguments are raw tokens: no compile-time `basic_format_string` check;
//    `do_log` formats with std::vformat;
//  - output goes to members the test inspects, not to std::println.

#include <format>
#include <meta>
#include <string>
#include <string_view>

enum class LogLevel { debug, info, error };

struct Logger {
    LogLevel min_level;
    int logged = 0;
    LogLevel last_level{};
    std::string last;

    explicit Logger(LogLevel min_level) : min_level(min_level) { }

    auto do_log(LogLevel level, std::string_view fmt, auto&&... args) -> void {
        ++logged;
        last_level = level;
        last = std::vformat(fmt, std::make_format_args(args...));
    }
};

// `p->debug!(...)` passes the tokens left of the arrow (`p`), like the dot
// form passes the tokens left of the dot; the macro does not know which was
// written (arrow-form.C).  The expansion sorts it out with overloading.
template <class L> auto log_target(L& l) -> L& { return l; }
template <class L> auto log_target(L* l) -> L& { return *l; }

// One implementation for every level.  The receiver is bound once by the
// expansion itself; the arguments sit inside the `if`, so they are not
// evaluated when the level is filtered out.
consteval auto log_macro(LogLevel level, std::meta::token_sequence receiver,
                         std::meta::token_sequence args)
    -> std::meta::token_sequence
{
    return ^^{
        do {
            auto& logger_ = ::log_target(\(receiver));
            if (\(std::meta::reflect_constant(level)) >= logger_.min_level) {
                logger_.do_log(\(std::meta::reflect_constant(level)), \(args));
            }
        } while (false)
    };
}

// One macro per enumerator: debug, info, error.  (In this project an
// interpolation belongs to the innermost literal, so the per-level macro
// calls the shared function instead of nesting a literal.)
consteval {
    for (std::meta::info e : enumerators_of(^^LogLevel)) {
        auto name = std::meta::id(identifier_of(e));
        queue_injection(^^{
            consteval auto \(name)(std::meta::token_sequence receiver,
                                   std::meta::token_sequence args)
                -> std::meta::token_sequence
            {
                return log_macro(\(e), receiver, args);
            }
            consteval \(name)!(this auto&&, ...) = \(name);
        });
    }
}

int get_calls = 0;
auto get() -> int {
    ++get_calls;
    return 6;
}

int logger_calls = 0;
Logger global_log(LogLevel::debug);
auto get_logger() -> Logger& {
    ++logger_calls;
    return global_log;
}

// A type-dependent object.  `info` is found by ordinary lookup at the
// template definition and the invocation is expanded right there, like any
// raw-token macro (M6); the expansion is ordinary dependent code.
template <class L>
void report(L& l, int v) {
    l.info!("v={}", v);
}

// A different class works with the same macros as long as the expanded code
// compiles for it: nothing ties `info` to Logger.
struct Tally {
    LogLevel min_level = LogLevel::debug;
    int n = 0;
    void do_log(LogLevel, std::string_view, int v) { n += v; }
};

int main() {
    auto log = Logger(LogLevel::info);
    int x = 5;

    // Below min_level: nothing is logged and get() is not even invoked.
    log.debug!("x={} y={}", x, get());
    if (log.logged != 0 || get_calls != 0) __builtin_abort();

    log.info!("{:>3}|{}", "ab", 2.5);
    if (log.logged != 1 || log.last_level != LogLevel::info || log.last != " ab|2.5")
        __builtin_abort();

    log.error!("plain");
    if (log.logged != 2 || log.last_level != LogLevel::error || log.last != "plain")
        __builtin_abort();

    log.min_level = LogLevel::debug;
    log.debug!("x={} y={}", x, get());
    if (log.logged != 3 || get_calls != 1 || log.last != "x=5 y=6") __builtin_abort();

    // Through a pointer.
    Logger* p = &log;
    p->error!("p={}", 1);
    if (log.logged != 4 || log.last != "p=1") __builtin_abort();

    // The receiver tokens are pasted once by this macro, so the receiver is
    // evaluated once.  That is the macro's doing, not a guarantee
    // (receiver-evaluation.C).
    get_logger().info!("n={}", 1);
    if (logger_calls != 1 || global_log.logged != 1 || global_log.last != "n=1")
        __builtin_abort();

    // The same macro without a receiver is a plain M4 invocation with an
    // empty `receiver`; this macro then expands to `::log_target()`, an error
    // in the expanded code (neg-forms.C).

    // Dependent object, two different classes.
    report(log, 9);
    if (log.last != "v=9" || log.last_level != LogLevel::info) __builtin_abort();
    Tally t;
    report(t, 9);
    report(t, 1);
    if (t.n != 10) __builtin_abort();
}
