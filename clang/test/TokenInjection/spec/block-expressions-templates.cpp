// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fexperimental-new-constant-interpreter -fsyntax-only -include %s -verify %s
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fexperimental-new-constant-interpreter -emit-pch -o %t.pch %s
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fexperimental-new-constant-interpreter -fsyntax-only -include-pch %t.pch -verify %s
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -triple x86_64-linux-gnu -emit-llvm -o - -include %s %s -DCODEGEN | FileCheck %s

// Spec 16a in templates: the value of an if or switch is built per
// instantiation (GAP-16A-DEPENDENT-VALUE); declarations of case groups are in
// the scope of the whole switch (GAP-16A-SWITCH-LATER-RUN-DECL); if consteval
// has a value (GAP-16A-IF-CONSTEVAL-VALUE). The templates are in the header
// part, so the PCH run reads their tails back from the AST file.

#ifndef HEADER
#define HEADER

struct Status {
  int code;
  static constexpr Status operator return void() { return {-1}; }
};

// if constexpr with a dependent condition: only the branch taken is
// instantiated, and it gives the type.
template <class T> constexpr int kind(T t) {
  return ({
    if constexpr (requires { t.size(); }) { t.size() }
    else { t + 1 }
  });
}
template <bool B> constexpr auto pick() {
  return ({ if constexpr (B) { 1.5 } else { 2 } });
}
// else if constexpr chains; the last without an else.
template <int N> constexpr auto chain() {
  return ({
    if constexpr (N == 0) { 'a' }
    else if constexpr (N == 1) { 1L }
    else { Status{N} }
  });
}

// No branch kept (false, no else): void, in templates as outside them.
template <bool B> auto kept() { return ({ if constexpr (B) { Status{1} } }); }
auto kept_plain() { return ({ if constexpr (false) { Status{1} } }); }

// A switch on a dependent enumeration: coverage is checked per
// instantiation.
template <class E> constexpr int code(E e) {
  return ({ switch (e) { case E::Red: 1 case E::Green: 2 case E::Blue: 3 } });
}

// A missing else of dependent type: T::operator return void() or the
// missing-part error, per instantiation.
template <class T> constexpr T orv(bool b) { return ({ if (b) { T{3} } }); }

// Nested block expressions, jumps, a switch with fallthrough.
template <class T> constexpr T nest(T x) {
  return ({
    ({ if (x > 0) { x } else { -x } }) +
    ({ switch (x) { case 0: T(100) case 1: (void)x; case 2: x * 10 default: T(0) } })
  });
}
template <class T> constexpr T jump(T c) {
  T r = ({ if (c > 9) { c } else { return -1 } });
  return r;
}
// A generic lambda in a template: still dependent when the template is
// instantiated, built when the lambda is.
template <class T> constexpr int glam(T t) {
  auto f = [](auto u) { return ({ if constexpr (sizeof(u) > 1) { 2 } else { 1 } }); };
  return f(t) * 10 + f('c');
}

// Declarations of a case group: later groups use them, also across a value
// that ended a run.
template <class T> constexpr T later(int c) {
  return ({
    switch (c) {
    case 1: T k; struct P { T v; }; P p; k = 10; p.v = 1; k + p.v
    case 2: k = 20; p.v = 2; k + p.v
    case 3: static constexpr T s = 7; s
    case 4: k = s; k
    default: 0
    }
  });
}

// if consteval: the branch taken in a constant evaluation.
consteval int ce() { return 1; }
constexpr int which() { return ({ if consteval { ce() } else { 2 } }); }
constexpr int negated() { return ({ if !consteval { 2 } else { ce() + 10 } }); }
constexpr Status noelse() { return ({ if consteval { Status{5} } }); }
template <class T> constexpr T tce() { return ({ if consteval { T(ce()) } else { T(2) } }); }

#else

static_assert(kind(41) == 42);
struct Sized { constexpr int size() const { return 7; } };
static_assert(kind(Sized{}) == 7);
static_assert(__is_same(decltype(pick<true>()), double));
static_assert(__is_same(decltype(pick<false>()), int));
static_assert(__is_same(decltype(chain<0>()), char));
static_assert(__is_same(decltype(chain<1>()), long));
static_assert(chain<2>().code == 2);
static_assert(__is_same(decltype(kept<true>()), Status));
static_assert(__is_same(decltype(kept<false>()), void));
static_assert(__is_same(decltype(kept_plain()), void));

enum class Color { Red, Green, Blue };
static_assert(code(Color::Blue) == 3);
static_assert(orv<Status>(false).code == -1 && orv<Status>(true).code == 3);
static_assert(nest(-5) == 5 && nest(0) == 100 && nest(1) == 11 && nest(2) == 22);
static_assert(jump(10) == 10 && jump(1) == -1);
static_assert(glam(1) == 21);

constexpr int later_plain(int c) {
  return ({
    switch (c) {
    case 1: int k; k = 10; k
    case 2: k = 20; k + 1
    default: 0
    }
  });
}
static_assert(later_plain(1) == 10 && later_plain(2) == 21 && later_plain(5) == 0);
static_assert(later<int>(1) == 11 && later<int>(2) == 22 && later<int>(3) == 7 &&
              later<int>(4) == 7 && later<int>(9) == 0);

static_assert(which() == 1 && negated() == 11 && noelse().code == 5);
static_assert(tce<int>() == 1);

#ifndef CODEGEN
enum class Four { Red, Green, Blue, Extra };
int c4 = code(Four::Extra); // expected-note {{in instantiation of}}
// expected-warning@47 {{enumeration value 'Extra' not handled in switch}}
// expected-error@47 {{a 'switch' with a value on 'Four' needs a 'default' label or labels for every enumerator; missing: 'Extra'}}
int o = orv<int>(true); // expected-note {{in instantiation of}}
// expected-error@52 {{an 'if' with a value needs an 'else'}}

int protect(int c) {
  return ({
    switch (c) {
    case 1: int k = 5; k // expected-note {{jump bypasses variable initialization}}
    case 2: 2 // expected-error {{cannot jump from switch statement to this case label}}
    default: 3
    }
  });
}
#else
// At run time if consteval takes the else-branch; the then-branch with its
// consteval call is not emitted.
int rt() { return which() + negated(); }
Status rts() { return noelse(); }
// CHECK-NOT: _Z2cev
// CHECK-LABEL: define {{.*}} @_Z5whichv
// CHECK-NOT: call
// CHECK: ret i32
#endif

#endif
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fexperimental-macro-support -fexperimental-new-constant-interpreter -fsyntax-only -include %s -verify %s
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fexperimental-macro-support -fexperimental-new-constant-interpreter -emit-pch -o %t.pch %s
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fexperimental-macro-support -fexperimental-new-constant-interpreter -fsyntax-only -include-pch %t.pch -verify %s
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fexperimental-macro-support -triple x86_64-linux-gnu -emit-llvm -o - -include %s %s -DCODEGEN | FileCheck %s
