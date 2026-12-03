// How many times each kind of evaluation runs with a SemaProxy (and so may
// request effects). __builtin_ti_test_count(k) increments counter k in every
// language-mandated evaluation that reaches it and is refused in the others;
// each case is followed by a static_assert that reads the counter (its own
// run is the +1). Adapted from the phase-0 spike of this project
// (spike/effects, clang/test/SemaCXX/ti-spike/s8-reevaluation.cpp).

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

#define COUNT(k) __builtin_ti_test_count(k)

consteval int f(int k) { return COUNT(k); }
constexpr int cf(int k) { return COUNT(k); }

// An immediate invocation in a function body: once.
void a() { (void)f(1); }
static_assert(COUNT(1) == 2);

// A static_assert condition: once (the evaluations for warnings on the
// comparison have no proxy).
static_assert(f(2) > 0);
static_assert(cf(3) > 0);
static_assert(COUNT(4) > 0);
static_assert(COUNT(2) == 2 && COUNT(3) == 2 && COUNT(4) == 2);

// A constexpr variable initializer: once.
constexpr int c1 = f(5);
constexpr int c2 = cf(6);
constexpr int c3 = COUNT(7);
static_assert(COUNT(5) == 2 && COUNT(6) == 2 && COUNT(7) == 2);

// A template argument: once.
template <int N> struct S {};
S<f(8)> d1;
S<cf(9)> d2;
S<COUNT(19)> d3;
static_assert(COUNT(8) == 2 && COUNT(9) == 2 && COUNT(19) == 2);

// A default argument: once per call, not at the declaration.
void e(int x = f(10)) {}
void e_use() { e(); e(); }
static_assert(COUNT(10) == 3);

// if constexpr in a template: at the definition and per instantiation. (An
// implicit instantiation of a function definition happens at the end of the
// translation unit, after the static_assert; an explicit instantiation
// definition happens in place.)
template <class T> int ff() {
  if constexpr (f(12) > 0)
    return 1;
  else
    return 0;
}
template int ff<int>();
int ff_use = ff<int>();
static_assert(COUNT(12) == 3);

// A failing constant initializer: twice (constant initialization, then the
// immediate invocation on its own); the counter is not undone.
consteval int fail(int k) {
  COUNT(k);
  int *p = nullptr;
  return *p; // #fail
}
constexpr int g1 = fail(14);
// expected-error@-1 {{call to consteval function 'fail' is not a constant expression}}
// expected-error@-2 {{constexpr variable 'g1' must be initialized by a constant expression}}
// expected-note@#fail 2 {{dereferencing a null pointer}}
// expected-note@-4 2 {{in call to}}
static_assert(COUNT(14) == 3);

// A failed static_assert: once with a proxy; the re-evaluation for the notes
// has none.
static_assert(f(15) == 1000); // expected-error {{static assertion failed due to requirement 'f(15) == 1000'}}
static_assert(COUNT(15) == 2);

// A function template: a non-dependent invocation at the definition and per
// specialization, a dependent one per specialization.
template <class T> int h() { return f(16) + f(17 + (int)sizeof(T) * 0); }
template int h<int>();
template int h<long>();
int h1 = h<int>();
static_assert(COUNT(16) == 4 && COUNT(17) == 3);

// Constraint satisfaction is cached; a failed substitution is not.
template <class T> consteval int failer(int k) {
  COUNT(k);
  if (sizeof(T) == 4) {
    int *p = nullptr;
    return *p;
  }
  return 1;
}
template <int> struct Tag {};
template <class T> concept K = requires { typename Tag<failer<T>(18)>; };
static_assert(!K<int>);
static_assert(K<char>);
static_assert(!K<int>);
static_assert(COUNT(18) == 3);

template <class T, int = failer<T>(23)> int sf(T) { return 1; }
int sf(...) { return 0; }
int sf1 = sf(1);
int sf2 = sf('c');
int sf3 = sf(2);
static_assert(COUNT(23) == 4);

// The constant-initialization attempt of a variable that is not constexpr.
constexpr int j(int k) { return COUNT(k); }
int j1 = j(24);
const int j2 = j(25);
static_assert(COUNT(24) == 2 && COUNT(25) == 2);

