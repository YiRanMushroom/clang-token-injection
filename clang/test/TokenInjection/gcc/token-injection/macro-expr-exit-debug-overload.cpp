// Converted from gcc/testsuite/g++.dg/token-injection/macro-expr-exit-debug-overload.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fproc-macro %s -o %t
// RUN: %t
// Project design (milestones-r1.md M8), exit example: one name `debug`, several declarations, the implementation chosen by argument type; Logger's member-style `debug` declared outside the class
//
// A raw-token macro is found by name only (M4/M7) and cannot be overloaded.
// To select by type, declare expression macros
// `consteval debug!(this Logger&, long) = impl;` (called as `log.debug!(42)`)
// and `consteval log_to!(Logger&, long) = impl;` (called as `log_to!(log, 42)`).
// `log_to!(log, 42)` and `log.debug!(42)` parse their arguments as
// expressions and do ordinary lookup and overload resolution, only to pick
// a declaration; no argument is converted and no call is generated.  The
// picked declaration's `impl` is then evaluated like an M4 macro,
// `impl(receiver, args)` with the tokens as written, and its result is
// parsed as ONE expression.

#include <meta>
#include <string>
#include <string_view>
#include <vector>

using seq = std::meta::token_sequence;

struct Logger {
  std::vector<std::string> lines;
};
void log_text(Logger& l, std::string_view s) { l.lines.push_back("text:" + std::string(s)); }
void log_number(Logger& l, long n) { l.lines.push_back("number:" + std::to_string(n)); }
void log_ratio(Logger& l, double d) { l.lines.push_back(d > 1 ? "ratio:big" : "ratio:small"); }

// impls: the macro signature of M4.  `args` is everything between the
// brackets, unsplit; `receiver` is the tokens left of the dot, or empty.
// `log.debug!(x)` and `(*p).debug!(x)`: the object, from the receiver tokens.
consteval auto object(seq receiver) -> seq {
  return std::meta::macro_receiver_is_arrow() ? ^^{ *(\(receiver)) } : receiver;
}
consteval auto text_impl(seq receiver, seq args) -> seq {
  if (receiver.empty()) return ^^{ ::log_text(\(args)) };             // log_to!(log, "x")
  return ^^{ ::log_text(\(object(receiver)), \(args)) };              // log.debug!("x")
}
consteval auto number_impl(seq receiver, seq args) -> seq {
  if (receiver.empty()) return ^^{ ::log_number(\(args)) };
  return ^^{ ::log_number(\(object(receiver)), \(args)) };
}
consteval auto ratio_impl(seq receiver, seq args) -> seq {
  if (receiver.empty()) return ^^{ ::log_ratio(\(args)) };
  return ^^{ ::log_ratio(\(object(receiver)), \(args)) };
}

// Logger's `debug`, declared outside the class, without touching it: the
// member-style `log.debug!(x)` selects among these as `debug(log, x)` would
// (Logger has no member `debug`).  The free form `log_to!(log, x)` selects
// among the declarations without `this`.
consteval debug!(this Logger&, std::string_view) = text_impl;
consteval log_to!(Logger&, std::string_view) = text_impl;
consteval debug!(this Logger&, long) = number_impl;
consteval log_to!(Logger&, long) = number_impl;
consteval debug!(this Logger&, double) = ratio_impl;
consteval log_to!(Logger&, double) = ratio_impl;

// A class that declares its own: selected by member lookup.
struct Audit {
  Logger sink;
  static consteval auto audit_impl(seq receiver, seq args) -> seq {
    return ^^{ ::log_text((\(receiver)).sink, \(args)) };
  }
  static consteval auto audit_number_impl(seq receiver, seq args) -> seq {
    return ^^{ ::log_number((\(receiver)).sink, 1000 + (\(args))) };
  }
  friend consteval debug!(this Audit&, std::string_view) = audit_impl;
  friend consteval debug!(this Audit&, long) = audit_number_impl;
};

// In a template the object and the argument are type-dependent: selection
// and expansion wait for the instantiation.
template <class L, class T>
void report(L& l, const T& value) {
  l.debug!(value);
  log_to!(l, value);
}

int evaluations = 0;
long counted() { ++evaluations; return 5; }

int main() {
  Logger log;

  // Member style, free declarations.
  log.debug!("hi");
  log.debug!(42L);
  log.debug!(2.5);
  if (log.lines != std::vector<std::string>{"text:hi", "number:42", "ratio:big"}) __builtin_abort();

  // Free form, same selection.
  log.lines.clear();
  log_to!(log, "hi");
  log_to!(log, 42L);
  log_to!(log, 1.0 + 1.5);
  if (log.lines != std::vector<std::string>{"text:hi", "number:42", "ratio:big"}) __builtin_abort();

  // Ordinary overload resolution: conversions rank as usual (`7` would be
  // ambiguous between long and double, so it is not used here).
  log.lines.clear();
  log.debug!(std::string_view("sv"));
  log.debug!(7L + 1);
  Logger* p = &log;
  (*p).debug!(0.5);                             // spec 3.3: the receiver is `(*p)`; `p->` would give a Logger*
  if (log.lines != std::vector<std::string>{"text:sv", "number:8", "ratio:small"}) __builtin_abort();

  // The argument is parsed once to select and its TOKENS are then pasted by
  // the impl: evaluated as often as the impl pastes them (here once).
  log.lines.clear();
  log.debug!(counted());
  if (evaluations != 1 || log.lines[0] != "number:5") __builtin_abort();

  // The expansion is one expression (here of type void).
  static_assert(__is_same(decltype(log.debug!("t")), void));

  // Template: two argument types, one template.
  log.lines.clear();
  report(log, std::string_view("a"));
  report(log, 0.5);
  if (log.lines != std::vector<std::string>{"text:a", "text:a", "ratio:small", "ratio:small"}) __builtin_abort();

  // Members.
  Audit a;
  a.debug!("in");
  a.debug!(1L);
  if (a.sink.lines != std::vector<std::string>{"text:in", "number:1001"}) __builtin_abort();
}
