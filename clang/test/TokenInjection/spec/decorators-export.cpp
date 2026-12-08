// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators
// RUN: %{cc} --precompile rx.cppm -o rx.pcm
// RUN: %{cc} -fsyntax-only -fmodule-file=rx=rx.pcm user.cpp -Xclang -verify
// RUN: %{cc} -fsyntax-only errors.cppm -Xclang -verify -Xclang -verify-ignore-unexpected=note

// recon/spec/behavior.md 7.3: `export` (and `extern "C"` without braces) is
// not part of the decorated declaration. It stays where it was written, the
// replacement is parsed inside it, and a decorator does not see it.
// define_outside puts declarations after the entity, outside it (9.2).

//--- rx.cppm
module;
#include <meta>
export module rx;
using namespace std::meta;
using seq = token_sequence;

consteval void check(bool b) {
  if (!b)
    throw 0;
}

consteval decorator_result rep(info) { return replace(^^{ int g(); }); }
@rep export int g() { return 1; }
static_assert(is_exported(^^g));

consteval decorator_result rept(info) { return replace(^^{ template <class T> int gt(); }); }
@rept export template <class T> int gt();
static_assert(is_exported(^^gt));

// make_inline receives `int c = 0;`.
consteval decorator_result make_inline(seq d) {
  check(d == ^^{ int c = 0; });
  return replace(^^{ inline \(d) });
}
namespace ns {
  @make_inline export int c = 0;
}
static_assert(is_exported(^^ns::c));

consteval decorator_result keep_it(seq d) {
  check(d == ^^{ int k(); });
  return keep();
}
@keep_it export int k();
static_assert(is_exported(^^k));

// A token decorator brought in by an info decorator sees the declaration
// without `export` too, and its replacement is exported.
consteval decorator_result tr(seq d) {
  check(d == ^^{ int late(); });
  return replace(^^{ int late(); });
}
consteval decorator_result bring(info) { return then(^^tr); }
@bring export int late();
static_assert(is_exported(^^late));

consteval decorator_result rc(info) { return replace(^^{ int cfn(); }); }
@rc extern "C" int cfn();
extern "C" int cfn();      // OK: the replacement has C language linkage

// define_outside: after the entity, not inside its export.
consteval decorator_result out(info) { return define_outside(^^{ int g2(); }); }
consteval decorator_result outx(info) { return define_outside(^^{ export int g2x(); }); }
@out export int h();
@outx export int h2();
static_assert(is_exported(^^h) && !is_exported(^^g2) && is_exported(^^g2x));
consteval decorator_result outb(info) { return define_outside(^^{ int g3(); }); }
export {
  @outb int h3();
}
static_assert(is_exported(^^g3));

// queue_injection in a decorator is define_outside (9.2).
consteval decorator_result q(seq) {
  queue_injection(^^{ int q1(); });
  return keep();
}
@q export int hq();
static_assert(is_exported(^^hq) && !is_exported(^^q1));

//--- user.cpp
// expected-no-diagnostics
import rx;
int a = g() + gt<int>() + ns::c + k() + late() + h() + h2() + g2x() + h3() + g3() + hq();

//--- errors.cppm
module;
#include <meta>
export module errors;
using namespace std::meta;
// A replacement does not write `export` (7.3).
consteval decorator_result repx(info) { return replace(^^{ export int gx(); }); }
@repx export int gx();   // expected-error {{export declaration appears within another export declaration}}
